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
#include "pattern_editor_files.h"

#include <functional>

#include <QBuffer>
#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QDomElement>
#include <QDomNamedNodeMap>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QListWidget>
#include <QImage>
#include <QMessageBox>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QUndoStack>

#include "../core/application_2d.h"
#include "../dialogs/export_layout_dialog.h"
#include "../dialogs/layoutsettings_dialog.h"
#include "../mainwindow.h"
#include "../xml/vpattern.h"
#include "ui_mainwindow.h"
#include "../../../libs/ifc/xml/vpatternconverter.h"
#include "../../../libs/vgeometry/vpointf.h"
#include "../../../libs/vlayout/vlayoutgenerator.h"
#include "../../../libs/vlayout/vlayoutpiece.h"
#include "../../../libs/vmisc/def.h"
#include "../../../libs/vmisc/vlockguard.h"
#include "../../../libs/vpatterndb/vcontainer.h"
#include "../../../libs/vpatterndb/vpiece.h"
#include "../../../libs/vpatterndb/vpiecenode.h"
#include "../../../libs/vpatterndb/vpiecepath.h"
#include "../../../libs/vtools/tools/pattern_piece_tool.h"
#include "../../../libs/vtools/undocommands/delete_draftblock.h"
#include "../../../libs/vtools/undocommands/rename_draftblock.h"
#include "../../../libs/vwidgets/layout_editor.h"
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
/// Files the user already allowed the MCP tools to write to in this session.
QSet<QString> &allowedFiles()
{
    static QSet<QString> allowed;
    return allowed;
}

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
//---------------------------------------------------------------------------------------------------------------------
/// What to export and where to, as asked for by the arguments.
struct ExportRequest
{
    QString            format_name;
    LayoutExportFormat format = LayoutExportFormat::PDF;
    QString            mode;        ///< "layout" (pieces arranged on pages) or "pieces" (one file per piece)
    QString            directory;   ///< absolute, cleaned
    QString            name;        ///< base file name
};

//---------------------------------------------------------------------------------------------------------------------
QString textArg(const QJsonObject &arguments, const char *key)
{
    return arguments.value(QLatin1String(key)).toString().trimmed();
}

//---------------------------------------------------------------------------------------------------------------------
/// The number argument `key`; `given` tells whether there was one.
double numberArg(const QJsonObject &arguments, const char *key, bool &given)
{
    const QJsonValue value = arguments.value(QLatin1String(key));
    given = value.isDouble();
    return value.toDouble();
}

