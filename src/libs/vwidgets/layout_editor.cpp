//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_editor.cpp
//
//  @brief  Interactive editing of a LayoutModel: one scene per sheet, with its own undo stack.
//
//  @copyright
//  Copyright (C) 2026 Seamly, LLC
//  https://github.com/fashionfreedom/seamly2d
//
//  Seamly2D is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  Seamly2D is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with Seamly2D. If not, see <http://www.gnu.org/licenses/>.
//---------------------------------------------------------------------------------------------------------------------

#include "layout_editor.h"

#include <QApplication>
#include <QGraphicsRectItem>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <QUndoCommand>
#include <cmath>

#include "vmaingraphicsview.h"
#include "../vmisc/def.h"
#include "../vmisc/vabstractapplication.h"
#include "../vmisc/vcommonsettings.h"

namespace
{
const qreal snapAngle = 15.0;  // Degrees, while rotating by the handle with Shift held.
const qreal snapDistance = 8.0;  // Screen pixels within which a dragged piece snaps.
}

//---------------------------------------------------------------------------------------------------------------------
class LayoutChange : public QUndoCommand
{
public:
    LayoutChange(LayoutEditor *editor, const QVector<LayoutPlacement> &before,
                 const QVector<LayoutPlacement> &after, const QString &text)
        : QUndoCommand(text)
        , m_editor(editor)
        , m_before(before)
        , m_after(after)
    {}

    virtual void undo() override { m_editor->apply(m_before); }
    virtual void redo() override { m_editor->apply(m_after); }

private:
    Q_DISABLE_COPY(LayoutChange)
    LayoutEditor             *m_editor;
    QVector<LayoutPlacement>  m_before;
    QVector<LayoutPlacement>  m_after;
};

//---------------------------------------------------------------------------------------------------------------------
LayoutPieceItem::LayoutPieceItem(const VLayoutPiece &piece)
    : QGraphicsPathItem()
    , m_pieceId(piece.getId())
{
    setFlags(QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemIsMovable);
    setPiece(piece);
}

