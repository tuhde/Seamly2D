/***************************************************************************
 **  @file   pattern_editor.cpp
 **
 **  @brief  MCP tools that inspect and draw in the open pattern.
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

#include <QDomElement>
#include <QDomNamedNodeMap>
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QSet>
#include <QSharedPointer>
#include <QStringList>
#include <QUndoStack>
#include <QtMath>

#include "../core/application_2d.h"
#include "../../../libs/ifc/exception/vexception.h"
#include "../../../libs/ifc/ifcdef.h"
#include "../../../libs/ifc/xml/vabstractpattern.h"
#include "../../../libs/qmuparser/qmuparsererror.h"
#include "../../../libs/vgeometry/vpointf.h"
#include "../../../libs/vpatterndb/calculator.h"
#include "../../../libs/vpatterndb/vcontainer.h"
#include "../../../libs/vpatterndb/variables/custom_variable.h"
#include "../../../libs/vpatterndb/variables/vinternalvariable.h"
#include "../../../libs/vpatterndb/variables/vlinelength.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolalongline.h"
#include "../../../libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/toollinepoint/vtoolendline.h"
#include "../../../libs/vtools/tools/drawTools/vtoolline.h"
#include "../../../libs/vwidgets/vmaingraphicsscene.h"

namespace
{
const int steps_max = 50;
const double rounding_factor = 1000.0;

/// Everything a tool needs from the open pattern.
struct PatternContext
{
    VAbstractPattern   *doc = nullptr;
    VContainer         *data = nullptr;
    VMainGraphicsScene *scene = nullptr;
    QString             error;

    bool isValid() const
    {
        return error.isEmpty();
    }
};

/// Arguments of an `add_point` call, checked by `parsePointRequest`.
struct PointRequest
{
    QString type;
    QString name;
    QString length;
    QString angle;
    quint32 base_id = NULL_ID;
    quint32 second_id = NULL_ID;
    QString error;
};

//---------------------------------------------------------------------------------------------------------------------
/// Collects the open pattern; sets `error` when there is none or it has no draft block yet.
PatternContext currentContext(bool need_draft_block)
{
    PatternContext context;
    context.doc = qApp->getCurrentDocument();
    context.data = qApp->getCurrentData();
    context.scene = qobject_cast<VMainGraphicsScene *>(qApp->getCurrentScene());
    if (context.doc == nullptr || context.data == nullptr || context.scene == nullptr)
    {
        context.error = QStringLiteral("No pattern is open in Seamly2D.");
    }
    else if (need_draft_block && context.doc->getActiveDraftBlockName().isEmpty())
    {
        context.error = QStringLiteral("The pattern has no draft block yet. Create one in Seamly2D first (a base "
                                       "point is created with it), then draw the other points.");
    }
    return context;
}

//---------------------------------------------------------------------------------------------------------------------
double round3(double value)
{
    return qRound64(value * rounding_factor) / rounding_factor;
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject pointJson(quint32 id, const VPointF &point)
{
    return QJsonObject{{QStringLiteral("id"), static_cast<qint64>(id)},
                       {QStringLiteral("name"), point.name()},
                       {QStringLiteral("x"), round3(qApp->fromPixel(point.x()))},
                       {QStringLiteral("y"), round3(qApp->fromPixel(point.y()))}};
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject attributesOf(const QDomElement &element)
{
    QJsonObject result;
    const QDomNamedNodeMap attributes = element.attributes();
    for (int i = 0; i < attributes.count(); ++i)
    {
        const QDomAttr attribute = attributes.item(i).toAttr();
        result.insert(attribute.name(), attribute.value());
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QString stringArg(const QJsonObject &arguments, const char *key)
{
    return arguments.value(QLatin1String(key)).toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads an id argument and checks that it refers to an existing point of the active draft block.
bool pointArg(const PatternContext &context, const QJsonObject &arguments, const char *key, quint32 &id,
              QString &error)
{
    bool is_valid = false;
    const QJsonValue value = arguments.value(QLatin1String(key));
    if (!value.isDouble() || value.toDouble() < 1 || value.toDouble() != qFloor(value.toDouble()))
    {
        error = QStringLiteral("'%1' is required and must be the id of an existing point (see list_objects).")
                    .arg(QLatin1String(key));
    }
    else
    {
        id = static_cast<quint32>(value.toDouble());
        try
        {
            const QSharedPointer<VGObject> object = context.data->GetGObject(id);
            is_valid = !object.isNull() && object->getType() == GOType::Point;
            if (!is_valid)
            {
                error = QStringLiteral("'%1' = %2 is not a point.").arg(QLatin1String(key)).arg(id);
            }
        }
        catch (const VException &)
        {
            error = QStringLiteral("'%1' = %2 does not exist in the active draft block (see list_objects).")
                        .arg(QLatin1String(key)).arg(id);
        }
    }
    return is_valid;
}

//---------------------------------------------------------------------------------------------------------------------
/// Evaluates a formula without ever opening the "fix formula" dialog. Sets `error` when it is invalid.
bool checkFormula(const QHash<QString, QSharedPointer<VInternalVariable>> &variables, const QString &name,
                  const QString &formula, QString &error)
{
    bool is_valid = false;
    if (formula.isEmpty())
    {
        error = QStringLiteral("'%1' is required (a number or a formula such as \"10\" or \"waist_circ/4\").")
                    .arg(name);
    }
    else
    {
        try
        {
            Calculator calculator;
            const double value = calculator.EvalFormula(&variables, formula);
            is_valid = !qIsInf(value) && !qIsNaN(value);
            if (!is_valid)
            {
                error = QStringLiteral("Formula for '%1' (\"%2\") has no finite value.").arg(name, formula);
            }
        }
        catch (const qmu::QmuParserError &exception)
        {
            error = QStringLiteral("Invalid formula for '%1' (\"%2\"): %3").arg(name, formula, exception.GetMsg());
        }
    }
    return is_valid;
}

//---------------------------------------------------------------------------------------------------------------------
/// True if the element draws a visible line between the points `a` and `b`: either a `line` element, or an endLine
/// or alongLine point that is drawn together with a line from its base point.
bool drawsLineBetween(const QDomElement &element, quint32 a, quint32 b)
{
    quint32 from = NULL_ID;
    quint32 to = NULL_ID;
    if (element.tagName() == QLatin1String("line"))
    {
        from = element.attribute(AttrFirstPoint).toUInt();
        to = element.attribute(AttrSecondPoint).toUInt();
    }
    else if (element.tagName() == QLatin1String("point"))
    {
        const QString type = element.attribute(AttrType);
        to = element.attribute(QStringLiteral("id")).toUInt();
        if (type == VToolEndLine::ToolType)
        {
            from = element.attribute(AttrBasePoint).toUInt();
        }
        else if (type == VToolAlongLine::ToolType)
        {
            from = element.attribute(AttrFirstPoint).toUInt();
        }
    }
    return from != NULL_ID && to != NULL_ID && ((from == a && to == b) || (from == b && to == a));
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject stringProperty(const QString &description)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                       {QStringLiteral("description"), description}};
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject idProperty(const QString &description)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")},
                       {QStringLiteral("minimum"), 1},
                       {QStringLiteral("description"), description}};
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject emptySchema()
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                       {QStringLiteral("properties"), QJsonObject()}};
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads the id of an element of the calculation section and adds name and position when it is a point.
void addPointDetails(const PatternContext &context, quint32 id, QJsonObject &item)
{
    item.insert(QStringLiteral("id"), static_cast<qint64>(id));
    try
    {
        const QSharedPointer<VGObject> object = context.data->GetGObject(id);
        if (!object.isNull() && object->getType() == GOType::Point)
        {
            const QJsonObject position = pointJson(id, *context.data->GeometricObject<VPointF>(id));
            item.insert(QStringLiteral("name"), position.value(QStringLiteral("name")));
            item.insert(QStringLiteral("x"), position.value(QStringLiteral("x")));
            item.insert(QStringLiteral("y"), position.value(QStringLiteral("y")));
        }
    }
    catch (const VException &)
    {
        // Not a geometric object of the container (for example a line); the definition is enough.
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Filters of `list_objects`; an empty member means "no filter".
struct ObjectFilter
{
    QString element;
    QString type;
    QString name_contains;
    QSet<quint32> ids;
    QString error;

    bool accepts(const QDomElement &element_node) const
    {
        const bool element_ok = element.isEmpty() || element_node.tagName() == element;
        const bool type_ok = type.isEmpty() || element_node.attribute(AttrType) == type;
        const bool name_ok = name_contains.isEmpty()
            || element_node.attribute(QStringLiteral("name")).contains(name_contains, Qt::CaseInsensitive);
        const bool id_ok = ids.isEmpty() || ids.contains(element_node.attribute(QStringLiteral("id")).toUInt());
        return element_ok && type_ok && name_ok && id_ok;
    }
};

//---------------------------------------------------------------------------------------------------------------------
ObjectFilter parseObjectFilter(const QJsonObject &arguments)
{
    ObjectFilter filter;
    filter.element = stringArg(arguments, "element");
    filter.type = stringArg(arguments, "type");
    filter.name_contains = stringArg(arguments, "name_contains");
    const QJsonValue ids_value = arguments.value(QStringLiteral("ids"));
    if (ids_value.isArray())
    {
        const QJsonArray ids = ids_value.toArray();
        for (const QJsonValue &id : ids)
        {
            filter.ids.insert(static_cast<quint32>(id.toDouble()));
        }
    }
    else if (!ids_value.isUndefined() && !ids_value.isNull())
    {
        filter.error = QStringLiteral("'ids' must be an array of object ids.");
    }
    return filter;
}

//---------------------------------------------------------------------------------------------------------------------
/// One entry of `list_objects`: element type, stored definition, child elements and, for points, the position.
QJsonObject objectJson(const PatternContext &context, const QDomElement &element)
{
    // Presentation details do not matter for constructing; leave them out.
    static const QStringList noise{QStringLiteral("mx"), QStringLiteral("my"), QStringLiteral("showPointName"),
                                   QStringLiteral("showLabel"), QStringLiteral("lineColor"),
                                   QStringLiteral("lineWeight"), QStringLiteral("penStyle"), QStringLiteral("color")};
    QJsonObject definition = attributesOf(element);
    for (const QString &key : noise)
    {
        definition.remove(key);
    }
    QJsonObject item{{QStringLiteral("element"), element.tagName()}, {QStringLiteral("definition"), definition}};

    QJsonArray children;
    for (QDomNode child = element.firstChild(); !child.isNull(); child = child.nextSibling())
    {
        if (child.isElement() && child.toElement().tagName() != QLatin1String("node"))
        {
            children.append(attributesOf(child.toElement()));
        }
    }
    if (!children.isEmpty())
    {
        item.insert(QStringLiteral("children"), children);
    }

    bool is_id = false;
    const quint32 id = element.attribute(QStringLiteral("id")).toUInt(&is_id);
    if (is_id)
    {
        addPointDetails(context, id, item);
    }
    return item;
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks the arguments of `add_point` and fills `request`; `request.error` is empty when they are fine.
PointRequest parsePointRequest(const PatternContext &context, const QJsonObject &arguments)
{
    PointRequest request;
    request.type = stringArg(arguments, "type");
    request.name = stringArg(arguments, "name");
    request.length = stringArg(arguments, "length");
    request.angle = stringArg(arguments, "angle");

    QHash<QString, QSharedPointer<VInternalVariable>> variables = *context.data->DataVariables();
    const bool is_end_line = request.type == VToolEndLine::ToolType;
    const bool is_along_line = request.type == VToolAlongLine::ToolType;
    if (!is_end_line && !is_along_line)
    {
        request.error = QStringLiteral("Unsupported point type \"%1\". Supported: %2, %3.")
                            .arg(request.type, VToolEndLine::ToolType, VToolAlongLine::ToolType);
    }
    else if (request.name.isEmpty())
    {
        request.name = context.doc->GenerateLabel(LabelType::NewLabel);
    }
    else if (!VContainer::IsUnique(request.name))
    {
        request.error = QStringLiteral("The name \"%1\" is already used. Choose another or omit 'name'.")
                            .arg(request.name);
    }

    if (request.error.isEmpty() && pointArg(context, arguments, "base_point_id", request.base_id, request.error))
    {
        if (is_end_line)
        {
            if (checkFormula(variables, QStringLiteral("length"), request.length, request.error))
            {
                checkFormula(variables, QStringLiteral("angle"), request.angle, request.error);
            }
        }
        else if (pointArg(context, arguments, "second_point_id", request.second_id, request.error))
        {
            if (request.base_id == request.second_id)
            {
                request.error = QStringLiteral("'base_point_id' and 'second_point_id' must differ.");
            }
            else
            {
                // "CurrentLength" (the length of the line between both points) may be used in the formula.
                const QSharedPointer<VPointF> first = context.data->GeometricObject<VPointF>(request.base_id);
                const QSharedPointer<VPointF> second = context.data->GeometricObject<VPointF>(request.second_id);
                variables.insert(currentLength,
                                 QSharedPointer<VInternalVariable>(
                                     new VLengthLine(first.data(), request.base_id, second.data(),
                                                     request.second_id, *context.data->GetPatternUnit())));
                checkFormula(variables, QStringLiteral("length"), request.length, request.error);
            }
        }
    }
    return request;
}

//---------------------------------------------------------------------------------------------------------------------
/// Creates the point like the tool dialog does. Returns the new id, or NULL_ID with `error` set.
quint32 createPoint(const PatternContext &context, const PointRequest &request, QString &error)
{
    quint32 new_id = NULL_ID;
    // The tool functions take non-const strings.
    QString name = request.name;
    QString length = request.length;
    QString angle = request.angle;
    QUndoStack *stack = qApp->getUndoStack();
    stack->beginMacro(QObject::tr("MCP: add point %1").arg(name));
    try
    {
        if (request.type == VToolEndLine::ToolType)
        {
            VToolEndLine *tool = VToolEndLine::Create(0, name, LineTypeSolidLine, DefaultLineWeight,
                                                      ColorBlack, length, angle, request.base_id, 5,
                                                      10, true, context.scene, context.doc, context.data,
                                                      Document::FullParse, Source::FromGui);
            new_id = tool != nullptr ? tool->getId() : NULL_ID;
        }
        else
        {
            VToolAlongLine *tool = VToolAlongLine::Create(0, name, LineTypeSolidLine, DefaultLineWeight,
                                                          ColorBlack, length, request.base_id,
                                                          request.second_id, 5, 10, true, context.scene,
                                                          context.doc, context.data, Document::FullParse,
                                                          Source::FromGui);
            new_id = tool != nullptr ? tool->getId() : NULL_ID;
        }
    }
    catch (const VException &exception)
    {
        error = QStringLiteral("Could not create the point: %1").arg(exception.ErrorMessage());
    }
    stack->endMacro();
    if (new_id == NULL_ID && error.isEmpty())
    {
        error = QStringLiteral("The point could not be created.");
    }
    return new_id;
}

//---------------------------------------------------------------------------------------------------------------------
/// True when a line between the two points is already drawn, either as a `line` or by a point tool.
bool lineExists(const PatternContext &context, quint32 first, quint32 second)
{
    bool exists = false;
    QDomElement calculation;
    if (context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, calculation))
    {
        for (QDomNode node = calculation.firstChild(); !node.isNull() && !exists; node = node.nextSibling())
        {
            exists = drawsLineBetween(node.toElement(), first, second);
        }
    }
    return exists;
}

//---------------------------------------------------------------------------------------------------------------------
QMap<quint32, QString> variableNamesByIndex(const QMap<QString, QSharedPointer<CustomVariable>> &all)
{
    QMap<quint32, QString> by_index;
    for (auto it = all.constBegin(); it != all.constEnd(); ++it)
    {
        by_index.insert(it.value()->getIndex(), it.key());
    }
    return by_index;
}

//---------------------------------------------------------------------------------------------------------------------
McpTool readOnlyTool(const QString &name, const QString &description, const QJsonObject &schema,
                     const McpToolHandler &handler)
{
    McpTool tool;
    tool.name = name;
    tool.description = description;
    tool.input_schema = schema;
    tool.read_only = true;
    tool.handler = handler;
    return tool;
}

//---------------------------------------------------------------------------------------------------------------------
McpTool editingTool(const QString &name, const QString &description, const QJsonObject &schema,
                    const McpToolHandler &handler)
{
    McpTool tool = readOnlyTool(name, description, schema, handler);
    tool.read_only = false;
    return tool;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::getPatternInfo(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    McpToolResult result;
    const PatternContext context = currentContext(false);
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else
    {
        QJsonArray blocks;
        const QDomNodeList draft_blocks = context.doc->elementsByTagName(VAbstractPattern::TagDraftBlock);
        for (int i = 0; i < draft_blocks.count(); ++i)
        {
            blocks.append(draft_blocks.at(i).toElement().attribute(AttrName));
        }
        const QJsonObject info{
            {QStringLiteral("unit"), UnitsToStr(qApp->patternUnit())},
            {QStringLiteral("file"), qApp->getFilePath()},
            {QStringLiteral("modified"), context.doc->IsModified() || !qApp->getUndoStack()->isClean()},
            {QStringLiteral("activeDraftBlock"), context.doc->getActiveDraftBlockName()},
            {QStringLiteral("draftBlocks"), blocks},
            {QStringLiteral("measurementFile"), context.doc->MPath()},
            {QStringLiteral("geometricObjects"), context.data->DataGObjects()->size()}};
        result = McpToolResult::ok(QStringLiteral("Pattern info:"), info);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::listObjects(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    const ObjectFilter filter = parseObjectFilter(arguments);
    QDomElement calculation;
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else if (!filter.error.isEmpty())
    {
        result = McpToolResult::error(filter.error);
    }
    else if (!context.doc->getActiveNodeElement(VAbstractPattern::TagCalculation, calculation))
    {
        result = McpToolResult::error(QStringLiteral("The active draft block has no calculation section."));
    }
    else
    {
        int total = 0;
        QJsonArray objects;
        for (QDomNode node = calculation.firstChild(); !node.isNull(); node = node.nextSibling())
        {
            const QDomElement element = node.toElement();
            if (!element.isNull())
            {
                ++total;
                if (filter.accepts(element))
                {
                    objects.append(objectJson(context, element));
                }
            }
        }
        const QString unit = UnitsToStr(qApp->patternUnit());
        const QString block = context.doc->getActiveDraftBlockName();
        result = McpToolResult::ok(
            QStringLiteral("%1 of %2 object(s) in draft block \"%3\" (unit: %4; y grows downwards). Use the ids as "
                           "references.").arg(objects.size()).arg(total).arg(block, unit),
            QJsonObject{{QStringLiteral("draftBlock"), block},
                        {QStringLiteral("total"), total},
                        {QStringLiteral("unit"), unit},
                        {QStringLiteral("objects"), objects}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::listVariables(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    McpToolResult result;
    const PatternContext context = currentContext(false);
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else
    {
        QJsonArray variables;
        const QMap<QString, QSharedPointer<CustomVariable>> all = context.data->variablesData();
        const QMap<quint32, QString> by_index = variableNamesByIndex(all);
        for (auto it = by_index.constBegin(); it != by_index.constEnd(); ++it)
        {
            const QSharedPointer<CustomVariable> variable = all.value(it.value());
            variables.append(QJsonObject{{QStringLiteral("name"), variable->GetName().mid(CustomIncrSign.size())},
                                         {QStringLiteral("reference"), variable->GetName()},
                                         {QStringLiteral("formula"), variable->GetFormula()},
                                         {QStringLiteral("value"), round3(*variable->GetValue())},
                                         {QStringLiteral("valid"), variable->IsFormulaOk()},
                                         {QStringLiteral("description"), variable->GetDescription()}});
        }

        QStringList names;
        const QHash<QString, QSharedPointer<VInternalVariable>> *internal = context.data->DataVariables();
        for (auto it = internal->constBegin(); it != internal->constEnd(); ++it)
        {
            if (it.value()->GetType() == VarType::Measurement)
            {
                names << it.key();
            }
        }
        names.sort();
        QJsonArray measurements;
        for (const QString &name : names)
        {
            const VInternalVariable *variable = internal->value(name).data();
            measurements.append(QJsonObject{{QStringLiteral("name"), name},
                                            {QStringLiteral("value"), round3(variable->GetValue())}});
        }
        const QString unit = UnitsToStr(qApp->patternUnit());
        result = McpToolResult::ok(
            QStringLiteral("%1 variable(s), %2 measurement(s) (unit: %3). In formulas write a variable as its "
                           "'reference' (#name) and a measurement by its name.")
                .arg(variables.size()).arg(measurements.size()).arg(unit),
            QJsonObject{{QStringLiteral("unit"), unit},
                        {QStringLiteral("variables"), variables},
                        {QStringLiteral("measurements"), measurements}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addPoint(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    if (!context.isValid())
    {
        result = McpToolResult::error(context.error);
    }
    else
    {
        const PointRequest request = parsePointRequest(context, arguments);
        QString error = request.error;
        const quint32 new_id = error.isEmpty() ? createPoint(context, request, error) : NULL_ID;
        if (new_id == NULL_ID)
        {
            result = McpToolResult::error(error);
        }
        else
        {
            const QSharedPointer<VPointF> point = context.data->GeometricObject<VPointF>(new_id);
            result = McpToolResult::ok(QStringLiteral("Added point %1 (id %2). Undo removes it.")
                                           .arg(point->name()).arg(new_id),
                                       pointJson(new_id, *point));
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addLine(const QJsonObject &arguments)
{
    McpToolResult result;
    const PatternContext context = currentContext(true);
    QString error = context.error;
    quint32 first = NULL_ID;
    quint32 second = NULL_ID;
    if (error.isEmpty() && pointArg(context, arguments, "first_point_id", first, error)
        && pointArg(context, arguments, "second_point_id", second, error))
    {
        if (first == second)
        {
            error = QStringLiteral("'first_point_id' and 'second_point_id' must differ.");
        }
        else if (lineExists(context, first, second))
        {
            error = QStringLiteral("There is already a line between points %1 and %2.").arg(first).arg(second);
        }
    }

    quint32 new_id = NULL_ID;
    if (error.isEmpty())
    {
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: add line"));
        try
        {
            VToolLine *tool = VToolLine::Create(0, first, second, LineTypeSolidLine, DefaultLineWeight, ColorBlack,
                                                context.scene, context.doc, context.data, Document::FullParse,
                                                Source::FromGui);
            new_id = tool != nullptr ? tool->getId() : NULL_ID;
        }
        catch (const VException &exception)
        {
            error = QStringLiteral("Could not create the line: %1").arg(exception.ErrorMessage());
        }
        stack->endMacro();
        if (new_id == NULL_ID && error.isEmpty())
        {
            error = QStringLiteral("The line could not be created.");
        }
    }

    if (error.isEmpty())
    {
        result = McpToolResult::ok(QStringLiteral("Added line between points %1 and %2 (id %3). Undo removes it.")
                                       .arg(first).arg(second).arg(new_id),
                                   QJsonObject{{QStringLiteral("id"), static_cast<qint64>(new_id)},
                                               {QStringLiteral("firstPointId"), static_cast<qint64>(first)},
                                               {QStringLiteral("secondPointId"), static_cast<qint64>(second)}});
    }
    else
    {
        result = McpToolResult::error(error);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::undoRedo(const QJsonObject &arguments, bool undo)
{
    McpToolResult result;
    const QJsonValue steps_value = arguments.value(QStringLiteral("steps"));
    const int steps = steps_value.isDouble() ? static_cast<int>(steps_value.toDouble()) : 1;
    if (steps < 1 || steps > steps_max)
    {
        result = McpToolResult::error(QStringLiteral("'steps' must be from 1 to %1.").arg(steps_max));
    }
    else
    {
        QUndoStack *stack = qApp->getUndoStack();
        QJsonArray done;
        bool can_continue = true;
        for (int i = 0; i < steps && can_continue; ++i)
        {
            can_continue = undo ? stack->canUndo() : stack->canRedo();
            if (can_continue)
            {
                done.append(undo ? stack->undoText() : stack->redoText());
                undo ? stack->undo() : stack->redo();
            }
        }
        if (done.isEmpty())
        {
            result = McpToolResult::error(undo ? QStringLiteral("There is nothing to undo.")
                                               : QStringLiteral("There is nothing to redo."));
        }
        else
        {
            result = McpToolResult::ok(QStringLiteral("%1 %2 step(s).")
                                           .arg(undo ? QStringLiteral("Undid") : QStringLiteral("Redid"))
                                           .arg(done.size()),
                                       QJsonObject{{QStringLiteral("steps"), done}});
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
void PatternEditor::registerTools(McpToolRegistry &registry)
{
    registry.registerTool(readOnlyTool(
        QStringLiteral("get_pattern_info"),
        QStringLiteral("Returns the state of the pattern open in Seamly2D: unit, file path, whether it has unsaved "
                       "changes, the draft blocks (and which one is active), the measurement file and how many "
                       "geometric objects exist. Call this first."),
        emptySchema(), [](const QJsonObject &arguments) { return PatternEditor::getPatternInfo(arguments); }));

    const QJsonObject list_properties{
        {QStringLiteral("element"), stringProperty(QStringLiteral("Only this kind of element, e.g. \"point\" or "
                                                                  "\"line\"."))},
        {QStringLiteral("type"), stringProperty(QStringLiteral("Only this type, e.g. \"endLine\" or "
                                                               "\"alongLine\"."))},
        {QStringLiteral("name_contains"), stringProperty(QStringLiteral("Only objects whose name contains this text "
                                                                        "(case-insensitive)."))},
        {QStringLiteral("ids"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                            {QStringLiteral("items"),
                                             QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}},
                                            {QStringLiteral("description"), QStringLiteral("Only these ids.")}}}};
    registry.registerTool(readOnlyTool(
        QStringLiteral("list_objects"),
        QStringLiteral("Lists the objects (points, lines, ...) of the active draft block in construction order. Each "
                       "entry has its element type, its stored definition (formulas, referenced ids) and, for "
                       "points, id, name and position (x, y in the pattern unit, y grows downwards). Use the ids as "
                       "references when drawing. Use the optional filters (they combine) to list only what you "
                       "need."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), list_properties}},
        [](const QJsonObject &arguments) { return PatternEditor::listObjects(arguments); }));

    registry.registerTool(readOnlyTool(
        QStringLiteral("list_variables"),
        QStringLiteral("Lists the custom variables (increments) with name, formula, value and description, and the "
                       "measurements of the loaded measurement file with their values (pattern unit). In formulas a "
                       "variable is written as its 'reference' (#name) and a measurement by its name."),
        emptySchema(), [](const QJsonObject &arguments) { return PatternEditor::listVariables(arguments); }));

    QJsonObject point_properties;
    point_properties.insert(QStringLiteral("type"),
                            QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                                        {QStringLiteral("enum"), QJsonArray{VToolEndLine::ToolType,
                                                                            VToolAlongLine::ToolType}},
                                        {QStringLiteral("description"), QStringLiteral("Kind of point to add.")}});
    point_properties.insert(QStringLiteral("base_point_id"),
                            idProperty(QStringLiteral("Id of the point to start from.")));
    point_properties.insert(QStringLiteral("second_point_id"),
                            idProperty(QStringLiteral("alongLine: id of the point that gives the line direction.")));
    point_properties.insert(QStringLiteral("length"),
                            stringProperty(QStringLiteral("Number or formula in the pattern unit, e.g. \"10\".")));
    point_properties.insert(QStringLiteral("angle"),
                            stringProperty(QStringLiteral("endLine only: number or formula in degrees (0 = right, "
                                                          "90 = up, 180 = left, 270 = down on the screen).")));
    point_properties.insert(QStringLiteral("name"),
                            stringProperty(QStringLiteral("Optional point name; generated when omitted.")));
    registry.registerTool(editingTool(
        QStringLiteral("add_point"),
        QStringLiteral("Adds one point to the active draft block; it is one undo step. Types: endLine = point at "
                       "'length' and 'angle' from 'base_point_id'; alongLine = point on the line from "
                       "'base_point_id' towards 'second_point_id' at distance 'length' from the base point "
                       "('CurrentLength' = the whole line length may be used in the formula). Lengths may use "
                       "measurements and variables. Call list_objects first to get the ids. Errors leave the "
                       "pattern unchanged."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"), point_properties},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("type"), QStringLiteral("base_point_id"),
                                                            QStringLiteral("length")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addPoint(arguments); }));

    registry.registerTool(editingTool(
        QStringLiteral("add_line"),
        QStringLiteral("Draws a straight line between two existing points of the active draft block; it is one undo "
                       "step. endLine and alongLine points already draw a line to their base point; a second line "
                       "between the same two points is refused."),
        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                    {QStringLiteral("properties"),
                     QJsonObject{{QStringLiteral("first_point_id"), idProperty(QStringLiteral("Id of a point."))},
                                 {QStringLiteral("second_point_id"), idProperty(QStringLiteral("Id of another "
                                                                                                "point."))}}},
                    {QStringLiteral("required"), QJsonArray{QStringLiteral("first_point_id"),
                                                            QStringLiteral("second_point_id")}}},
        [](const QJsonObject &arguments) { return PatternEditor::addLine(arguments); }));

    const QJsonObject steps_schema{
        {QStringLiteral("type"), QStringLiteral("object")},
        {QStringLiteral("properties"),
         QJsonObject{{QStringLiteral("steps"), idProperty(QStringLiteral("How many steps (1-50)."))}}}};
    registry.registerTool(editingTool(
        QStringLiteral("undo"),
        QStringLiteral("Undoes the most recent step of the undo stack (like Ctrl+Z; it may be a step the user made "
                       "by hand), 'steps' times (default 1). The result lists what was undone."),
        steps_schema, [](const QJsonObject &arguments) { return PatternEditor::undoRedo(arguments, true); }));
    registry.registerTool(editingTool(
        QStringLiteral("redo"),
        QStringLiteral("Redoes the step that was undone last (like Ctrl+Y), 'steps' times (default 1)."),
        steps_schema, [](const QJsonObject &arguments) { return PatternEditor::undoRedo(arguments, false); }));
}
