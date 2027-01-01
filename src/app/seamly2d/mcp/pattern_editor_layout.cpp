/***************************************************************************
 **  @file   pattern_editor_layout.cpp
 **
 **  @brief  MCP tools that read and edit the layout, as the layout editor does.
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
#include "pattern_editor_files.h"
#include "pattern_editor_layout.h"

#include <cmath>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QListWidget>
#include <QUndoStack>

#include "../mainwindow.h"
#include "../xml/vpattern.h"
#include "ui_mainwindow.h"
#include "../../../libs/vlayout/layout_check.h"
#include "../../../libs/vlayout/layout_file.h"
#include "../../../libs/vmisc/def.h"
#include "../../../libs/vpatterndb/vpiece.h"
#include "../../../libs/vwidgets/layout_editor.h"

namespace
{
//---------------------------------------------------------------------------------------------------------------------
double rounded(double value)
{
    return std::round(value * 1000.0) / 1000.0;
}

//---------------------------------------------------------------------------------------------------------------------
double inUnit(double pixels)
{
    return rounded(qApp->fromPixel(pixels));
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject pieceJson(const LayoutModel &model, quint32 id)
{
    return QJsonObject{{QStringLiteral("id"), static_cast<int>(id)},
                       {QStringLiteral("name"), model.piece(id).GetName()}};
}

//---------------------------------------------------------------------------------------------------------------------
QString names(const LayoutModel &model, const QVector<quint32> &ids)
{
    QStringList list;
    for (const quint32 id : ids)
    {
        list << QStringLiteral("%1 (id %2)").arg(model.piece(id).GetName()).arg(id);
    }
    return list.join(QStringLiteral(", "));
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads 'piece_ids'; sets `error` for an empty list or a piece the layout does not have.
QVector<quint32> readIds(const QJsonObject &arguments, const LayoutModel &model, QString &error)
{
    QVector<quint32> ids;
    const QVector<quint32> known = model.pieceIds();
    const QJsonArray list = arguments.value(QStringLiteral("piece_ids")).toArray();
    for (const QJsonValue &value : list)
    {
        const quint32 id = static_cast<quint32>(qMax(0, value.toInt()));
        if (!known.contains(id))
        {
            error = QStringLiteral("The layout has no piece with id %1 (see get_layout).").arg(value.toInt());
            return {};
        }
        if (!ids.contains(id))
        {
            ids.append(id);
        }
    }
    if (ids.isEmpty())
    {
        error = QStringLiteral("'piece_ids' is required (see get_layout).");
    }
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
/// The sheet all pieces lie on; sets `error` when one is in the tray or they are on different sheets.
int commonSheet(const LayoutModel &model, const QVector<quint32> &ids, QString &error)
{
    int sheet = -1;
    for (const quint32 id : ids)
    {
        const int own = model.sheetOf(id);
        if (own < 0)
        {
            error = QStringLiteral("%1 is in the tray. Place it on a sheet first.").arg(names(model, {id}));
            break;
        }
        if (sheet >= 0 && own != sheet)
        {
            error = QStringLiteral("All pieces of one call must be on the same sheet.");
            break;
        }
        sheet = own;
    }
    return sheet;
}

//---------------------------------------------------------------------------------------------------------------------
void checkNotLocked(const LayoutModel &model, const QVector<quint32> &ids, QString &error)
{
    QVector<quint32> locked;
    for (const quint32 id : ids)
    {
        if (model.sheetOf(id) >= 0 && model.placement(id).locked)
        {
            locked.append(id);
        }
    }
    if (!locked.isEmpty())
    {
        error = QStringLiteral("Locked: %1. Unlock first.").arg(names(model, locked));
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Selects the pieces on their sheet, runs `action`, and gives the user their selection back.
template <typename Action>
void onSelection(LayoutEditor *editor, int sheet, const QVector<quint32> &ids, Action action)
{
    LayoutEditorScene *scene = editor->scene(sheet);
    const QList<QGraphicsItem *> before = scene->selectedItems();
    scene->clearSelection();
    for (const quint32 id : ids)
    {
        scene->pieceItem(id)->setSelected(true);
    }
    action(scene);
    scene->clearSelection();
    for (QGraphicsItem *item : before)
    {
        item->setSelected(true);
    }
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
/// Shows Layout mode without the dialogs that wait for the user. Loads the layout saved with the pattern; if there
/// is none, the layout stays empty. Sets `error` when the mode cannot be shown.
MainWindow *PatternEditor::enterLayoutMode(QString &error)
{
    MainWindow *window = qobject_cast<MainWindow *>(qApp->getMainWindow());
    if (window == nullptr || qApp->getCurrentDocument() == nullptr)
    {
        error = QStringLiteral("The Seamly2D main window is not available.");
        return nullptr;
    }
    if (qobject_cast<VPattern *>(qApp->getCurrentDocument())->getDraftStage() == Draw::Layout)
    {
        return window;
    }

    QHash<quint32, VPiece> pieces;
    const QHash<quint32, VPiece> *all = qApp->getCurrentData()->DataPieces();
    for (auto it = all->constBegin(); it != all->constEnd(); ++it)
    {
        if (it.value().isInLayout())
        {
            pieces.insert(it.key(), it.value());
        }
    }
    if (pieces.isEmpty())
    {
        error = QStringLiteral("There are no pieces for a layout: create one with add_piece, or set in_layout with "
                               "update_piece.");
        return nullptr;
    }
    try
    {
        MainWindow::preparePiecesForLayout(pieces);
    }
    catch (const VException &exception)
    {
        error = QStringLiteral("The pieces cannot be laid out: %1").arg(exception.ErrorMessage());
        return nullptr;
    }

    window->m_quietLayout = true;
    window->showLayoutMode(true);
    window->m_quietLayout = false;
    if (qobject_cast<VPattern *>(qApp->getCurrentDocument())->getDraftStage() != Draw::Layout)
    {
        error = QStringLiteral("Seamly2D could not switch to Layout mode.");
        return nullptr;
    }
    return window;
}

//---------------------------------------------------------------------------------------------------------------------
/// Like enterLayoutMode(), but a layout must exist.
MainWindow *PatternEditor::openLayout(QString &error)
{
    MainWindow *window = enterLayoutMode(error);
    if (window != nullptr && (window->layoutEditor == nullptr || window->layoutModel.sheets().isEmpty()))
    {
        error = QStringLiteral("There is no layout yet. Make one with create_layout.");
    }
    return window;
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject PatternEditor::layoutJson(MainWindow *window)
{
    const LayoutModel &model = window->layoutModel;
    const QVector<LayoutSheet> sheets = model.sheets();
    const QVector<QVector<VLayoutPiece>> placed = model.pieces();
    QJsonArray sheet_list;
    int problem_count = 0;

    for (int i = 0; i < sheets.size(); ++i)
    {
        const LayoutSheet &sheet = sheets.at(i);
        const layout_check::Problems problems = layout_check::check(placed.at(i), sheet.size);
        const layout_check::Usage usage = layout_check::usage(placed.at(i));
        problem_count += problems.pieces().size();

        QJsonArray pieces;
        for (const LayoutPlacement &placement : sheet.placements)
        {
            const QRectF box = layout_check::outline(model.placedPiece(placement.pieceId)).boundingRect();
            QJsonObject piece = pieceJson(model, placement.pieceId);
            piece.insert(QStringLiteral("x"), inUnit(placement.center.x()));
            piece.insert(QStringLiteral("y"), inUnit(placement.center.y()));
            piece.insert(QStringLiteral("width"), inUnit(box.width()));
            piece.insert(QStringLiteral("height"), inUnit(box.height()));
            piece.insert(QStringLiteral("angle"), rounded(std::fmod(std::fmod(placement.angle, 360.0) + 360.0, 360.0)));
            piece.insert(QStringLiteral("mirrored"), placement.mirrored);
            piece.insert(QStringLiteral("locked"), placement.locked);
            piece.insert(QStringLiteral("over_edge"), problems.offSheet.contains(placement.pieceId));
            piece.insert(QStringLiteral("overlapping"), problems.overlapping.contains(placement.pieceId));
            pieces.append(piece);
        }

        const double covered = usage.length > 0 ? usage.area / (usage.length * sheet.size.width()) * 100.0 : 0;
        sheet_list.append(QJsonObject{{QStringLiteral("sheet"), i + 1},
                                      {QStringLiteral("width"), inUnit(sheet.size.width())},
                                      {QStringLiteral("height"), inUnit(sheet.size.height())},
                                      {QStringLiteral("used_length"), inUnit(usage.length)},
                                      {QStringLiteral("covered_percent"), rounded(covered)},
                                      {QStringLiteral("pieces"), pieces}});
    }

    QJsonArray tray;
    const QVector<quint32> unplaced = model.unplacedPieces();
    for (const quint32 id : unplaced)
    {
        tray.append(pieceJson(model, id));
    }

    return QJsonObject{{QStringLiteral("unit"), UnitsToStr(qApp->patternUnit())},
                       {QStringLiteral("sheets"), sheet_list},
                       {QStringLiteral("tray"), tray},
                       {QStringLiteral("problem_pieces"), problem_count},
                       {QStringLiteral("keep_grain"), model.keepsGrain()},
                       {QStringLiteral("unsaved_changes"), window->hasUnsavedLayout()}};
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::getLayout(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    QString error;
    MainWindow *window = openLayout(error);
    return error.isEmpty() ? McpToolResult::ok(QStringLiteral("The layout:"), layoutJson(window))
                           : McpToolResult::error(error);
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::editLayout(const QJsonObject &arguments)
{
    QString error;
    MainWindow *window = openLayout(error);
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    LayoutEditor *editor = window->layoutEditor;
    const LayoutModel &model = window->layoutModel;
    const QString action = arguments.value(QStringLiteral("action")).toString();
    const QVector<quint32> ids = readIds(arguments, model, error);
    const int count = model.sheets().size();

    const bool has_x = arguments.value(QStringLiteral("x")).isDouble();
    const bool has_y = arguments.value(QStringLiteral("y")).isDouble();
    const bool has_dx = arguments.value(QStringLiteral("dx")).isDouble();
    const bool has_dy = arguments.value(QStringLiteral("dy")).isDouble();
    const bool has_sheet = arguments.value(QStringLiteral("sheet")).isDouble();
    const int sheet_argument = arguments.value(QStringLiteral("sheet")).toInt() - 1;
    const double angle = arguments.value(QStringLiteral("angle")).toDouble();

    if (error.isEmpty() && action != QLatin1String("lock") && action != QLatin1String("unlock"))
    {
        checkNotLocked(model, ids, error);
    }

    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    if (action == QLatin1String("move") && (has_x || has_y))
    {
        // To a position, also from the tray or another sheet.
        const int sheet = has_sheet ? sheet_argument : model.sheetOf(ids.first());
        if (ids.size() != 1 || !has_x || !has_y)
        {
            error = QStringLiteral("Moving to a position needs exactly one piece and both x and y.");
        }
        else if (sheet < 0 || sheet >= count)
        {
            error = QStringLiteral("Give 'sheet' (1 to %1).").arg(count);
        }
        else
        {
            editor->placeAt(ids.first(), sheet,
                            QPointF(qApp->toPixel(arguments.value(QStringLiteral("x")).toDouble()),
                                    qApp->toPixel(arguments.value(QStringLiteral("y")).toDouble())));
        }
    }
    else if (action == QLatin1String("move") && has_sheet)
    {
        // To free room on another sheet; one past the last makes a new sheet.
        if (sheet_argument < 0 || sheet_argument > count)
        {
            error = QStringLiteral("'sheet' must be 1 to %1 (%1 makes a new sheet).").arg(count + 1);
        }
        else
        {
            editor->moveToSheet(ids, sheet_argument);
        }
    }
    else if (action == QLatin1String("move"))
    {
        const int sheet = commonSheet(model, ids, error);
        if (error.isEmpty() && !has_dx && !has_dy)
        {
            error = QStringLiteral("'move' needs dx/dy, x/y or sheet.");
        }
        if (error.isEmpty())
        {
            const QPointF offset(qApp->toPixel(arguments.value(QStringLiteral("dx")).toDouble()),
                                 qApp->toPixel(arguments.value(QStringLiteral("dy")).toDouble()));
            onSelection(editor, sheet, ids, [&offset](LayoutEditorScene *scene) { scene->moveSelected(offset); });
        }
    }
    else if (action == QLatin1String("rotate"))
    {
        const int sheet = commonSheet(model, ids, error);
        if (error.isEmpty() && !arguments.value(QStringLiteral("angle")).isDouble())
        {
            error = QStringLiteral("'rotate' needs 'angle' (degrees, clockwise).");
        }
        else if (error.isEmpty() && model.keepsGrain() && !qFuzzyIsNull(std::remainder(angle, 180.0)))
        {
            error = QStringLiteral("The layout keeps the grain direction: only 180 degrees are allowed "
                                   "(see arrange_layout keep_grain).");
        }
        if (error.isEmpty())
        {
            onSelection(editor, sheet, ids, [angle](LayoutEditorScene *scene) { scene->rotateSelected(angle); });
        }
    }
    else if (action == QLatin1String("mirror"))
    {
        const int sheet = commonSheet(model, ids, error);
        if (error.isEmpty())
        {
            onSelection(editor, sheet, ids, [&error](LayoutEditorScene *scene)
            {
                if (scene->canFlipSelected())
                {
                    scene->flipSelected();
                }
                else
                {
                    error = QStringLiteral("One of the pieces must not be mirrored.");
                }
            });
        }
    }
    else if (action == QLatin1String("lock") || action == QLatin1String("unlock"))
    {
        commonSheet(model, ids, error);
        // Pieces of several sheets can be locked together.
        if (error.isEmpty() || !error.contains(QLatin1String("tray")))
        {
            error.clear();
            editor->setLocked(ids, action == QLatin1String("lock"));
        }
    }
    else if (action == QLatin1String("to_tray"))
    {
        editor->moveToTray(ids);
    }
    else
    {
        error = QStringLiteral("'action' must be move, rotate, mirror, lock, unlock or to_tray.");
    }

    return error.isEmpty() ? McpToolResult::ok(QStringLiteral("Done. The layout:"), layoutJson(window))
                           : McpToolResult::error(error);
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::arrangeLayout(const QJsonObject &arguments)
{
    QString error;
    MainWindow *window = openLayout(error);
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    LayoutEditor *editor = window->layoutEditor;
    const LayoutModel &model = window->layoutModel;
    const QString action = arguments.value(QStringLiteral("action")).toString();
    const int count = model.sheets().size();
    const bool has_sheet = arguments.value(QStringLiteral("sheet")).isDouble();
    const int sheet = has_sheet ? arguments.value(QStringLiteral("sheet")).toInt() - 1
                                : qBound(0, window->ui->listWidget->currentRow(), count - 1);
    static const QHash<QString, Qt::Alignment> alignments{
        {QStringLiteral("left"), Qt::AlignLeft},       {QStringLiteral("right"), Qt::AlignRight},
        {QStringLiteral("top"), Qt::AlignTop},         {QStringLiteral("bottom"), Qt::AlignBottom},
        {QStringLiteral("center_x"), Qt::AlignHCenter}, {QStringLiteral("center_y"), Qt::AlignVCenter}};

    if (sheet < 0 || sheet >= count)
    {
        error = QStringLiteral("'sheet' must be 1 to %1.").arg(count);
    }
    else if (action == QLatin1String("all"))
    {
        // A piece that does not fit makes the autoplacer stop with a message box.
        const QSize size = model.sheets().at(sheet).size;
        const QVector<quint32> ids = model.pieceIds();
        for (const quint32 id : ids)
        {
            const QRectF box = model.piece(id).pieceBoundingRect();
            if ((box.width() > size.width() || box.height() > size.height())
                && (box.width() > size.height() || box.height() > size.width()))
            {
                error = QStringLiteral("%1 does not fit on the sheet.").arg(names(model, {id}));
                break;
            }
        }
        if (error.isEmpty())
        {
            window->arrangeAllPieces(size);
        }
    }
    else if (action == QLatin1String("unlocked"))
    {
        editor->arrangeUnlocked();
    }
    else if (action == QLatin1String("align") || action == QLatin1String("distribute"))
    {
        const QVector<quint32> ids = readIds(arguments, model, error);
        const int own = error.isEmpty() ? commonSheet(model, ids, error) : -1;
        const QString edge = arguments.value(QStringLiteral("edge")).toString();
        const QString direction = arguments.value(QStringLiteral("direction")).toString();
        if (error.isEmpty() && action == QLatin1String("align") && (ids.size() < 2 || !alignments.contains(edge)))
        {
            error = QStringLiteral("'align' needs at least two pieces and 'edge' (%1).")
                        .arg(QStringList(alignments.keys()).join(QStringLiteral(", ")));
        }
        else if (error.isEmpty() && action == QLatin1String("distribute")
                 && (ids.size() < 3
                     || (direction != QLatin1String("horizontal") && direction != QLatin1String("vertical"))))
        {
            error = QStringLiteral("'distribute' needs at least three pieces and 'direction' (horizontal or "
                                   "vertical).");
        }
        if (error.isEmpty())
        {
            onSelection(editor, own, ids, [&](LayoutEditorScene *scene)
            {
                if (action == QLatin1String("align"))
                {
                    scene->alignSelected(alignments.value(edge));
                }
                else
                {
                    scene->distributeSelected(direction == QLatin1String("horizontal") ? Qt::Horizontal
                                                                                       : Qt::Vertical);
                }
            });
        }
    }
    else if (action == QLatin1String("add_sheet"))
    {
        editor->addSheet(sheet);
    }
    else if (action == QLatin1String("remove_sheet"))
    {
        if (!has_sheet)
        {
            error = QStringLiteral("'remove_sheet' needs 'sheet'.");
        }
        else if (!editor->canRemoveSheet(sheet))
        {
            error = QStringLiteral("The only sheet and sheets with locked pieces cannot be removed.");
        }
        else
        {
            editor->removeSheet(sheet);
        }
    }
    else if (action == QLatin1String("keep_grain"))
    {
        editor->setKeepGrain(arguments.value(QStringLiteral("keep")).toBool(true));
    }
    else if (action == QLatin1String("undo") || action == QLatin1String("redo"))
    {
        QUndoStack *stack = editor->undoStack();
        if (action == QLatin1String("undo") ? !stack->canUndo() : !stack->canRedo())
        {
            error = QStringLiteral("There is nothing to %1 in the layout.").arg(action);
        }
        else if (action == QLatin1String("undo"))
        {
            stack->undo();
        }
        else
        {
            stack->redo();
        }
    }
    else
    {
        error = QStringLiteral("'action' must be all, unlocked, align, distribute, add_sheet, remove_sheet, "
                               "keep_grain, undo or redo.");
    }

    return error.isEmpty() ? McpToolResult::ok(QStringLiteral("Done. The layout:"), layoutJson(window))
                           : McpToolResult::error(error);
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::saveLayout(const QJsonObject &arguments)
{
    Q_UNUSED(arguments)
    QString error;
    MainWindow *window = openLayout(error);
    const QString pattern = qApp->getFilePath();

    if (error.isEmpty() && pattern.isEmpty())
    {
        error = QStringLiteral("The layout is saved next to the pattern file: save the pattern first "
                               "(save_pattern).");
    }
    else if (error.isEmpty() && window->m_layoutProtected)
    {
        error = QStringLiteral("The existing layout file could not be read. Only the user can replace it, by saving "
                               "in Seamly2D.");
    }

    const QString path = layout_file::pathFor(pattern);
    if (error.isEmpty()
        && !mcp_files::confirmFileAccess(window, QObject::tr("An MCP client wants to save the layout"),
                                         QObject::tr("An MCP client wants to save the layout to this "
                                                     "file:\n\n%1").arg(path), path))
    {
        error = QStringLiteral("The user did not allow saving to \"%1\".").arg(path);
    }
    if (error.isEmpty())
    {
        QString save_error;
        if (!window->saveLayout(pattern, pattern, save_error))
        {
            error = QStringLiteral("Could not save the layout: %1").arg(save_error);
        }
        window->layoutModifiedChanged();
    }

    return error.isEmpty() ? McpToolResult::ok(QStringLiteral("Saved the layout to %1.").arg(path),
                                               QJsonObject{{QStringLiteral("path"), path}})
                           : McpToolResult::error(error);
}

//---------------------------------------------------------------------------------------------------------------------
void mcp_layout::registerTools(McpToolRegistry &registry)
{
    const auto property = [](const char *type, const QString &description)
    {
        return QJsonObject{{QStringLiteral("type"), QLatin1String(type)},
                           {QStringLiteral("description"), description}};
    };
    const auto choice = [](const QStringList &values)
    {
        return QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                           {QStringLiteral("enum"), QJsonArray::fromStringList(values)}};
    };
    const auto schema = [](const QJsonObject &properties, const QStringList &required)
    {
        return QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                           {QStringLiteral("properties"), properties},
                           {QStringLiteral("required"), QJsonArray::fromStringList(required)}};
    };
    const auto add = [&registry](const QString &name, const QString &description, const QJsonObject &input,
                                 bool read_only, McpToolResult (*handler)(const QJsonObject &))
    {
        McpTool tool;
        tool.name = name;
        tool.description = description;
        tool.input_schema = input;
        tool.read_only = read_only;
        tool.handler = handler;
        registry.registerTool(tool);
    };
    const QJsonObject ids{{QStringLiteral("type"), QStringLiteral("array")},
                          {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}},
                          {QStringLiteral("description"), QStringLiteral("Piece ids from get_layout.")}};

    add(QStringLiteral("get_layout"),
        QStringLiteral("The layout of the pattern pieces: sheets with the position of every piece (x/y = center of "
                       "its bounding box from the sheet's top left, y down, pattern unit; angle in degrees "
                       "clockwise), locks, overlaps, pieces over the edge, used length, and the tray with pieces on "
                       "no sheet. Switches the window to Layout mode and loads the saved layout."),
        schema(QJsonObject(), {}), true, &PatternEditor::getLayout);

    add(QStringLiteral("edit_layout"),
        QStringLiteral("Changes pieces in the layout, as one step of the layout's own undo stack. action: move (by "
                       "dx/dy; or one piece to x/y, optionally on 'sheet', also from the tray; or with only 'sheet' "
                       "to free room there, last+1 = new sheet), rotate (angle, clockwise; several pieces turn around "
                       "their common center), mirror, lock, unlock, to_tray. Locked pieces cannot be changed."),
        schema(QJsonObject{
                   {QStringLiteral("action"),
                    choice({QStringLiteral("move"), QStringLiteral("rotate"), QStringLiteral("mirror"),
                            QStringLiteral("lock"), QStringLiteral("unlock"), QStringLiteral("to_tray")})},
                   {QStringLiteral("piece_ids"), ids},
                   {QStringLiteral("dx"), property("number", QStringLiteral("Move to the right, pattern unit."))},
                   {QStringLiteral("dy"), property("number", QStringLiteral("Move down, pattern unit."))},
                   {QStringLiteral("x"), property("number", QStringLiteral("New center from the left edge."))},
                   {QStringLiteral("y"), property("number", QStringLiteral("New center from the top edge."))},
                   {QStringLiteral("sheet"), property("integer", QStringLiteral("Sheet number, from 1."))},
                   {QStringLiteral("angle"), property("number", QStringLiteral("Degrees, clockwise."))}},
               {QStringLiteral("action"), QStringLiteral("piece_ids")}),
        false, &PatternEditor::editLayout);

    add(QStringLiteral("arrange_layout"),
        QStringLiteral("Arranges pieces and manages sheets. action: all (the autoplacer arranges every piece anew, "
                       "also locked ones), unlocked (fills the room around the locked pieces, takes the tray along), "
                       "align (piece_ids, edge), distribute (piece_ids, direction), add_sheet, remove_sheet (sheet; "
                       "its pieces go to the tray), keep_grain (keep: only 180 degree turns), undo, redo (the "
                       "layout's own steps; the tools undo/redo are for the pattern)."),
        schema(QJsonObject{
                   {QStringLiteral("action"),
                    choice({QStringLiteral("all"), QStringLiteral("unlocked"), QStringLiteral("align"),
                            QStringLiteral("distribute"), QStringLiteral("add_sheet"),
                            QStringLiteral("remove_sheet"), QStringLiteral("keep_grain"), QStringLiteral("undo"),
                            QStringLiteral("redo")})},
                   {QStringLiteral("piece_ids"), ids},
                   {QStringLiteral("edge"),
                    choice({QStringLiteral("left"), QStringLiteral("right"), QStringLiteral("top"),
                            QStringLiteral("bottom"), QStringLiteral("center_x"), QStringLiteral("center_y")})},
                   {QStringLiteral("direction"), choice({QStringLiteral("horizontal"), QStringLiteral("vertical")})},
                   {QStringLiteral("sheet"), property("integer", QStringLiteral("Sheet number, from 1."))},
                   {QStringLiteral("keep"), property("boolean", QStringLiteral("For keep_grain."))}},
               {QStringLiteral("action")}),
        false, &PatternEditor::arrangeLayout);

    add(QStringLiteral("save_layout"),
        QStringLiteral("Saves the layout next to the pattern file (.sm2dlayout), without saving the pattern. "
                       "Seamly2D asks the user to confirm. (save_pattern saves both.)"),
        schema(QJsonObject(), {}), false, &PatternEditor::saveLayout);
}
