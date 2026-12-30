/***************************************************************************
 **  @file   pattern_editor_groups.cpp
 **
 **  @brief  MCP tools for groups: list, create, change, delete and fill groups of the active draft block.
 **  @copyright
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **  Copyright (C) 2017-2026 Seamly2D project
 **  <https://github.com/fashionfreedom/seamly2d> All Rights Reserved.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D.  If not, see <http://www.gnu.org/licenses/>.
 **
 **************************************************************************/

#include "pattern_editor.h"

#include <functional>

#include <QDomElement>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QUndoCommand>
#include <QUndoStack>

#include "../core/application_2d.h"
#include "../dialogs/groups_widget.h"
#include "../mainwindow.h"
#include "../../../libs/ifc/ifcdef.h"
#include "../../../libs/ifc/xml/vabstractpattern.h"
#include "../../../libs/vpatterndb/vcontainer.h"
#include "../../../libs/vtools/tools/vabstracttool.h"
#include "../../../libs/vtools/undocommands/add_groupitem.h"
#include "../../../libs/vtools/undocommands/addgroup.h"
#include "../../../libs/vtools/undocommands/delgroup.h"
#include "../../../libs/vtools/undocommands/remove_groupitem.h"

namespace
{
/// Names of the line types in the tools, and what the pattern file stores.
const QList<QPair<QString, QString>> &lineTypeNames()
{
    static const QList<QPair<QString, QString>> names{
        {QStringLiteral("solid"), LineTypeSolidLine},
        {QStringLiteral("dash"), LineTypeDashLine},
        {QStringLiteral("dot"), LineTypeDotLine},
        {QStringLiteral("dash_dot"), LineTypeDashDotLine},
        {QStringLiteral("dash_dot_dot"), LineTypeDashDotDotLine}};
    return names;
}

//---------------------------------------------------------------------------------------------------------------------
QString lineTypeName(const QString &stored)
{
    for (const auto &pair : lineTypeNames())
    {
        if (pair.second == stored)
        {
            return pair.first;
        }
    }
    return stored;
}

//---------------------------------------------------------------------------------------------------------------------
/// Stored line type for a tool argument; sets `error` for an unknown name.
QString storedLineType(const QString &name, QString &error)
{
    for (const auto &pair : lineTypeNames())
    {
        if (pair.first == name.toLower())
        {
            return pair.second;
        }
    }
    QStringList known;
    for (const auto &pair : lineTypeNames())
    {
        known << pair.first;
    }
    error = QStringLiteral("'line_type' must be one of: %1.").arg(known.join(QStringLiteral(", ")));
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
/// The colour names the group dialog offers (the stored names).
QStringList colorNames()
{
    QStringList names = VAbstractTool::ColorsList().keys();
    names.removeAll(ColorByGroup);
    return names;
}

//---------------------------------------------------------------------------------------------------------------------
/// The stored colour for a tool argument; sets `error` for a colour the dialog does not offer.
QString storedColor(const QString &name, QString &error)
{
    const QStringList names = colorNames();
    for (const QString &known : names)
    {
        if (known.compare(name, Qt::CaseInsensitive) == 0)
        {
            return known;
        }
    }
    error = QStringLiteral("'color' must be one of: %1.").arg(names.join(QStringLiteral(", ")));
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
/// The stored line weight (in mm) for a tool argument, a number or text; sets `error` for an unknown weight.
QString storedLineWeight(const QJsonValue &value, QString &error)
{
    const QString text = value.isDouble() ? QString::number(value.toDouble()) : value.toString().trimmed();
    QStringList weights = lineWeightList().keys();
    weights.removeAll(LineWeightByGroup);
    if (!weights.contains(text))
    {
        error = QStringLiteral("'line_weight' must be one of (mm): %1.").arg(weights.join(QStringLiteral(", ")));
        return QString();
    }
    return text;
}

//---------------------------------------------------------------------------------------------------------------------
QString stringArgument(const QJsonObject &arguments, const char *key)
{
    return arguments.value(QLatin1String(key)).toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
/// An undo step made of two functions. The first redo() is skipped: the change has already been made when the command
/// is pushed.
class GroupPropertyCommand : public QUndoCommand
{
public:
    GroupPropertyCommand(const QString &text, std::function<void()> redo_function, std::function<void()> undo_function)
        : QUndoCommand(text), m_redo(std::move(redo_function)), m_undo(std::move(undo_function))
    {}
    void redo() override
    {
        if (m_first_redo)
        {
            m_first_redo = false;
        }
        else
        {
            m_redo();
        }
    }
    void undo() override { m_undo(); }

private:
    std::function<void()> m_redo;
    std::function<void()> m_undo;
    bool                  m_first_redo = true;
};

//---------------------------------------------------------------------------------------------------------------------
/// What the tools need of the window and the pattern. `error` is set when they cannot work.
struct GroupContext
{
    MainWindow       *window = nullptr;
    VAbstractPattern *doc = nullptr;
    QDomElement       calculation;   ///< the objects of the active draft block
    QString           error;
};

//---------------------------------------------------------------------------------------------------------------------
GroupContext groupContext()
{
    GroupContext context;
    context.window = qobject_cast<MainWindow *>(qApp->getMainWindow());
    context.doc = qApp->getCurrentDocument();
    if (context.window == nullptr || context.doc == nullptr)
    {
        context.error = QStringLiteral("The Seamly2D main window is not available.");
    }
    else if (context.doc->getActiveDraftBlockName().isEmpty()
             || !context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, context.calculation))
    {
        context.error = QStringLiteral("The pattern has no draft block yet; create one first with add_draft_block.");
    }
    return context;
}

//---------------------------------------------------------------------------------------------------------------------
QDomElement objectElement(const GroupContext &context, quint32 id)
{
    for (QDomNode node = context.calculation.firstChild(); !node.isNull(); node = node.nextSibling())
    {
        const QDomElement element = node.toElement();
        if (!element.isNull() && element.attribute(VAbstractPattern::AttrId).toUInt() == id)
        {
            return element;
        }
    }
    return QDomElement();
}

//---------------------------------------------------------------------------------------------------------------------
QString groupNames(const QMap<quint32, GroupAttributes> &groups)
{
    QStringList names;
    for (const GroupAttributes &group : groups)
    {
        names << group.name;
    }
    return names.isEmpty() ? QStringLiteral("none") : names.join(QStringLiteral(", "));
}

//---------------------------------------------------------------------------------------------------------------------
/// The id of the group called `name` (case-insensitive, like the group dialog); sets `error` when there is none.
quint32 groupIdByName(const GroupContext &context, const QString &name, QString &error)
{
    const QMap<quint32, GroupAttributes> groups = context.doc->getGroups();
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it)
    {
        if (it.value().name.compare(name, Qt::CaseInsensitive) == 0)
        {
            return it.key();
        }
    }
    error = QStringLiteral("There is no group named \"%1\" in the draft block \"%2\". Existing groups: %3.")
                .arg(name, context.doc->getActiveDraftBlockName(), groupNames(groups));
    return NULL_ID;
}

//---------------------------------------------------------------------------------------------------------------------
/// The ids in the array argument `key`; sets `error` when it is not an array of ids.
QList<quint32> idListArgument(const QJsonObject &arguments, const char *key, QString &error)
{
    QList<quint32> ids;
    const QJsonValue value = arguments.value(QLatin1String(key));
    if (!value.isArray() || value.toArray().isEmpty())
    {
        error = QStringLiteral("'%1' is required: an array of object ids (see list_objects).")
                    .arg(QLatin1String(key));
        return ids;
    }
    const QJsonArray array = value.toArray();
    for (const QJsonValue &entry : array)
    {
        if (!entry.isDouble() || entry.toDouble() < 1)
        {
            error = QStringLiteral("'%1' must contain object ids (positive integers).").arg(QLatin1String(key));
            return QList<quint32>();
        }
        const quint32 id = static_cast<quint32>(entry.toDouble());
        if (!ids.contains(id))
        {
            ids.append(id);
        }
    }
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
/// The objects of the active draft block with these ids, as group data (object id -> tool id; for the objects these
/// tools create both are the same). Sets `error` for an id that is not an object of the active draft block.
QMap<quint32, quint32> groupDataFor(const GroupContext &context, const QList<quint32> &ids, QString &error)
{
    QMap<quint32, quint32> data;
    for (const quint32 id : ids)
    {
        if (objectElement(context, id).isNull())
        {
            error = QStringLiteral("There is no object with id %1 in the draft block \"%2\" (see list_objects).")
                        .arg(id).arg(context.doc->getActiveDraftBlockName());
            return QMap<quint32, quint32>();
        }
        data.insert(id, id);
    }
    return data;
}

//---------------------------------------------------------------------------------------------------------------------
/// The `item` elements of a group.
QList<QDomElement> groupItems(const GroupContext &context, quint32 group_id)
{
    QList<QDomElement> items;
    const QDomElement group = context.doc->elementById(group_id, VAbstractPattern::TagGroup);
    for (QDomNode node = group.firstChild(); !node.isNull(); node = node.nextSibling())
    {
        const QDomElement element = node.toElement();
        if (!element.isNull() && element.tagName() == VAbstractPattern::TagGroupItem)
        {
            items.append(element);
        }
    }
    return items;
}

//---------------------------------------------------------------------------------------------------------------------
quint32 itemObject(const QDomElement &item)
{
    return item.attribute(VAbstractPattern::AttrObject).toUInt();
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject groupJson(const GroupContext &context, quint32 id, const GroupAttributes &attributes)
{
    QJsonArray objects;
    for (const QDomElement &item : groupItems(context, id))
    {
        const quint32 object = itemObject(item);
        const QDomElement element = objectElement(context, item.attribute(VAbstractPattern::AttrTool).toUInt());
        QJsonObject entry{{QStringLiteral("id"), static_cast<int>(object)},
                          {QStringLiteral("tool"), item.attribute(VAbstractPattern::AttrTool).toInt()}};
        if (!element.isNull())
        {
            entry.insert(QStringLiteral("element"), element.tagName());
            if (element.hasAttribute(QStringLiteral("name")))
            {
                entry.insert(QStringLiteral("name"), element.attribute(QStringLiteral("name")));
            }
        }
        objects.append(entry);
    }
    return QJsonObject{{QStringLiteral("id"), static_cast<int>(id)},
                       {QStringLiteral("name"), attributes.name},
                       {QStringLiteral("visible"), attributes.visible},
                       {QStringLiteral("locked"), attributes.locked},
                       {QStringLiteral("color"), attributes.color},
                       {QStringLiteral("lineType"), lineTypeName(attributes.linetype)},
                       {QStringLiteral("lineWeight"), attributes.lineweight},
                       {QStringLiteral("objects"), objects}};
}

} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::listGroups(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    const GroupContext context = groupContext();
    if (!context.error.isEmpty())
    {
        return McpToolResult::error(context.error);
    }

    QJsonArray groups;
    const QMap<quint32, GroupAttributes> all = context.doc->getGroups();
    for (auto it = all.constBegin(); it != all.constEnd(); ++it)
    {
        groups.append(groupJson(context, it.key(), it.value()));
    }
    const QString block = context.doc->getActiveDraftBlockName();
    return McpToolResult::ok(QStringLiteral("%1 group(s) in draft block \"%2\". Groups belong to one draft block; "
                                            "switch_draft_block shows the groups of another.")
                                 .arg(groups.size()).arg(block),
                             QJsonObject{{QStringLiteral("draftBlock"), block},
                                         {QStringLiteral("groups"), groups}});
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addGroup(const QJsonObject &arguments)
{
    const GroupContext context = groupContext();
    if (!context.error.isEmpty())
    {
        return McpToolResult::error(context.error);
    }

    QString error;
    const QString name = stringArgument(arguments, "name");
    if (name.isEmpty())
    {
        error = QStringLiteral("'name' is required.");
    }
    else if (context.doc->groupNameExists(name))
    {
        error = QStringLiteral("A group named \"%1\" already exists. Existing groups: %2.")
                    .arg(name, groupNames(context.doc->getGroups()));
    }

    QString color = ColorBlack;
    QString line_type = LineTypeSolidLine;
    QString line_weight = DefaultLineWeight;
    if (error.isEmpty() && arguments.contains(QStringLiteral("color")))
    {
        color = storedColor(stringArgument(arguments, "color"), error);
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("line_type")))
    {
        line_type = storedLineType(stringArgument(arguments, "line_type"), error);
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("line_weight")))
    {
        line_weight = storedLineWeight(arguments.value(QStringLiteral("line_weight")), error);
    }

    QMap<quint32, quint32> data;
    if (error.isEmpty() && arguments.contains(QStringLiteral("object_ids")))
    {
        data = groupDataFor(context, idListArgument(arguments, "object_ids", error), error);
    }
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    const quint32 id = VContainer::getNextId();
    const QDomElement group = context.doc->createGroup(id, name, color, line_type, line_weight, data);
    if (group.isNull())
    {
        return McpToolResult::error(QStringLiteral("The group \"%1\" could not be created.").arg(name));
    }
    AddGroup *command = new AddGroup(group, context.doc);
    QObject::connect(command, &AddGroup::updateGroups, context.window->groups_widget, &GroupsWidget::updateGroups);
    qApp->getUndoStack()->push(command);

    GroupAttributes attributes;
    attributes.name = name;
    attributes.visible = true;
    attributes.locked = false;
    attributes.color = color;
    attributes.linetype = line_type;
    attributes.lineweight = line_weight;
    return McpToolResult::ok(QStringLiteral("Created the group \"%1\" with %2 object(s). One undo step removes it.")
                                 .arg(name).arg(data.size()),
                             groupJson(context, id, attributes));
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::updateGroup(const QJsonObject &arguments)
{
    const GroupContext context = groupContext();
    if (!context.error.isEmpty())
    {
        return McpToolResult::error(context.error);
    }

    QString error;
    const QString name = stringArgument(arguments, "name");
    const quint32 id = groupIdByName(context, name, error);
    const QMap<quint32, GroupAttributes> groups = context.doc->getGroups();
    const GroupAttributes before = groups.value(id);

    GroupAttributes after = before;
    bool restyle = false;
    bool changes_other = false;
    if (error.isEmpty() && arguments.contains(QStringLiteral("new_name")))
    {
        after.name = stringArgument(arguments, "new_name");
        changes_other = true;
        if (after.name.isEmpty())
        {
            error = QStringLiteral("'new_name' must not be empty.");
        }
        else if (after.name.compare(before.name, Qt::CaseInsensitive) != 0 && context.doc->groupNameExists(after.name))
        {
            error = QStringLiteral("A group named \"%1\" already exists. Existing groups: %2.")
                        .arg(after.name, groupNames(groups));
        }
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("color")))
    {
        after.color = storedColor(stringArgument(arguments, "color"), error);
        restyle = true;
        changes_other = true;
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("line_type")))
    {
        after.linetype = storedLineType(stringArgument(arguments, "line_type"), error);
        restyle = true;
        changes_other = true;
    }
    if (error.isEmpty() && arguments.contains(QStringLiteral("line_weight")))
    {
        after.lineweight = storedLineWeight(arguments.value(QStringLiteral("line_weight")), error);
        restyle = true;
        changes_other = true;
    }
    if (error.isEmpty() && arguments.value(QStringLiteral("visible")).isBool())
    {
        after.visible = arguments.value(QStringLiteral("visible")).toBool();
        changes_other = true;
    }
    if (error.isEmpty() && arguments.value(QStringLiteral("locked")).isBool())
    {
        after.locked = arguments.value(QStringLiteral("locked")).toBool();
    }
    if (error.isEmpty() && before.locked && after.locked && changes_other)
    {
        error = QStringLiteral("The group \"%1\" is locked. Unlock it first (locked=false), like in the Groups list.")
                    .arg(before.name);
    }
    if (error.isEmpty() && after.name == before.name && after.color == before.color
        && after.linetype == before.linetype && after.lineweight == before.lineweight
        && after.visible == before.visible && after.locked == before.locked)
    {
        error = QStringLiteral("Nothing to change: give new_name, color, line_type, line_weight, visible or locked "
                               "with a different value.");
    }
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    VAbstractPattern *doc = context.doc;
    const GroupContext ctx = context;
    // The lock is applied first when unlocking and last when locking, so that the other changes are never refused.
    const auto apply = [doc, ctx, id, restyle](const GroupAttributes &from, const GroupAttributes &to)
    {
        // Makes the window show the change: the list of groups, and the drawing in the group's colour and line.
        if (from.locked && !to.locked)
        {
            doc->setGroupLock(id, false);
        }
        doc->setGroupName(id, to.name);
        doc->setGroupColor(id, to.color);
        doc->setGroupLineType(id, to.linetype);
        doc->setGroupLineWeight(id, to.lineweight);
        if (from.visible != to.visible)
        {
            doc->setGroupVisibility(id, to.visible);
        }
        if (!from.locked && to.locked)
        {
            doc->setGroupLock(id, true);
        }
        ctx.window->groups_widget->updateGroups();
        if (restyle)
        {
            ctx.window->fullParseFile();
        }
    };

    apply(before, after);
    qApp->getUndoStack()->push(new GroupPropertyCommand(
        QObject::tr("MCP: change group %1").arg(before.name),
        [apply, before, after]() { apply(before, after); },
        [apply, before, after]() { apply(after, before); }));

    return McpToolResult::ok(QStringLiteral("Changed the group \"%1\". Undo restores the old settings.")
                                 .arg(before.name),
                             groupJson(context, id, after));
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::deleteGroup(const QJsonObject &arguments)
{
    const GroupContext context = groupContext();
    if (!context.error.isEmpty())
    {
        return McpToolResult::error(context.error);
    }

    QString error;
    const QString name = stringArgument(arguments, "name");
    const quint32 id = groupIdByName(context, name, error);
    if (error.isEmpty() && context.doc->getGroupLock(id))
    {
        error = QStringLiteral("The group \"%1\" is locked. Unlock it first (update_group with locked=false).")
                    .arg(name);
    }
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    const QString group_name = context.doc->getGroupName(id);
    DelGroup *command = new DelGroup(context.doc, id);
    QObject::connect(command, &DelGroup::updateGroups, context.window->groups_widget, &GroupsWidget::updateGroups);
    qApp->getUndoStack()->push(command);
    return McpToolResult::ok(QStringLiteral("Deleted the group \"%1\". Its objects stay in the pattern. Undo "
                                            "restores the group.").arg(group_name),
                             QJsonObject{{QStringLiteral("deleted"), group_name}});
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addToGroup(const QJsonObject &arguments)
{
    const GroupContext context = groupContext();
    if (!context.error.isEmpty())
    {
        return McpToolResult::error(context.error);
    }

    QString error;
    const QString name = stringArgument(arguments, "group");
    const quint32 id = groupIdByName(context, name, error);
    QMap<quint32, quint32> data;
    if (error.isEmpty() && context.doc->getGroupLock(id))
    {
        error = QStringLiteral("The group \"%1\" is locked. Unlock it first (update_group with locked=false).")
                    .arg(name);
    }
    if (error.isEmpty())
    {
        data = groupDataFor(context, idListArgument(arguments, "object_ids", error), error);
    }
    if (error.isEmpty())
    {
        QSet<quint32> present;
        for (const QDomElement &item : groupItems(context, id))
        {
            present.insert(itemObject(item));
        }
        for (auto it = data.constBegin(); it != data.constEnd(); ++it)
        {
            if (present.contains(it.key()))
            {
                error = QStringLiteral("The object %1 is already in the group \"%2\".").arg(it.key()).arg(name);
                break;
            }
        }
    }
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    QUndoStack *stack = qApp->getUndoStack();
    stack->beginMacro(QObject::tr("MCP: add objects to group %1").arg(name));
    for (auto it = data.constBegin(); it != data.constEnd(); ++it)
    {
        QDomElement item = context.doc->createElement(VAbstractPattern::TagGroupItem);
        item.setAttribute(VAbstractPattern::AttrObject, it.key());
        item.setAttribute(VAbstractPattern::AttrTool, it.value());
        AddGroupItem *command = new AddGroupItem(item, context.doc, id);
        QObject::connect(command, &AddGroupItem::updateGroups, context.window->groups_widget,
                         &GroupsWidget::updateGroups);
        stack->push(command);
    }
    stack->endMacro();

    return McpToolResult::ok(QStringLiteral("Added %1 object(s) to the group \"%2\". One undo step removes them again.")
                                 .arg(data.size()).arg(name),
                             groupJson(context, id, context.doc->getGroups().value(id)));
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::removeFromGroup(const QJsonObject &arguments)
{
    const GroupContext context = groupContext();
    if (!context.error.isEmpty())
    {
        return McpToolResult::error(context.error);
    }

    QString error;
    const QString name = stringArgument(arguments, "group");
    const quint32 id = groupIdByName(context, name, error);
    QList<quint32> ids;
    if (error.isEmpty() && context.doc->getGroupLock(id))
    {
        error = QStringLiteral("The group \"%1\" is locked. Unlock it first (update_group with locked=false).")
                    .arg(name);
    }
    if (error.isEmpty())
    {
        ids = idListArgument(arguments, "object_ids", error);
    }
    QMap<quint32, quint32> tools;   // object id -> tool id, as stored in the group
    if (error.isEmpty())
    {
        for (const QDomElement &item : groupItems(context, id))
        {
            tools.insert(itemObject(item), item.attribute(VAbstractPattern::AttrTool).toUInt());
        }
        for (const quint32 object : ids)
        {
            if (!tools.contains(object))
            {
                error = QStringLiteral("The object %1 is not in the group \"%2\". list_groups shows the members.")
                            .arg(object).arg(name);
                break;
            }
        }
    }
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    QUndoStack *stack = qApp->getUndoStack();
    stack->beginMacro(QObject::tr("MCP: remove objects from group %1").arg(name));
    for (const quint32 object : ids)
    {
        // Like the Groups list: take the item out of the pattern, then record that as the undo step.
        const QDomElement item = context.doc->removeGroupItem(tools.value(object), object, id);
        RemoveGroupItem *command = new RemoveGroupItem(item, context.doc, id);
        QObject::connect(command, &RemoveGroupItem::updateGroups, context.window->groups_widget,
                         &GroupsWidget::updateGroups);
        stack->push(command);
    }
    stack->endMacro();

    return McpToolResult::ok(QStringLiteral("Removed %1 object(s) from the group \"%2\". The objects stay in the "
                                            "pattern. One undo step puts them back.").arg(ids.size()).arg(name),
                             groupJson(context, id, context.doc->getGroups().value(id)));
}
