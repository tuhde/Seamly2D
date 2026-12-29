/***************************************************************************
 **  @file   pattern_editor_window.cpp
 **
 **  @brief  MCP tools that work on the main window: draft blocks and saving.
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

// These functions are friends of MainWindow (see mainwindow.h) and drive it like the user does through its menus.

#include "pattern_editor.h"

#include <functional>

#include <QBuffer>
#include <QCheckBox>
#include <QDir>
#include <QDomElement>
#include <QDomNamedNodeMap>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QUndoStack>

#include "../core/application_2d.h"
#include "../mainwindow.h"
#include "../xml/vpattern.h"
#include "ui_mainwindow.h"
#include "../../../libs/ifc/xml/vpatternconverter.h"
#include "../../../libs/vgeometry/vpointf.h"
#include "../../../libs/vmisc/def.h"
#include "../../../libs/vmisc/vlockguard.h"
#include "../../../libs/vpatterndb/vcontainer.h"
#include "../../../libs/vpatterndb/vpiece.h"
#include "../../../libs/vpatterndb/vpiecenode.h"
#include "../../../libs/vpatterndb/vpiecepath.h"
#include "../../../libs/vtools/tools/pattern_piece_tool.h"
#include "../../../libs/vtools/undocommands/delete_draftblock.h"
#include "../../../libs/vtools/undocommands/rename_draftblock.h"
#include "../../../libs/vwidgets/mouse_coordinates.h"
#include "../../../libs/vwidgets/vmaingraphicsscene.h"
#include "../../../libs/vwidgets/vmaingraphicsview.h"

namespace
{
const double rounding_factor = 1000.0;
const int default_image_size = 1000;
const int min_image_size = 200;
const int max_image_size = 2000;
const double image_margin = 0.04;   // of the longer side, around the drawing
const QString autosave_postfix = QStringLiteral(".autosave");   // as in mainwindow.cpp

//---------------------------------------------------------------------------------------------------------------------
QString stringArg(const QJsonObject &arguments, const char *key)
{
    return arguments.value(QLatin1String(key)).toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
VPattern *currentPattern()
{
    return qobject_cast<VPattern *>(qApp->getCurrentDocument());
}

//---------------------------------------------------------------------------------------------------------------------
/// The main window; sets `error` when there is none.
MainWindow *mainWindow(QString &error)
{
    MainWindow *window = qobject_cast<MainWindow *>(qApp->getMainWindow());
    if (window == nullptr)
    {
        error = QStringLiteral("The Seamly2D main window is not available.");
    }
    return window;
}

//---------------------------------------------------------------------------------------------------------------------
QString blockList(const QStringList &names)
{
    return names.isEmpty() ? QStringLiteral("none") : names.join(QStringLiteral(", "));
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks the name and unit of a new draft block. `blocks` are the existing draft blocks. Returns the name to use
/// (a generated one when none was given); sets `error` when something is wrong.
QString checkNewDraftBlock(const QStringList &blocks, const QString &name, const QString &unit, QString &error)
{
    const bool first = blocks.isEmpty();
    QString block_name = name;
    if (block_name.isEmpty())
    {
        block_name = first ? QObject::tr("Draft block 1") : QObject::tr("Draft Block %1").arg(blocks.size() + 1);
    }
    if (blocks.contains(block_name))
    {
        error = QStringLiteral("A draft block named \"%1\" already exists.").arg(block_name);
    }
    else if (!unit.isEmpty() && unit != QLatin1String("mm") && unit != QLatin1String("cm")
             && unit != QLatin1String("inch"))
    {
        error = QStringLiteral("Unknown unit \"%1\". Use \"mm\", \"cm\" or \"inch\".").arg(unit);
    }
    else if (!first && !unit.isEmpty() && unit != UnitsToStr(qApp->patternUnit()))
    {
        error = QStringLiteral("The pattern unit is \"%1\" and cannot be changed after the first draft block.")
                    .arg(UnitsToStr(qApp->patternUnit()));
    }
    return block_name;
}

//---------------------------------------------------------------------------------------------------------------------
/// The only point of the container: the base point of the draft block that was just created.
QJsonObject basePointJson(const VContainer *data)
{
    QJsonObject base_point;
    const QHash<quint32, QSharedPointer<VGObject>> *objects = data->DataGObjects();
    for (auto it = objects->constBegin(); it != objects->constEnd() && base_point.isEmpty(); ++it)
    {
        if (it.value()->getType() == GOType::Point)
        {
            const QSharedPointer<VPointF> point = data->GeometricObject<VPointF>(it.key());
            base_point = QJsonObject{
                {QStringLiteral("id"), static_cast<qint64>(it.key())},
                {QStringLiteral("name"), point->name()},
                {QStringLiteral("x"), qRound64(qApp->fromPixel(point->x()) * rounding_factor) / rounding_factor},
                {QStringLiteral("y"), qRound64(qApp->fromPixel(point->y()) * rounding_factor) / rounding_factor}};
        }
    }
    return base_point;
}

//---------------------------------------------------------------------------------------------------------------------
/// All ids (of objects, nodes, pieces, ...) inside an element.
void collectIds(const QDomElement &element, QSet<quint32> &ids)
{
    bool is_number = false;
    const quint32 id = element.attribute(QStringLiteral("id")).toUInt(&is_number);
    if (is_number)
    {
        ids.insert(id);
    }
    for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
    {
        collectIds(child, ids);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Names of the pieces that still use objects with one of the `ids`.
QStringList piecesUsing(const VContainer *data, const QSet<quint32> &ids)
{
    QStringList users;
    const QHash<quint32, VPiece> *pieces = data->DataPieces();
    for (auto it = pieces->constBegin(); it != pieces->constEnd(); ++it)
    {
        const QVector<VPieceNode> nodes = it.value().GetPath().getNodes();
        const bool uses = std::any_of(nodes.constBegin(), nodes.constEnd(),
                                      [&ids](const VPieceNode &node) { return ids.contains(node.GetId()); });
        if (uses)
        {
            users << it.value().GetName();
        }
    }
    return users;
}

//---------------------------------------------------------------------------------------------------------------------
/// Objects in `element` that refer to one of the `ids` (same attribute rule as delete_object).
void collectReferences(const QDomElement &element, const QSet<quint32> &ids, QStringList &dependents)
{
    static const QRegularExpression reference_attribute(
        QStringLiteral("point|line[12]|arc|curve|center|spline|path|object|axis"),
        QRegularExpression::CaseInsensitiveOption);
    const QDomNamedNodeMap attributes = element.attributes();
    bool refers = false;
    for (int i = 0; i < attributes.count() && !refers; ++i)
    {
        const QDomAttr attribute = attributes.item(i).toAttr();
        bool is_number = false;
        const quint32 value = attribute.value().toUInt(&is_number);
        refers = is_number && ids.contains(value) && attribute.name().contains(reference_attribute)
                 && element.attribute(QStringLiteral("id")).toUInt() != value;
    }
    if (refers)
    {
        const QString label = element.attribute(QStringLiteral("name"));
        dependents << QStringLiteral("%1 (id %2)").arg(label.isEmpty() ? element.tagName() : label,
                                                       element.attribute(QStringLiteral("id")));
    }
    for (QDomElement child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
    {
        collectReferences(child, ids, dependents);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks that the draft block can be deleted without breaking the pattern; sets `error` when it cannot.
void checkDraftBlockDeletable(const QString &name, int block_count, QString &error)
{
    VAbstractPattern *doc = qApp->getCurrentDocument();
    const VContainer *data = qApp->getCurrentData();
    QSet<quint32> ids;
    collectIds(doc->getDraftBlockElement(name), ids);
    // Objects of the block that a piece still uses: deleting them would leave the piece broken.
    const QStringList users = piecesUsing(data, ids);
    // Objects of other draft blocks that refer to this block's objects: the pattern could not be parsed any more.
    QStringList dependents;
    const QDomNodeList blocks = doc->documentElement().elementsByTagName(VAbstractPattern::TagDraftBlock);
    for (int i = 0; i < blocks.count(); ++i)
    {
        const QDomElement block = blocks.at(i).toElement();
        if (block.attribute(QStringLiteral("name")) != name)
        {
            collectReferences(block, ids, dependents);
        }
    }
    if (block_count <= 1)
    {
        error = QStringLiteral("\"%1\" is the only draft block and cannot be deleted. Rename it instead.").arg(name);
    }
    else if (!users.isEmpty())
    {
        error = QStringLiteral("Draft block \"%1\" is still used by the pieces: %2. Delete those pieces first.")
                    .arg(name, users.join(QStringLiteral(", ")));
    }
    else if (!dependents.isEmpty())
    {
        error = QStringLiteral("Objects of draft block \"%1\" are used by other draft blocks: %2. Delete or change "
                               "those first.").arg(name, dependents.join(QStringLiteral(", ")));
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Files the user already allowed the MCP tools to write to in this session.
QSet<QString> &allowedFiles()
{
    static QSet<QString> allowed;
    return allowed;
}

//---------------------------------------------------------------------------------------------------------------------
/// Asks the user whether the tool may access `key` (a file path). Remembered for the session when the box is ticked.
bool confirmFileAccess(QWidget *parent, const QString &title, const QString &text, const QString &key)
{
    bool allowed = allowedFiles().contains(key);
    // Test hook (like SEAMLY_MCP_TOKEN): automated tests cannot click a dialog. Never set this in normal use.
    if (!allowed && !qEnvironmentVariableIsSet("SEAMLY_MCP_ASSUME_YES"))
    {
        QMessageBox box(parent);
        box.setIcon(QMessageBox::Question);
        box.setWindowTitle(title);
        box.setText(text);
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::No);
        QCheckBox *remember = new QCheckBox(QObject::tr("Don't ask again for this in this session"), &box);
        box.setCheckBox(remember);
        allowed = box.exec() == QMessageBox::Yes;
        if (allowed && remember->isChecked())
        {
            allowedFiles().insert(key);
        }
    }
    else
    {
        allowed = true;
    }
    return allowed;
}

//---------------------------------------------------------------------------------------------------------------------
/// The file to save to: `path` (absolute, ending in the pattern extension) or the current file. Sets `error` when
/// there is none or it cannot be written.
QString saveTarget(const QString &path, const QString &current, QString &error)
{
    QString target = path;
    if (target.isEmpty())
    {
        target = current;
        if (target.isEmpty())
        {
            error = QStringLiteral("The pattern has no file yet: give 'path' (absolute, ending in .%1).")
                        .arg(sm2dExt);
        }
    }
    else if (!QFileInfo(target).isAbsolute())
    {
        error = QStringLiteral("'path' must be an absolute path.");
    }
    else
    {
        if (QFileInfo(target).suffix().isEmpty())
        {
            target += QLatin1String(".") + sm2dExt;
        }
        if (QFileInfo(target).suffix() != sm2dExt)
        {
            error = QStringLiteral("Pattern files must end in .%1 (got \"%2\").")
                        .arg(sm2dExt, QFileInfo(target).fileName());
        }
    }
    if (error.isEmpty())
    {
        target = QDir::cleanPath(target);
        const QFileInfo info(target);
        const bool writable = info.exists() ? info.isWritable()
                                            : QFileInfo(info.dir().absolutePath()).isWritable();
        if (!info.dir().exists())
        {
            error = QStringLiteral("The folder \"%1\" does not exist.").arg(info.dir().absolutePath());
        }
        else if (!writable)
        {
            error = QStringLiteral("\"%1\" is not writable.").arg(target);
        }
    }
    return target;
}

//---------------------------------------------------------------------------------------------------------------------
/// The scenes and the view of the main window, which only a friend can reach.
struct ViewParts
{
    VMainGraphicsView  *view = nullptr;
    VMainGraphicsScene *draft_scene = nullptr;
    VMainGraphicsScene *piece_scene = nullptr;
    int                 block_count = 0;
};

//---------------------------------------------------------------------------------------------------------------------
/// Zooms like the toolbar does. `target` is "all", "block" or "piece"; sets `error` when that is not possible.
void zoomTo(const ViewParts &parts, const QString &target, quint32 piece_id, QString &error)
{
    if (parts.block_count == 0)
    {
        error = QStringLiteral("There is nothing to show yet.");
    }
    else if (target == QLatin1String("all"))
    {
        parts.view->zoomToFit();   // the toolbar's "Zoom fit"
    }
    else if (target == QLatin1String("block"))
    {
        // What the toolbar's "Zoom selected" does in the draft view.
        const QRectF rect = currentPattern()->ActiveDrawBoundingRect();
        if (qApp->getCurrentScene() != parts.draft_scene)
        {
            error = QStringLiteral("The draft block can only be shown in the draft view (switch with show_mode).");
        }
        else if (rect.isEmpty())
        {
            error = QStringLiteral("The active draft block has nothing to show yet.");
        }
        else
        {
            parts.view->zoomToRect(rect);
        }
    }
    else if (target == QLatin1String("piece"))
    {
        QGraphicsItem *item = qobject_cast<PatternPieceTool *>(VAbstractPattern::getTool(piece_id));
        if (qApp->getCurrentScene() != parts.piece_scene)
        {
            error = QStringLiteral("A piece can only be shown in the piece view (switch with show_mode).");
        }
        else if (item == nullptr)
        {
            error = QStringLiteral("There is no piece with id %1 (see list_pieces).").arg(piece_id);
        }
        else
        {
            QRectF rect = item->boundingRect();
            rect.translate(item->scenePos());
            parts.view->zoomToRect(rect);
        }
    }
    else
    {
        error = QStringLiteral("Unknown target \"%1\". Use \"all\", \"block\" or \"piece\".").arg(target);
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// What the user currently sees, at most `max_size` pixels on the longer side.
QImage windowImage(QGraphicsView *view, int max_size)
{
    QImage image = view->viewport()->grab().toImage();
    if (qMax(image.width(), image.height()) > max_size)
    {
        image = image.scaled(max_size, max_size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

//---------------------------------------------------------------------------------------------------------------------
/// Everything in the scene, independent of the window size and zoom. Null when the scene is empty.
QImage sceneImage(QGraphicsScene *scene, int max_size)
{
    QImage image;
    QRectF source = scene->itemsBoundingRect();
    if (source.isValid() && !source.isEmpty())
    {
        const double margin = qMax(source.width(), source.height()) * image_margin;
        source.adjust(-margin, -margin, margin, margin);
        const double scale = max_size / qMax(source.width(), source.height());
        const QSize size(qMax(1, qRound(source.width() * scale)), qMax(1, qRound(source.height() * scale)));
        image = QImage(size, QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        scene->render(&painter, QRectF(QPointF(0, 0), QSizeF(size)), source, Qt::KeepAspectRatio);
        painter.end();
    }
    return image;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::fitView(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QString target = stringArg(arguments, "target").isEmpty() ? QStringLiteral("all")
                                                                    : stringArg(arguments, "target");
    const QJsonValue id = arguments.value(QStringLiteral("piece_id"));
    if (window != nullptr && target == QLatin1String("piece") && (!id.isDouble() || id.toDouble() < 1))
    {
        error = QStringLiteral("'piece_id' is required for target \"piece\" (see list_pieces).");
    }
    if (error.isEmpty())
    {
        const ViewParts parts{window->ui->view, window->draftScene, window->pieceScene,
                              window->draft_block_combobox->count()};
        zoomTo(parts, target, static_cast<quint32>(id.toDouble()), error);
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        static const QHash<QString, QString> what{{QStringLiteral("all"), QStringLiteral("the whole drawing")},
                                                  {QStringLiteral("block"), QStringLiteral("the active draft block")},
                                                  {QStringLiteral("piece"), QStringLiteral("the piece")}};
        result = McpToolResult::ok(QStringLiteral("Zoomed the canvas to %1.").arg(what.value(target)));
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::showMode(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QString mode = stringArg(arguments, "mode");
    if (window != nullptr && window->draft_block_combobox->count() == 0)
    {
        error = QStringLiteral("The pattern has no draft block yet.");
    }
    else if (window != nullptr && mode == QLatin1String("draft"))
    {
        window->showDraftMode(true);
    }
    else if (window != nullptr && mode == QLatin1String("piece"))
    {
        if (qApp->getCurrentData()->DataPieces()->isEmpty())
        {
            error = QStringLiteral("The pattern has no pieces yet; create one with add_piece first.");
        }
        else
        {
            window->showPieceMode(true);
        }
    }
    else if (window != nullptr)
    {
        error = QStringLiteral("Unknown mode \"%1\". Use \"draft\" or \"piece\".").arg(mode);
    }

    result = error.isEmpty() ? McpToolResult::ok(QStringLiteral("The window now shows the %1 view.").arg(mode))
                             : McpToolResult::error(error);
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::screenshot(const QJsonObject &arguments)
{
    McpToolResult result;
    QGraphicsScene *scene = qApp->getCurrentScene();
    QGraphicsView *view = qApp->getSceneView();
    const QString area = stringArg(arguments, "area").isEmpty() ? QStringLiteral("drawing")
                                                                : stringArg(arguments, "area");
    const int max_size = qBound(min_image_size, arguments.value(QStringLiteral("max_size")).toInt(default_image_size),
                                max_image_size);
    QImage image;
    QString error;
    if (scene == nullptr || view == nullptr)
    {
        error = QStringLiteral("No pattern is open in Seamly2D.");
    }
    else if (area != QLatin1String("drawing") && area != QLatin1String("window"))
    {
        error = QStringLiteral("'area' must be \"drawing\" (everything, independent of the zoom) or \"window\" "
                               "(what the user currently sees).");
    }
    else
    {
        image = area == QLatin1String("window") ? windowImage(view, max_size) : sceneImage(scene, max_size);
        if (image.isNull())
        {
            error = QStringLiteral("There is nothing to show yet.");
        }
    }

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (error.isEmpty() && !image.save(&buffer, "PNG"))
    {
        error = QStringLiteral("The image could not be created.");
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = McpToolResult::ok(QStringLiteral("Screenshot (%1, %2 x %3 px). The y axis points down; x grows to "
                                                  "the right.").arg(area).arg(image.width()).arg(image.height()));
        result.image_png = png;
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::addDraftBlock(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    QStringList blocks;
    QString block_name;
    const QString unit = stringArg(arguments, "unit");
    if (window != nullptr)
    {
        for (int i = 0; i < window->draft_block_combobox->count(); ++i)
        {
            blocks << window->draft_block_combobox->itemText(i);
        }
        block_name = checkNewDraftBlock(blocks, stringArg(arguments, "name"), unit, error);
    }

    if (error.isEmpty())
    {
        const bool first = blocks.isEmpty();
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: add draft block %1").arg(block_name));
        if (first)
        {
            // Same setup as New(): the unit decides how the view and the mouse coordinates are shown.
            qApp->setPatternUnit(StrToUnits(unit.isEmpty() ? QStringLiteral("mm") : unit));
            VMainGraphicsView::NewSceneRect(window->draftScene, window->ui->view);
            VMainGraphicsView::NewSceneRect(window->pieceScene, window->ui->view);
        }
        window->addDraftBlock(block_name);
        if (first && window->mouseCoordinates == nullptr && window->draft_block_combobox->count() > 0)
        {
            window->mouseCoordinates = new MouseCoordinates(qApp->patternUnit());
            window->ui->statusBar->addPermanentWidget(window->mouseCoordinates);
            window->m_curFileFormatVersion = VPatternConverter::PatternMaxVer;
            window->m_curFileFormatVersionStr = VPatternConverter::PatternMaxVerStr;
        }
        stack->endMacro();
        if (window->draft_block_combobox->findText(block_name) == -1)
        {
            error = QStringLiteral("The draft block \"%1\" could not be created.").arg(block_name);
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        // The new block's data holds exactly its base point.
        const QJsonObject base_point = basePointJson(qApp->getCurrentData());
        result = McpToolResult::ok(
            QStringLiteral("Created draft block \"%1\" (unit %2) with base point %3 (id %4). It is now the active "
                           "draft block. Undo removes it.")
                .arg(block_name, UnitsToStr(qApp->patternUnit()), base_point.value(QStringLiteral("name")).toString())
                .arg(base_point.value(QStringLiteral("id")).toInt()),
            QJsonObject{{QStringLiteral("draftBlock"), block_name},
                        {QStringLiteral("unit"), UnitsToStr(qApp->patternUnit())},
                        {QStringLiteral("basePoint"), base_point}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::renameDraftBlock(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QString name = stringArg(arguments, "name");
    const QString new_name = stringArg(arguments, "new_name");
    QStringList blocks;
    int index = -1;
    if (window != nullptr)
    {
        for (int i = 0; i < window->draft_block_combobox->count(); ++i)
        {
            blocks << window->draft_block_combobox->itemText(i);
        }
        index = blocks.indexOf(name);
        if (new_name.isEmpty())
        {
            error = QStringLiteral("'new_name' is required.");
        }
        else if (index == -1)
        {
            error = QStringLiteral("There is no draft block named \"%1\". Existing blocks: %2.")
                        .arg(name, blockList(blocks));
        }
        else if (new_name == name)
        {
            error = QStringLiteral("The draft block is already named \"%1\".").arg(name);
        }
        else if (blocks.contains(new_name))
        {
            error = QStringLiteral("A draft block named \"%1\" already exists.").arg(new_name);
        }
    }

    if (error.isEmpty())
    {
        // RenameDraftBlock renames the active block, so make the wanted one active for the moment.
        VAbstractPattern *doc = qApp->getCurrentDocument();
        const QString previous = doc->getActiveDraftBlockName();
        if (previous != name)
        {
            window->draft_block_combobox->setCurrentIndex(index);
        }
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: rename draft block %1").arg(name));
        stack->push(new RenameDraftBlock(doc, new_name, window->draft_block_combobox));
        window->fullParseFile();
        stack->endMacro();
        if (previous != name && window->draft_block_combobox->findText(previous) != -1)
        {
            window->draft_block_combobox->setCurrentIndex(window->draft_block_combobox->findText(previous));
        }
        if (window->draft_block_combobox->findText(new_name) == -1)
        {
            error = QStringLiteral("The draft block \"%1\" could not be renamed.").arg(name);
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = McpToolResult::ok(
            QStringLiteral("Renamed draft block \"%1\" to \"%2\". Undo restores the old name.").arg(name, new_name),
            QJsonObject{{QStringLiteral("draftBlock"), new_name},
                        {QStringLiteral("oldName"), name},
                        {QStringLiteral("activeDraftBlock"), qApp->getCurrentDocument()->getActiveDraftBlockName()}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::deleteDraftBlock(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QString name = stringArg(arguments, "name");
    int index = -1;
    if (window != nullptr)
    {
        QStringList blocks;
        for (int i = 0; i < window->draft_block_combobox->count(); ++i)
        {
            blocks << window->draft_block_combobox->itemText(i);
        }
        index = blocks.indexOf(name);
        if (index == -1)
        {
            error = QStringLiteral("There is no draft block named \"%1\". Existing blocks: %2.")
                        .arg(name, blockList(blocks));
        }
        else
        {
            checkDraftBlockDeletable(name, blocks.size(), error);
        }
    }

    if (error.isEmpty())
    {
        // DeleteDraftBlock removes the active block, like Draft > Delete: make the wanted one active, then delete it
        // without the confirmation dialog.
        VAbstractPattern *doc = qApp->getCurrentDocument();
        if (doc->getActiveDraftBlockName() != name)
        {
            window->draft_block_combobox->setCurrentIndex(index);
        }
        qApp->getSceneView()->itemClicked(nullptr);
        QUndoStack *stack = qApp->getUndoStack();
        stack->beginMacro(QObject::tr("MCP: delete draft block %1").arg(name));
        DeleteDraftBlock *command = new DeleteDraftBlock(doc, name);
        QObject::connect(command, &DeleteDraftBlock::NeedFullParsing, doc, &VAbstractPattern::NeedFullParsing);
        QObject::connect(command, &DeleteDraftBlock::NeedFullParsing, window,
                         [window]() { window->setWidgetsEnabled(true); });
        stack->push(command);
        stack->endMacro();
        window->setWidgetsEnabled(true);
        if (window->draft_block_combobox->findText(name) != -1)
        {
            error = QStringLiteral("The draft block \"%1\" could not be deleted.").arg(name);
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        const QString active = qApp->getCurrentDocument()->getActiveDraftBlockName();
        result = McpToolResult::ok(
            QStringLiteral("Deleted draft block \"%1\" with all its objects. The active draft block is now \"%2\". "
                           "Undo restores it.").arg(name, active),
            QJsonObject{{QStringLiteral("deleted"), name}, {QStringLiteral("activeDraftBlock"), active}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::savePattern(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QString current = window != nullptr ? qApp->getFilePath() : QString();
    QString target;
    if (window != nullptr && window->draft_block_combobox->count() == 0)
    {
        error = QStringLiteral("There is nothing to save yet: the pattern has no draft block.");
    }
    else if (window != nullptr && window->patternReadOnly)
    {
        error = QStringLiteral("The pattern is read only and cannot be saved.");
    }
    else if (window != nullptr)
    {
        target = saveTarget(stringArg(arguments, "path"), current, error);
    }

    const bool overwrites = error.isEmpty() && QFileInfo::exists(target);
    if (error.isEmpty()
        && !confirmFileAccess(window, QObject::tr("An MCP client wants to save the pattern"),
                              overwrites ? QObject::tr("An MCP client wants to save the pattern to this file and "
                                                       "replace its content:\n\n%1").arg(target)
                                         : QObject::tr("An MCP client wants to save the pattern to a new "
                                                       "file:\n\n%1").arg(target),
                              target))
    {
        error = QStringLiteral("The user did not allow saving to \"%1\".").arg(target);
    }
    // Like Save As: another window may have this file open.
    VLockGuard<char> lock(target);
    if (error.isEmpty() && target != current && overwrites && !lock.IsLocked())
    {
        error = QStringLiteral("\"%1\" is open in another window.").arg(target);
    }

    if (error.isEmpty())
    {
        const bool was_modified = qApp->getCurrentDocument()->IsModified();
        QString save_error;
        if (!window->SavePattern(target, save_error))
        {
            qApp->getCurrentDocument()->SetModified(was_modified);
            error = QStringLiteral("Could not save the file: %1").arg(save_error);
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        if (!current.isEmpty())
        {
            QFile::remove(current + autosave_postfix);
        }
        window->m_curFileFormatVersion = VPatternConverter::PatternMaxVer;
        window->m_curFileFormatVersionStr = VPatternConverter::PatternMaxVerStr;
        if (target != current)
        {
            VlpCreateLock(window->m_lock, target);
        }
        result = McpToolResult::ok(QStringLiteral("Saved the pattern to %1.").arg(target),
                                   QJsonObject{{QStringLiteral("path"), target},
                                               {QStringLiteral("bytes"), static_cast<qint64>(QFileInfo(target).size())},
                                               {QStringLiteral("replacedExistingFile"), overwrites}});
    }
    return result;
}