//---------------------------------------------------------------------------------------------------------------------
/// Checks the folder; sets `error` when files cannot be written there.
void checkExportDirectory(const QFileInfo &info, QString &error)
{
    if (info.exists() && (!info.isDir() || !info.isWritable()))
    {
        error = QStringLiteral("\"%1\" is not a writable folder.").arg(info.absoluteFilePath());
    }
    else if (!info.exists())
    {
        const QFileInfo parent(info.dir().absolutePath());
        if (!parent.exists() || !parent.isWritable())
        {
            error = QStringLiteral("The folder \"%1\" does not exist and cannot be created.")
                        .arg(info.absoluteFilePath());
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads format, mode, folder and file name; sets `error` when one of them is wrong.
ExportRequest readExportRequest(const QJsonObject &arguments, QString &error)
{
    static const QMap<QString, LayoutExportFormat> formats{
        {QStringLiteral("svg"), LayoutExportFormat::SVG},   {QStringLiteral("pdf"), LayoutExportFormat::PDF},
        {QStringLiteral("png"), LayoutExportFormat::PNG},   {QStringLiteral("jpg"), LayoutExportFormat::JPG},
        {QStringLiteral("tif"), LayoutExportFormat::TIF},   {QStringLiteral("eps"), LayoutExportFormat::EPS},
        {QStringLiteral("ps"), LayoutExportFormat::PS},
        {QStringLiteral("dxf"), LayoutExportFormat::DXF_AC1015_Flat},
        {QStringLiteral("dxf_aama"), LayoutExportFormat::DXF_AC1015_AAMA},
        {QStringLiteral("dxf_astm"), LayoutExportFormat::DXF_AC1015_ASTM}};
    static const QRegularExpression valid_name(QStringLiteral("^[\\p{L}\\p{N}_][\\p{L}\\p{N}_ .-]*$"));
    ExportRequest request;
    request.format_name = textArg(arguments, "format").isEmpty() ? QStringLiteral("pdf")
                                                                 : textArg(arguments, "format").toLower();
    request.mode = textArg(arguments, "mode").isEmpty() ? QStringLiteral("layout") : textArg(arguments, "mode");
    const QFileInfo directory(textArg(arguments, "directory"));
    request.directory = QDir::cleanPath(directory.absoluteFilePath());
    request.name = textArg(arguments, "name");
    if (request.name.isEmpty())
    {
        request.name = qApp->getFilePath().isEmpty() ? QStringLiteral("pattern")
                                                     : QFileInfo(qApp->getFilePath()).baseName();
    }

    if (!formats.contains(request.format_name))
    {
        error = QStringLiteral("Unknown format \"%1\". Use one of: %2.")
                    .arg(request.format_name, QStringList(formats.keys()).join(QStringLiteral(", ")));
    }
    else if (request.mode != QLatin1String("layout") && request.mode != QLatin1String("pieces")
             && request.mode != QLatin1String("edited"))
    {
        error = QStringLiteral("'mode' must be \"layout\" (pieces arranged on pages) or \"pieces\" (each piece on "
                               "its own) or \"edited\" (the layout as edited).");
    }
    else if (textArg(arguments, "directory").isEmpty() || !directory.isAbsolute())
    {
        error = QStringLiteral("'directory' is required and must be an absolute path.");
    }
    else if (!request.name.contains(valid_name) || request.name.contains(QLatin1String("..")))
    {
        error = QStringLiteral("'name' must be a plain file name without folders (letters, digits, _ - . and "
                               "spaces).");
    }
    else
    {
        checkExportDirectory(directory, error);
    }
    request.format = formats.value(request.format_name, LayoutExportFormat::PDF);
    return request;
}

//---------------------------------------------------------------------------------------------------------------------
/// Chooses the page: a standard paper or a custom size; sets `error` when the arguments do not fit together.
void selectPaper(const QJsonObject &arguments, LayoutSettingsDialog &settings, const QString &unit_name, QString &error)
{
    static const QMap<QString, PaperSizeFormat> papers{
        {QStringLiteral("A0"), PaperSizeFormat::A0},        {QStringLiteral("A1"), PaperSizeFormat::A1},
        {QStringLiteral("A2"), PaperSizeFormat::A2},        {QStringLiteral("A3"), PaperSizeFormat::A3},
        {QStringLiteral("A4"), PaperSizeFormat::A4},        {QStringLiteral("LETTER"), PaperSizeFormat::Letter},
        {QStringLiteral("LEGAL"), PaperSizeFormat::Legal},  {QStringLiteral("TABLOID"), PaperSizeFormat::Tabloid}};
    bool has_width = false;
    bool has_height = false;
    const double width = numberArg(arguments, "paper_width", has_width);
    const double height = numberArg(arguments, "paper_height", has_height);
    const Unit paper_unit = StrToUnits(unit_name);
    const QString paper = textArg(arguments, "paper").isEmpty() ? QStringLiteral("A4")
                                                                : textArg(arguments, "paper").toUpper();
    if (has_width || has_height)
    {
        if (!has_width || !has_height || width <= 0 || height <= 0)
        {
            error = QStringLiteral("A custom page needs both 'paper_width' and 'paper_height' (greater than 0).");
        }
        else
        {
            settings.SelectTemplate(PaperSizeFormat::Custom);
            settings.SelectPaperUnit(unit_name);
            settings.SetPaperWidth(UnitConvertor(width, paper_unit, Unit::Px));
            settings.SetPaperHeight(UnitConvertor(height, paper_unit, Unit::Px));
        }
    }
    else if (!papers.contains(paper))
    {
        error = QStringLiteral("Unknown paper \"%1\". Use one of: %2, or give paper_width, paper_height and "
                               "paper_unit.").arg(paper, QStringList(papers.keys()).join(QStringLiteral(", ")));
    }
    else
    {
        settings.SelectTemplate(papers.value(paper));
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// Margin, gap, rotation and cropping; sets `error` for negative values.
void selectSpacing(const QJsonObject &arguments, LayoutSettingsDialog &settings, const QString &unit_name,
                   QString &error)
{
    bool has_margin = false;
    bool has_gap = false;
    const double margin = numberArg(arguments, "margin", has_margin);
    const double gap = numberArg(arguments, "gap", has_gap);
    if (has_margin && margin < 0)
    {
        error = QStringLiteral("'margin' must not be negative.");
    }
    else if (has_gap && gap < 0)
    {
        error = QStringLiteral("'gap' must not be negative.");
    }
    else
    {
        if (has_margin)
        {
            const qreal px = UnitConvertor(margin, StrToUnits(unit_name), Unit::Px);
            settings.SetFields(QMarginsF(px, px, px, px));
        }
        if (has_gap)
        {
            settings.SelectLayoutUnit(QStringLiteral("mm"));
            settings.setLayoutGap(UnitConvertor(gap, Unit::Mm, Unit::Px));
        }
        if (arguments.contains(QStringLiteral("rotate")))
        {
            settings.SetRotate(arguments.value(QStringLiteral("rotate")).toBool(false));
        }
        settings.SetAutoCrop(arguments.value(QStringLiteral("crop")).toBool(false));
        settings.DialogAccepted();
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// A piece that does not fit makes the layout fail with a blocking message box; check before. Sets `error`.
void checkPiecesFit(const LayoutSettingsDialog &settings, const QVector<VLayoutPiece> &pieces, QString &error)
{
    const QMarginsF fields = settings.IsIgnoreAllFields() ? QMarginsF() : settings.GetFields();
    const double available_width = settings.GetPaperWidth() - fields.left() - fields.right();
    const double available_height = settings.GetPaperHeight() - fields.top() - fields.bottom();
    for (auto it = pieces.constBegin(); it != pieces.constEnd() && error.isEmpty(); ++it)
    {
        // pieceBoundingRect() includes the seam allowance; LayoutBoundingRect() would need the layout generator.
        const QRectF box = it->pieceBoundingRect();
        const bool fits = (box.width() <= available_width && box.height() <= available_height)
                          || (settings.GetRotate() && box.width() <= available_height
                              && box.height() <= available_width);
        if (!it->getContourPoints().isEmpty() && !fits)
        {
            error = QStringLiteral("The piece \"%1\" (%2 x %3 %4, including its seam allowance) does not fit on the "
                                   "page (%5 x %6 %4 printable). Choose a bigger paper, or allow rotating "
                                   "('rotate').")
                        .arg(it->GetName())
                        .arg(qApp->fromPixel(box.width()), 0, 'f', 1).arg(qApp->fromPixel(box.height()), 0, 'f', 1)
                        .arg(UnitsToStr(qApp->patternUnit()))
                        .arg(qApp->fromPixel(available_width), 0, 'f', 1)
                        .arg(qApp->fromPixel(available_height), 0, 'f', 1);
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
/// The files in the folder that were written since `started`.
QJsonArray writtenFiles(const ExportRequest &request, const QDateTime &started)
{
    QJsonArray files;
    const QFileInfoList written = QDir(request.directory).entryInfoList(QStringList{request.name + QLatin1String("*")},
                                                                       QDir::Files, QDir::Name);
    for (const QFileInfo &file : written)
    {
        if (file.lastModified() >= started)
        {
            files.append(QJsonObject{{QStringLiteral("path"), file.absoluteFilePath()},
                                     {QStringLiteral("bytes"), static_cast<qint64>(file.size())}});
        }
    }
    return files;
}

} // namespace

//---------------------------------------------------------------------------------------------------------------------
/// Asks the user whether the tool may access `key` (a file path). Remembered for the session when the box is ticked.
bool mcp_files::confirmFileAccess(QWidget *parent, const QString &title, const QString &text, const QString &key)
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
McpToolResult PatternEditor::exportLayout(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    ExportRequest request;
    QVector<VLayoutPiece> pieces;
    VLayoutGeneratorPtr generator(new VLayoutGenerator());
    LayoutSettingsDialog settings(generator.get(), nullptr, true);   // never shown; same model the command line uses
    if (window != nullptr && qApp->getCurrentData()->DataPieces()->isEmpty())
    {
        error = QStringLiteral("The pattern has no pieces yet; create them with add_piece first.");
    }
    else if (window != nullptr)
    {
        request = readExportRequest(arguments, error);
        pieces = MainWindow::preparePiecesForLayout(*qApp->getCurrentData()->DataPieces());
    }
    if (error.isEmpty() && request.mode == QLatin1String("layout") && window->hasUnsavedLayout())
    {
        error = QStringLiteral("The layout has unsaved changes, which this export would replace. Use mode "
                               "\"edited\" to export it, or save it first.");
    }
    if (error.isEmpty() && request.mode == QLatin1String("edited"))
    {
        openLayout(error);
        if (error.isEmpty() && !arguments.value(QStringLiteral("allow_problems")).toBool(false))
        {
            const QJsonObject layout = layoutJson(window);
            int empty = 0;
            const QJsonArray sheets = layout.value(QStringLiteral("sheets")).toArray();
            for (const QJsonValue &sheet : sheets)
            {
                empty += sheet.toObject().value(QStringLiteral("pieces")).toArray().isEmpty() ? 1 : 0;
            }
            const int bad = layout.value(QStringLiteral("problem_pieces")).toInt();
            const int tray = layout.value(QStringLiteral("tray")).toArray().size();
            if (bad > 0 || tray > 0 || empty > 0)
            {
                error = QStringLiteral("The layout has problems: %1 piece(s) overlapping or over an edge, %2 in "
                                       "the tray, %3 empty sheet(s). Fix them, or set allow_problems.")
                            .arg(bad).arg(tray).arg(empty);
            }
        }
    }
    // Validated before the user is asked.
    if (error.isEmpty() && request.mode == QLatin1String("layout"))
    {
        const QString paper_unit = textArg(arguments, "paper_unit").toLower();
        const QString unit_name = paper_unit.isEmpty() ? QStringLiteral("mm") : paper_unit;
        if (unit_name != QLatin1String("mm") && unit_name != QLatin1String("cm") && unit_name != QLatin1String("inch"))
        {
            error = QStringLiteral("'paper_unit' must be \"mm\", \"cm\" or \"inch\".");
        }
        else
        {
            selectPaper(arguments, settings, unit_name, error);
        }
        if (error.isEmpty())
        {
            selectSpacing(arguments, settings, unit_name, error);
        }
        if (error.isEmpty())
        {
            checkPiecesFit(settings, pieces, error);
        }
    }

    if (error.isEmpty())
    {
        const QString suffix = ExportLayoutDialog::exportFormatSuffix(request.format);
        const QStringList existing = QDir(request.directory).entryList(
            QStringList{request.name + QLatin1String("*") + suffix}, QDir::Files);
        const QString replaced = existing.isEmpty() ? QString()
                                                    : QObject::tr("\n\n%1 existing file(s) with such names will be "
                                                                  "replaced.").arg(existing.size());
        if (!mcp_files::confirmFileAccess(window, QObject::tr("An MCP client wants to export the pattern"),
                               QObject::tr("An MCP client wants to export the pattern pieces as %1 to this "
                                           "folder:\n\n%2\n\nFile names: %3*%4%5")
                                   .arg(request.format_name.toUpper(), request.directory, request.name, suffix,
                                        replaced),
                               QStringLiteral("export:") + request.directory))
        {
            error = QStringLiteral("The user did not allow exporting to \"%1\".").arg(request.directory);
        }
    }

    // The same steps as the command-line export (DoExport), without quitting the program.
    const QDateTime started = QDateTime::currentDateTime().addSecs(-1);
    int pages = 0;
    if (error.isEmpty())
    {
        if (request.mode != QLatin1String("edited"))
        {
            window->pieceList = pieces;
        }
        try
        {
            if (request.mode == QLatin1String("layout"))
            {
                generator->setTextAsPaths(false);
                if (window->LayoutSettings(*generator))
                {
                    pages = window->scenes.size();
                }
                else
                {
                    error = QStringLiteral("The layout could not be created (see the message in Seamly2D).");
                }
            }
            if (request.mode == QLatin1String("edited"))
            {
                pages = window->scenes.size();
            }
            if (error.isEmpty())
            {
                const bool sheets = request.mode != QLatin1String("pieces");
                ExportLayoutDialog dialog(sheets ? pages : 1, sheets ? Draw::Layout : Draw::Modeling,
                                          request.name, window);
                dialog.setDestinationPath(request.directory);
                dialog.selectFormat(request.format);
                dialog.setBinaryDXFFormat(true);
                dialog.setTextAsPaths(false);
                window->ExportData(request.mode == QLatin1String("edited") ? QVector<VLayoutPiece>()
                                                                           : window->pieceList, dialog);
            }
        }
        catch (const VException &exception)
        {
            error = QStringLiteral("Export failed: %1").arg(exception.ErrorMessage());
        }
        if (request.mode == QLatin1String("layout"))
        {
            window->m_quietLayout = true;
            window->restoreSavedLayout();
            window->m_quietLayout = false;
        }
    }
    const QJsonArray files = error.isEmpty() ? writtenFiles(request, started) : QJsonArray();
    if (error.isEmpty() && files.isEmpty())
    {
        error = QStringLiteral("No file was written to \"%1\" (see the message in Seamly2D).").arg(request.directory);
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        result = McpToolResult::ok(
            QStringLiteral("Exported %1 file(s) to %2.").arg(files.size()).arg(request.directory),
            QJsonObject{{QStringLiteral("mode"), request.mode},
                        {QStringLiteral("format"), request.format_name},
                        {QStringLiteral("directory"), request.directory},
                        {QStringLiteral("pages"), pages},
                        {QStringLiteral("pieces"), pieces.size()},
                        {QStringLiteral("files"), files}});
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::createLayout(const QJsonObject &arguments)
{
    QString error;
    MainWindow *window = enterLayoutMode(error);
    if (!error.isEmpty())
    {
        return McpToolResult::error(error);
    }

    VLayoutGeneratorPtr generator(new VLayoutGenerator());
    LayoutSettingsDialog settings(generator.get(), nullptr, true);   // never shown, as in exportLayout
    const QString paper_unit = textArg(arguments, "paper_unit").toLower();
    const QString unit_name = paper_unit.isEmpty() ? QStringLiteral("mm") : paper_unit;
    const bool exists = window->layoutEditor != nullptr && !window->layoutModel.sheets().isEmpty();

    if (unit_name != QLatin1String("mm") && unit_name != QLatin1String("cm") && unit_name != QLatin1String("inch"))
    {
        error = QStringLiteral("'paper_unit' must be \"mm\", \"cm\" or \"inch\".");
    }
    else if (exists && !arguments.value(QStringLiteral("replace")).toBool(false))
    {
        error = QStringLiteral("There is a layout already (see get_layout). Set 'replace' to make a new one.");
    }
    if (error.isEmpty())
    {
        selectPaper(arguments, settings, unit_name, error);
    }
    if (error.isEmpty())
    {
        selectSpacing(arguments, settings, unit_name, error);
    }
    if (error.isEmpty())
    {
        checkPiecesFit(settings, window->pieceList, error);
    }
    if (error.isEmpty() && exists
        && !mcp_files::confirmFileAccess(window, QObject::tr("An MCP client wants to replace the layout"),
                                         QObject::tr("An MCP client wants to arrange all pieces anew. The current "
                                                     "layout and its unsaved changes are replaced."),
                                         QStringLiteral("layout:") + qApp->getFilePath()))
    {
        error = QStringLiteral("The user did not allow replacing the layout.");
    }
    if (error.isEmpty() && !window->LayoutSettings(*generator))
    {
        error = QStringLiteral("The layout could not be created (see the message in Seamly2D).");
    }

    return error.isEmpty() ? McpToolResult::ok(QStringLiteral("Made a new layout:"), layoutJson(window))
                           : McpToolResult::error(error);
}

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
    else if (window != nullptr && mode == QLatin1String("layout"))
    {
        enterLayoutMode(error);
        if (error.isEmpty() && arguments.contains(QStringLiteral("sheet")))
        {
            const int sheet = arguments.value(QStringLiteral("sheet")).toInt();
            if (sheet < 1 || sheet > window->ui->listWidget->count())
            {
                error = QStringLiteral("There is no sheet %1.").arg(sheet);
            }
            else
            {
                window->ui->listWidget->setCurrentRow(sheet - 1);
                window->showLayoutPages(sheet - 1);
            }
        }
    }
    else if (window != nullptr)
    {
        error = QStringLiteral("Unknown mode \"%1\". Use \"draft\", \"piece\" or \"layout\".").arg(mode);
    }

    result = error.isEmpty() ? McpToolResult::ok(QStringLiteral("The window now shows the %1 view.").arg(mode))
                             : McpToolResult::error(error);
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
McpToolResult PatternEditor::screenshot(const QJsonObject &arguments)
{
    McpToolResult result;
    QGraphicsView *view = qApp->getSceneView();
    // In Layout mode the view shows the sheet, which is not the application's current scene.
    const bool layout = view != nullptr && qApp->getCurrentDocument() != nullptr
                        && qobject_cast<VPattern *>(qApp->getCurrentDocument())->getDraftStage() == Draw::Layout;
    QGraphicsScene *scene = layout ? view->scene() : qApp->getCurrentScene();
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
McpToolResult PatternEditor::openPattern(const QJsonObject &arguments)
{
    McpToolResult result;
    QString error;
    MainWindow *window = mainWindow(error);
    const QFileInfo info(textArg(arguments, "path"));
    QString measurements = textArg(arguments, "measurements_path");
    const QFileInfo measurement_info(measurements);
    if (window != nullptr
        && (window->isWindowModified() || !qApp->getFilePath().isEmpty() || window->draft_block_combobox->count() > 0))
    {
        error = QStringLiteral("This window already contains a pattern. A file can only be opened into an empty "
                               "window (Seamly2D would open a new window without an MCP connection). Save the "
                               "current pattern and close it first, or ask the user to open the file.");
    }
    else if (window != nullptr && !info.isAbsolute())
    {
        error = QStringLiteral("'path' must be an absolute path.");
    }
    else if (window != nullptr && info.suffix() != sm2dExt && info.suffix() != valExt)
    {
        error = QStringLiteral("Pattern files end in .%1 (got \"%2\").").arg(sm2dExt, info.fileName());
    }
    else if (window != nullptr && (!info.isFile() || !info.isReadable()))
    {
        error = QStringLiteral("\"%1\" does not exist or cannot be read.").arg(info.absoluteFilePath());
    }
    else if (window != nullptr && !measurements.isEmpty()
             && (!measurement_info.isAbsolute() || !measurement_info.isFile() || !measurement_info.isReadable()))
    {
        error = QStringLiteral("'measurements_path' must be the absolute path of an existing measurement file.");
    }

    const QString file = QDir::cleanPath(info.absoluteFilePath());
    if (error.isEmpty()
        && !mcp_files::confirmFileAccess(window, QObject::tr("An MCP client wants to open a pattern"),
                              QObject::tr("An MCP client wants to open this pattern file:\n\n%1").arg(file), file))
    {
        error = QStringLiteral("The user did not allow opening \"%1\".").arg(file);
    }
    if (error.isEmpty())
    {
        measurements = measurements.isEmpty() ? measurements : measurement_info.absoluteFilePath();
        if (!window->LoadPattern(file, measurements))
        {
            error = QStringLiteral("The pattern could not be loaded (see the message in Seamly2D).");
        }
    }

    if (!error.isEmpty())
    {
        result = McpToolResult::error(error);
    }
    else
    {
        const McpToolResult info_result = getPatternInfo(QJsonObject());
        result = McpToolResult::ok(QStringLiteral("Opened the pattern:"), info_result.structured);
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
        && !mcp_files::confirmFileAccess(window, QObject::tr("An MCP client wants to save the pattern"),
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