//---------------------------------------------------------------------------------------------------------------------
quint32 LayoutPieceItem::pieceId() const
{
    return m_pieceId;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutPieceItem::setPiece(const VLayoutPiece &piece)
{
    setPos(0, 0);
    setTransform(QTransform());
    QPainterPath outline;
    outline.addPolygon(layout_check::outline(piece));
    outline.closeSubpath();
    setPath(outline);
    m_spacingRect = layout_check::spacingOutline(piece).boundingRect();

    delete m_drawing;
    m_drawing = piece.GetItem(false);
    m_drawing->setParentItem(this);
    m_drawing->setAcceptedMouseButtons(Qt::NoButton);
}

//---------------------------------------------------------------------------------------------------------------------
layout_check::Bounds LayoutPieceItem::bounds() const
{
    return {path().boundingRect().translated(pos()), m_spacingRect.translated(pos())};
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutPieceItem::setProblems(bool offSheet, bool overlapping)
{
    m_offSheet = offSheet;
    m_overlapping = overlapping;

    QStringList problems;
    if (offSheet)
    {
        problems.append(QApplication::translate("LayoutPieceItem", "The piece reaches over the edge of the sheet."));
    }
    if (overlapping)
    {
        problems.append(QApplication::translate("LayoutPieceItem",
                                                "The piece overlaps another one or is closer than the gap allows."));
    }
    setToolTip(problems.join(QLatin1Char('\n')));
    update();
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutPieceItem::hasProblem() const
{
    return m_offSheet || m_overlapping;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutPieceItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    Q_UNUSED(widget)

    const bool selected = option->state & QStyle::State_Selected;
    if (selected || hasProblem())
    {
        QColor fill = hasProblem() ? QColor(Qt::red) : QApplication::palette().color(QPalette::Highlight);
        QPen pen(fill, selected ? 2 : 1);
        pen.setCosmetic(true);
        fill.setAlpha(50);
        painter->setPen(pen);
        painter->setBrush(fill);
        painter->drawPath(path());
    }
}

//---------------------------------------------------------------------------------------------------------------------
LayoutEditorScene::LayoutEditorScene(LayoutEditor *editor, int sheet)
    : VMainGraphicsScene(editor)
    , m_editor(editor)
    , m_sheet(sheet)
{
    const LayoutSheet layoutSheet = editor->model().sheets().at(sheet);
    const QRectF rect(QPointF(0, 0), QSizeF(layoutSheet.size));

    setBackgroundBrush(QColor(qApp->Settings()->getBackgroundColor()));
    addRect(rect.translated(4, 4), Qt::NoPen, Qt::black)->setZValue(-2);
    addRect(rect, QPen(Qt::black, 1), Qt::white)->setZValue(-1);

    QPainterPath handle;
    handle.moveTo(0, 0);
    handle.lineTo(0, -20);
    handle.addEllipse(QPointF(0, -27), 7, 7);
    m_handle = addPath(handle, QPen(QApplication::palette().color(QPalette::Highlight), 2), Qt::white);
    m_handle->setFlag(QGraphicsItem::ItemIgnoresTransformations);
    m_handle->setZValue(10);
    m_handle->setToolTip(tr("Drag to rotate. Hold Shift for steps of 15 degrees."));
    m_handle->setVisible(false);

    for (const LayoutPlacement &placement : layoutSheet.placements)
    {
        auto *item = new LayoutPieceItem(editor->model().placedPiece(placement.pieceId));
        addItem(item);
        m_items.insert(placement.pieceId, item);
    }

    updateProblems();
    setSceneRect(rect.adjusted(-20, -40, 20, 20));
    connect(this, &QGraphicsScene::selectionChanged, this, &LayoutEditorScene::updateRotationHandle);
}

//---------------------------------------------------------------------------------------------------------------------
LayoutEditorScene::~LayoutEditorScene()
{
    // Deleting selected items reports a changed selection, which must not reach a half destroyed scene.
    disconnect(this, &QGraphicsScene::selectionChanged, this, &LayoutEditorScene::updateRotationHandle);
}

//---------------------------------------------------------------------------------------------------------------------
LayoutPieceItem *LayoutEditorScene::pieceItem(quint32 pieceId) const
{
    return m_items.value(pieceId, nullptr);
}

//---------------------------------------------------------------------------------------------------------------------
QList<LayoutPieceItem *> LayoutEditorScene::selectedPieces() const
{
    QList<LayoutPieceItem *> pieces;
    for (LayoutPieceItem *item : m_items)
    {
        if (item->isSelected())
        {
            pieces.append(item);
        }
    }
    return pieces;
}

//---------------------------------------------------------------------------------------------------------------------
QGraphicsItem *LayoutEditorScene::rotationHandle() const
{
    return m_handle;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::moveSelected(const QPointF &offset)
{
    QVector<LayoutPlacement> placements;
    for (const LayoutPieceItem *item : selectedPieces())
    {
        placements.append(LayoutModel::translated(m_editor->model().placement(item->pieceId()), offset));
    }
    m_editor->change(placements, tr("Move pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
// Several pieces turn around their common center, as if they were one.
void LayoutEditorScene::rotateSelected(qreal degrees)
{
    if (m_editor->model().keepsGrain() && !qFuzzyIsNull(std::remainder(degrees, 180.0)))
    {
        return;
    }

    const QPointF pivot = selectionCenter();
    QVector<LayoutPlacement> placements;
    for (const LayoutPieceItem *item : selectedPieces())
    {
        placements.append(LayoutModel::rotated(m_editor->model().placement(item->pieceId()), degrees, pivot));
    }
    m_editor->change(placements, tr("Rotate pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::flipSelected()
{
    if (!canFlipSelected())
    {
        return;
    }

    const qreal axis = selectionCenter().x();
    QVector<LayoutPlacement> placements;
    for (const LayoutPieceItem *item : selectedPieces())
    {
        placements.append(LayoutModel::flipped(m_editor->model().placement(item->pieceId()), axis));
    }
    m_editor->change(placements, tr("Mirror pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutEditorScene::canFlipSelected() const
{
    for (const LayoutPieceItem *item : selectedPieces())
    {
        const VLayoutPiece piece = m_editor->model().placedPiece(item->pieceId());
        // Flipping a piece back is allowed.
        if (piece.IsForbidFlipping() && !piece.isMirror())
        {
            return false;
        }
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::updateProblems()
{
    const QSize size = m_editor->model().sheets().at(m_sheet).size;
    const layout_check::Problems problems = layout_check::check(m_editor->model().pieces().at(m_sheet), size);
    for (LayoutPieceItem *item : std::as_const(m_items))
    {
        item->setProblems(problems.offSheet.contains(item->pieceId()),
                          problems.overlapping.contains(item->pieceId()));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::snapDraggedPieces(const QWidget *viewport)
{
    const auto *view = viewport ? qobject_cast<const QGraphicsView *>(viewport->parentWidget()) : nullptr;
    if (view == nullptr)
    {
        return;
    }

    layout_check::Bounds moving;
    QVector<layout_check::Bounds> others;
    QList<LayoutPieceItem *> dragged;
    for (LayoutPieceItem *item : std::as_const(m_items))
    {
        const layout_check::Bounds bounds = item->bounds();
        if (item->isSelected())
        {
            dragged.append(item);
            moving.outline = moving.outline.united(bounds.outline);
            moving.spacing = moving.spacing.united(bounds.spacing);
        }
        else
        {
            others.append(bounds);
        }
    }

    // Nothing has moved while a rubber band is drawn.
    if (dragged.isEmpty() || dragged.first()->pos().isNull())
    {
        return;
    }

    const qreal threshold = snapDistance / QLineF(0, 0, view->transform().m11(), view->transform().m12()).length();
    const QPointF offset = layout_check::snapOffset(moving, others,
                                                    m_editor->model().sheets().at(m_sheet).size, threshold);
    for (LayoutPieceItem *item : std::as_const(dragged))
    {
        item->moveBy(offset.x(), offset.y());
    }
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::updateRotationHandle()
{
    QRectF rect;
    for (const LayoutPieceItem *item : selectedPieces())
    {
        rect = rect.united(item->path().boundingRect());
    }

    m_handle->setVisible(!rect.isNull());
    if (!rect.isNull())
    {
        m_handle->setPos(rect.center().x(), rect.top());
    }
}

//---------------------------------------------------------------------------------------------------------------------
QPointF LayoutEditorScene::selectionCenter() const
{
    QRectF rect;
    for (const LayoutPieceItem *item : selectedPieces())
    {
        rect = rect.united(item->path().boundingRect());
    }
    return rect.center();
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutEditorScene::handlesKey(const QKeyEvent *event) const
{
    if (event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo))
    {
        return true;
    }

    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
    {
        return false;
    }

    switch (event->key())
    {
        case Qt::Key_Left:
        case Qt::Key_Right:
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_R:
        case Qt::Key_E:
        case Qt::Key_M:
            return !selectedPieces().isEmpty();
        default:
            return false;
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutEditorScene::event(QEvent *event)
{
    // Keep the keys of the editor from being taken by shortcuts of the main window.
    if (event->type() == QEvent::ShortcutOverride && handlesKey(static_cast<QKeyEvent *>(event)))
    {
        event->accept();
        return true;
    }
    return VMainGraphicsScene::event(event);
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::keyPressEvent(QKeyEvent *event)
{
    if (!handlesKey(event))
    {
        VMainGraphicsScene::keyPressEvent(event);
        return;
    }

    const bool  shift = event->modifiers() & Qt::ShiftModifier;
    const qreal step  = ToPixel(shift ? 10 : 1, Unit::Mm);

    if (event->matches(QKeySequence::Undo))
    {
        m_editor->undoStack()->undo();
    }
    else if (event->matches(QKeySequence::Redo))
    {
        m_editor->undoStack()->redo();
    }
    else
    {
        switch (event->key())
        {
            case Qt::Key_Left:  moveSelected(QPointF(-step, 0)); break;
            case Qt::Key_Right: moveSelected(QPointF(step, 0));  break;
            case Qt::Key_Up:    moveSelected(QPointF(0, -step)); break;
            case Qt::Key_Down:  moveSelected(QPointF(0, step));  break;
            case Qt::Key_R:     rotateSelected(shift ? -90 : 90); break;
            case Qt::Key_E:     rotateSelected(180); break;
            case Qt::Key_M:     flipSelected(); break;
            default: break;
        }
    }
    event->accept();
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    const auto *view = event->widget() ? qobject_cast<const VMainGraphicsView *>(event->widget()->parentWidget())
                                       : nullptr;

    // While the view is zooming to an area or panning, the mouse must not move pieces.
    if (view != nullptr && view->isNavigating())
    {
        event->ignore();
        return;
    }

    if (view != nullptr && event->button() == Qt::LeftButton && m_handle->isVisible()
        && itemAt(event->scenePos(), view->viewportTransform()) == m_handle)
    {
        m_rotating = true;
        m_turn = 0;
        m_pivot = selectionCenter();
        m_startAngle = QLineF(m_pivot, event->scenePos()).angle();
        event->accept();
        return;
    }

    // A right click must keep the selection that the context menu works on.
    if (event->button() == Qt::RightButton)
    {
        event->accept();
        return;
    }

    VMainGraphicsScene::mousePressEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_rotating)
    {
        // QLineF measures counterclockwise, QTransform turns clockwise on screen.
        m_turn = m_startAngle - QLineF(m_pivot, event->scenePos()).angle();
        if (m_editor->model().keepsGrain())
        {
            m_turn = std::round(m_turn / 180.0) * 180.0;
        }
        else if (event->modifiers() & Qt::ShiftModifier)
        {
            m_turn = std::round(m_turn / snapAngle) * snapAngle;
        }

        QTransform preview;
        preview.translate(m_pivot.x(), m_pivot.y());
        preview.rotate(m_turn);
        preview.translate(-m_pivot.x(), -m_pivot.y());
        for (LayoutPieceItem *item : selectedPieces())
        {
            item->setTransform(preview);
        }
        event->accept();
        return;
    }

    VMainGraphicsScene::mouseMoveEvent(event);

    // Qt places the dragged items anew from the mouse position on each move, so the snapping does not add up.
    if (m_editor->isSnapping() && (event->buttons() & Qt::LeftButton))
    {
        snapDraggedPieces(event->widget());
    }
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_rotating)
    {
        m_rotating = false;
        for (LayoutPieceItem *item : selectedPieces())
        {
            item->setTransform(QTransform());
        }
        if (!qFuzzyIsNull(m_turn))
        {
            rotateSelected(m_turn);
        }
        event->accept();
        return;
    }

    VMainGraphicsScene::mouseReleaseEvent(event);

    // Dragged items have left their position at the origin.
    QVector<LayoutPlacement> placements;
    for (const LayoutPieceItem *item : std::as_const(m_items))
    {
        if (!item->pos().isNull())
        {
            placements.append(LayoutModel::translated(m_editor->model().placement(item->pieceId()), item->pos()));
        }
    }
    m_editor->change(placements, tr("Move pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    // A right click on a piece that isn't selected works on that piece alone.
    for (QGraphicsItem *item : items(event->scenePos()))
    {
        if (auto *piece = dynamic_cast<LayoutPieceItem *>(item))
        {
            if (!piece->isSelected())
            {
                clearSelection();
                piece->setSelected(true);
            }
            break;
        }
    }

    QMenu menu(event->widget());
    QAction *clockwise = menu.addAction(tr("Rotate 90° clockwise") + QStringLiteral("\tR"));
    QAction *counterclockwise = menu.addAction(tr("Rotate 90° counterclockwise") + QStringLiteral("\tShift+R"));
    QAction *half = menu.addAction(tr("Rotate 180°") + QStringLiteral("\tE"));
    QAction *byAngle = menu.addAction(tr("Rotate by angle…"));
    QAction *flip = menu.addAction(tr("Mirror") + QStringLiteral("\tM"));
    const bool selected = !selectedPieces().isEmpty();
    const bool keepGrain = m_editor->model().keepsGrain();
    for (QAction *action : {clockwise, counterclockwise, byAngle})
    {
        action->setEnabled(selected && !keepGrain);
    }
    half->setEnabled(selected);
    flip->setEnabled(selected && canFlipSelected());
    menu.addSeparator();
    QAction *snap = menu.addAction(tr("Snap to sheet and pieces"));
    snap->setCheckable(true);
    snap->setChecked(m_editor->isSnapping());
    QAction *grain = menu.addAction(tr("Keep grain direction (rotate by 180° only)"));
    grain->setCheckable(true);
    grain->setChecked(keepGrain);
    menu.addSeparator();
    QAction *undo = m_editor->undoStack()->createUndoAction(&menu, tr("Undo"));
    QAction *redo = m_editor->undoStack()->createRedoAction(&menu, tr("Redo"));
    menu.addActions({undo, redo});

    const QAction *chosen = menu.exec(event->screenPos());
    if (chosen == clockwise)
    {
        rotateSelected(90);
    }
    else if (chosen == counterclockwise)
    {
        rotateSelected(-90);
    }
    else if (chosen == half)
    {
        rotateSelected(180);
    }
    else if (chosen == byAngle)
    {
        bool ok = false;
        const qreal angle = QInputDialog::getDouble(event->widget(), tr("Rotate"),
                                                    tr("Angle in degrees, clockwise:"), 0, -360, 360, 2, &ok);
        if (ok)
        {
            rotateSelected(angle);
        }
    }
    else if (chosen == flip)
    {
        flipSelected();
    }
    else if (chosen == snap)
    {
        m_editor->setSnapping(snap->isChecked());
    }
    else if (chosen == grain)
    {
        m_editor->setKeepGrain(grain->isChecked());
    }
    event->accept();
}

//---------------------------------------------------------------------------------------------------------------------
LayoutEditor::LayoutEditor(LayoutModel *model, QObject *parent)
    : QObject(parent)
    , m_model(model)
{
    for (int i = 0; i < m_model->sheets().size(); ++i)
    {
        m_scenes.append(new LayoutEditorScene(this, i));
    }
}

//---------------------------------------------------------------------------------------------------------------------
int LayoutEditor::sheetCount() const
{
    return m_scenes.size();
}

//---------------------------------------------------------------------------------------------------------------------
LayoutEditorScene *LayoutEditor::scene(int sheet) const
{
    return m_scenes.value(sheet, nullptr);
}

//---------------------------------------------------------------------------------------------------------------------
QUndoStack *LayoutEditor::undoStack()
{
    return &m_undoStack;
}

//---------------------------------------------------------------------------------------------------------------------
const LayoutModel &LayoutEditor::model() const
{
    return *m_model;
}

//---------------------------------------------------------------------------------------------------------------------
int LayoutEditor::problemCount() const
{
    int count = 0;
    const QVector<LayoutSheet> sheets = m_model->sheets();
    const QVector<QVector<VLayoutPiece>> pieces = m_model->pieces();
    for (int i = 0; i < sheets.size(); ++i)
    {
        count += layout_check::check(pieces.at(i), sheets.at(i).size).pieces().size();
    }
    return count;
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutEditor::isSnapping() const
{
    return m_snapping;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::setSnapping(bool snapping)
{
    m_snapping = snapping;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::setKeepGrain(bool keep)
{
    if (keep != m_model->keepsGrain())
    {
        m_model->setKeepGrain(keep);
        emit optionsChanged();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::change(const QVector<LayoutPlacement> &placements, const QString &text)
{
    if (placements.isEmpty())
    {
        return;
    }

    QVector<LayoutPlacement> before;
    for (const LayoutPlacement &placement : placements)
    {
        before.append(m_model->placement(placement.pieceId));
    }
    m_undoStack.push(new LayoutChange(this, before, placements, text));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::apply(const QVector<LayoutPlacement> &placements)
{
    for (const LayoutPlacement &placement : placements)
    {
        m_model->setPlacement(placement);
        for (LayoutEditorScene *scene : std::as_const(m_scenes))
        {
            if (LayoutPieceItem *item = scene->pieceItem(placement.pieceId))
            {
                item->setPiece(m_model->placedPiece(placement.pieceId));
                scene->updateRotationHandle();
            }
        }
    }
    for (LayoutEditorScene *scene : std::as_const(m_scenes))
    {
        scene->updateProblems();
    }
    emit changed();
}
