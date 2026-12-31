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
#include <QGraphicsSceneDragDropEvent>
#include <QMimeData>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <QUndoCommand>
#include <algorithm>
#include <cmath>

#include "vmaingraphicsview.h"
#include "../vlayout/layout_packer.h"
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
    LayoutChange(LayoutEditor *editor, const LayoutState &before, const LayoutState &after, const QString &text)
        : QUndoCommand(text)
        , m_editor(editor)
        , m_before(before)
        , m_after(after)
    {}

    virtual void undo() override { m_editor->apply(m_before); }
    virtual void redo() override { m_editor->apply(m_after); }

private:
    Q_DISABLE_COPY(LayoutChange)
    LayoutEditor *m_editor;
    LayoutState   m_before;
    LayoutState   m_after;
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
void LayoutPieceItem::setLocked(bool locked)
{
    m_locked = locked;
    setFlag(QGraphicsItem::ItemIsMovable, !locked);
    update();
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutPieceItem::isLocked() const
{
    return m_locked;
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
    if (m_locked)
    {
        QPen pen(Qt::darkGray, 3, Qt::DashLine);
        pen.setCosmetic(true);
        painter->setPen(pen);
        painter->setBrush(QColor(128, 128, 128, 40));
        painter->drawPath(path());
    }
}

//---------------------------------------------------------------------------------------------------------------------
LayoutEditorScene::LayoutEditorScene(LayoutEditor *editor, int sheet)
    : VMainGraphicsScene(editor)
    , m_editor(editor)
    , m_sheet(sheet)
{
    setBackgroundBrush(QColor(qApp->Settings()->getBackgroundColor()));
    m_shadow = addRect(QRectF(), Qt::NoPen, Qt::black);
    m_shadow->setZValue(-2);
    m_paper = addRect(QRectF(), QPen(Qt::black, 1), Qt::white);
    m_paper->setZValue(-1);

    QPainterPath handle;
    handle.moveTo(0, 0);
    handle.lineTo(0, -20);
    handle.addEllipse(QPointF(0, -27), 7, 7);
    m_handle = addPath(handle, QPen(QApplication::palette().color(QPalette::Highlight), 2), Qt::white);
    m_handle->setFlag(QGraphicsItem::ItemIgnoresTransformations);
    m_handle->setZValue(10);
    m_handle->setToolTip(tr("Drag to rotate. Hold Shift for steps of 15 degrees."));
    m_handle->setVisible(false);

    sync();
    connect(this, &QGraphicsScene::selectionChanged, this, &LayoutEditorScene::updateRotationHandle);
}

//---------------------------------------------------------------------------------------------------------------------
LayoutEditorScene::~LayoutEditorScene()
{
    // Deleting selected items reports a changed selection, which must not reach a half destroyed scene.
    disconnect(this, &QGraphicsScene::selectionChanged, this, &LayoutEditorScene::updateRotationHandle);
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::sync()
{
    const LayoutSheet sheet = m_editor->model().sheets().at(m_sheet);
    const QRectF rect(QPointF(0, 0), QSizeF(sheet.size));
    m_shadow->setRect(rect.translated(4, 4));
    m_paper->setRect(rect);
    setSceneRect(rect.adjusted(-20, -40, 20, 20));

    QSet<quint32> present;
    for (const LayoutPlacement &placement : sheet.placements)
    {
        present.insert(placement.pieceId);
    }
    const QList<quint32> ids = m_items.keys();
    for (const quint32 id : ids)
    {
        if (!present.contains(id))
        {
            delete m_items.take(id);
        }
    }

    for (const LayoutPlacement &placement : sheet.placements)
    {
        const VLayoutPiece piece = m_editor->model().placedPiece(placement.pieceId);
        LayoutPieceItem *item = m_items.value(placement.pieceId, nullptr);
        if (item == nullptr)
        {
            item = new LayoutPieceItem(piece);
            addItem(item);
            m_items.insert(placement.pieceId, item);
        }
        else
        {
            item->setPiece(piece);
        }
        item->setLocked(placement.locked);
    }

    updateProblems();
    updateRotationHandle();
}

//---------------------------------------------------------------------------------------------------------------------
QList<LayoutPieceItem *> LayoutEditorScene::movablePieces() const
{
    QList<LayoutPieceItem *> pieces = selectedPieces();
    for (int i = pieces.size() - 1; i >= 0; --i)
    {
        if (pieces.at(i)->isLocked())
        {
            pieces.removeAt(i);
        }
    }
    return pieces;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> LayoutEditorScene::selectedIds() const
{
    QVector<quint32> ids;
    for (const LayoutPieceItem *item : selectedPieces())
    {
        ids.append(item->pieceId());
    }
    std::sort(ids.begin(), ids.end());
    return ids;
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
    for (const LayoutPieceItem *item : movablePieces())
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
    for (const LayoutPieceItem *item : movablePieces())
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
    for (const LayoutPieceItem *item : movablePieces())
    {
        placements.append(LayoutModel::flipped(m_editor->model().placement(item->pieceId()), axis));
    }
    m_editor->change(placements, tr("Mirror pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutEditorScene::canFlipSelected() const
{
    for (const LayoutPieceItem *item : movablePieces())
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
        if (item->isSelected() && !item->isLocked())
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
void LayoutEditorScene::alignSelected(Qt::Alignment alignment)
{
    QRectF all;
    for (const LayoutPieceItem *item : selectedPieces())
    {
        all = all.united(item->path().boundingRect());
    }

    // Locked pieces count for the edge to line up with, but stay.
    QVector<LayoutPlacement> placements;
    for (const LayoutPieceItem *item : movablePieces())
    {
        const QRectF rect = item->path().boundingRect();
        QPointF offset;
        switch (static_cast<int>(alignment))
        {
            case Qt::AlignLeft:    offset.setX(all.left() - rect.left()); break;
            case Qt::AlignRight:   offset.setX(all.right() - rect.right()); break;
            case Qt::AlignHCenter: offset.setX(all.center().x() - rect.center().x()); break;
            case Qt::AlignTop:     offset.setY(all.top() - rect.top()); break;
            case Qt::AlignBottom:  offset.setY(all.bottom() - rect.bottom()); break;
            case Qt::AlignVCenter: offset.setY(all.center().y() - rect.center().y()); break;
            default: return;
        }
        if (!offset.isNull())
        {
            placements.append(LayoutModel::translated(m_editor->model().placement(item->pieceId()), offset));
        }
    }
    m_editor->change(placements, tr("Align pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::distributeSelected(Qt::Orientation orientation)
{
    QList<LayoutPieceItem *> items = movablePieces();
    if (items.size() < 3)
    {
        return;
    }

    const bool across = orientation == Qt::Horizontal;
    const auto start = [across](const LayoutPieceItem *item)
    {
        const QRectF rect = item->path().boundingRect();
        return across ? rect.left() : rect.top();
    };
    const auto length = [across](const LayoutPieceItem *item)
    {
        const QRectF rect = item->path().boundingRect();
        return across ? rect.width() : rect.height();
    };
    std::sort(items.begin(), items.end(), [&start, &length](const LayoutPieceItem *a, const LayoutPieceItem *b)
    {
        return start(a) + length(a) / 2 < start(b) + length(b) / 2;
    });

    qreal taken = 0;
    for (const LayoutPieceItem *item : std::as_const(items))
    {
        taken += length(item);
    }
    const qreal space = (start(items.last()) + length(items.last()) - start(items.first()) - taken)
                        / (items.size() - 1);

    QVector<LayoutPlacement> placements;
    qreal position = start(items.first()) + length(items.first()) + space;
    for (int i = 1; i < items.size() - 1; ++i)
    {
        const qreal shift = position - start(items.at(i));
        placements.append(LayoutModel::translated(m_editor->model().placement(items.at(i)->pieceId()),
                                                  across ? QPointF(shift, 0) : QPointF(0, shift)));
        position += length(items.at(i)) + space;
    }
    m_editor->change(placements, tr("Distribute pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::updateRotationHandle()
{
    QRectF rect;
    for (const LayoutPieceItem *item : movablePieces())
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
    for (const LayoutPieceItem *item : movablePieces())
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
        case Qt::Key_L:
        case Qt::Key_Delete:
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
            case Qt::Key_L:     m_editor->setLocked(selectedIds(), movablePieces().size() > 0); break;
            case Qt::Key_Delete: m_editor->moveToTray(selectedIds()); break;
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
        for (LayoutPieceItem *item : movablePieces())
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
        for (LayoutPieceItem *item : movablePieces())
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

    const auto *view = event->widget() ? qobject_cast<const QGraphicsView *>(event->widget()->parentWidget())
                                       : nullptr;
    QVector<quint32> dragged;
    for (const LayoutPieceItem *item : std::as_const(m_items))
    {
        if (!item->pos().isNull())
        {
            dragged.append(item->pieceId());
        }
    }
    if (view != nullptr && !dragged.isEmpty()
        && !view->viewport()->rect().contains(view->viewport()->mapFromGlobal(event->screenPos())))
    {
        std::sort(dragged.begin(), dragged.end());
        for (LayoutPieceItem *item : std::as_const(m_items))
        {
            item->setPos(0, 0);
        }
        emit m_editor->droppedOutside(dragged, event->screenPos());
        return;
    }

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
    const bool selected = !movablePieces().isEmpty();
    const bool keepGrain = m_editor->model().keepsGrain();
    for (QAction *action : {clockwise, counterclockwise, byAngle})
    {
        action->setEnabled(selected && !keepGrain);
    }
    half->setEnabled(selected);
    flip->setEnabled(selected && canFlipSelected());
    menu.addSeparator();
    const bool locking = selected; // Unlocks only if every selected piece is locked.
    QAction *lock = menu.addAction((locking || selectedPieces().isEmpty() ? tr("Lock") : tr("Unlock"))
                                   + QStringLiteral("\tL"));
    lock->setEnabled(!selectedPieces().isEmpty());
    QMenu *moveMenu = menu.addMenu(tr("Move to"));
    moveMenu->setEnabled(selected);
    QHash<const QAction *, int> targets;
    for (int i = 0; i <= m_editor->sheetCount(); ++i)
    {
        if (i != m_sheet)
        {
            targets.insert(moveMenu->addAction(i < m_editor->sheetCount() ? tr("Sheet %1").arg(i + 1)
                                                                          : tr("New sheet")), i);
        }
    }
    QAction *toTray = moveMenu->addAction(tr("Tray") + QStringLiteral("\tDel"));

    QMenu *alignMenu = menu.addMenu(tr("Align and distribute"));
    alignMenu->setEnabled(selected && selectedPieces().size() > 1);
    QHash<const QAction *, Qt::Alignment> alignments;
    alignments.insert(alignMenu->addAction(tr("Align left")), Qt::AlignLeft);
    alignments.insert(alignMenu->addAction(tr("Align right")), Qt::AlignRight);
    alignments.insert(alignMenu->addAction(tr("Align top")), Qt::AlignTop);
    alignments.insert(alignMenu->addAction(tr("Align bottom")), Qt::AlignBottom);
    alignments.insert(alignMenu->addAction(tr("Center on a vertical line")), Qt::AlignHCenter);
    alignments.insert(alignMenu->addAction(tr("Center on a horizontal line")), Qt::AlignVCenter);
    alignMenu->addSeparator();
    QAction *across = alignMenu->addAction(tr("Distribute horizontally"));
    QAction *down = alignMenu->addAction(tr("Distribute vertically"));
    across->setEnabled(movablePieces().size() > 2);
    down->setEnabled(movablePieces().size() > 2);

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
    if (chosen == nullptr)
    {
        event->accept();
        return;
    }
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
    else if (chosen == lock)
    {
        m_editor->setLocked(selectedIds(), locking);
    }
    else if (targets.contains(chosen))
    {
        m_editor->moveToSheet(selectedIds(), targets.value(chosen));
    }
    else if (chosen == toTray)
    {
        m_editor->moveToTray(selectedIds());
    }
    else if (alignments.contains(chosen))
    {
        alignSelected(alignments.value(chosen));
    }
    else if (chosen == across)
    {
        distributeSelected(Qt::Horizontal);
    }
    else if (chosen == down)
    {
        distributeSelected(Qt::Vertical);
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
void LayoutEditorScene::dragEnterEvent(QGraphicsSceneDragDropEvent *event)
{
    if (event->mimeData()->hasFormat(QLatin1String(layoutPieceMimeType)))
    {
        event->acceptProposedAction();
        return;
    }
    VMainGraphicsScene::dragEnterEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::dragMoveEvent(QGraphicsSceneDragDropEvent *event)
{
    if (event->mimeData()->hasFormat(QLatin1String(layoutPieceMimeType)))
    {
        event->acceptProposedAction();
        return;
    }
    VMainGraphicsScene::dragMoveEvent(event);
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditorScene::dropEvent(QGraphicsSceneDragDropEvent *event)
{
    if (event->mimeData()->hasFormat(QLatin1String(layoutPieceMimeType)))
    {
        const quint32 id = event->mimeData()->data(QLatin1String(layoutPieceMimeType)).toUInt();
        m_editor->placeAt(id, m_sheet, event->scenePos());
        event->acceptProposedAction();
        return;
    }
    VMainGraphicsScene::dropEvent(event);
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

    LayoutState state = m_model->state();
    for (const LayoutPlacement &placement : placements)
    {
        for (LayoutSheet &sheet : state.sheets)
        {
            for (LayoutPlacement &current : sheet.placements)
            {
                if (current.pieceId == placement.pieceId)
                {
                    current = placement;
                }
            }
        }
    }
    replace(state, text);
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::refresh()
{
    syncScenes();
    emit changed();
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::replace(const LayoutState &state, const QString &text)
{
    m_undoStack.push(new LayoutChange(this, m_model->state(), state, text));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::addSheet(int likeSheet)
{
    LayoutState state = m_model->state();
    if (state.sheets.isEmpty())
    {
        return;
    }
    state.sheets.append(LayoutSheet{state.sheets.value(likeSheet, state.sheets.last()).size, {}});
    replace(state, tr("Add sheet"));
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutEditor::canRemoveSheet(int sheet) const
{
    const QVector<LayoutSheet> sheets = m_model->sheets();
    if (sheets.size() < 2 || sheet < 0 || sheet >= sheets.size())
    {
        return false;
    }
    return std::none_of(sheets.at(sheet).placements.cbegin(), sheets.at(sheet).placements.cend(),
                        [](const LayoutPlacement &placement) { return placement.locked; });
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::removeSheet(int sheet)
{
    if (!canRemoveSheet(sheet))
    {
        return;
    }
    LayoutState state = m_model->state();
    for (const LayoutPlacement &placement : std::as_const(state.sheets[sheet].placements))
    {
        state.unplaced.append(placement.pieceId);
    }
    state.sheets.removeAt(sheet);
    replace(state, tr("Remove sheet"));
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> LayoutEditor::unlocked(const QVector<quint32> &pieces) const
{
    QVector<quint32> result;
    for (const quint32 id : pieces)
    {
        if (m_model->sheetOf(id) < 0 || !m_model->placement(id).locked)
        {
            result.append(id);
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::moveToTray(const QVector<quint32> &pieces)
{
    LayoutState state = m_model->state();
    bool moved = false;
    for (const quint32 id : unlocked(pieces))
    {
        for (LayoutSheet &sheet : state.sheets)
        {
            for (int i = sheet.placements.size() - 1; i >= 0; --i)
            {
                if (sheet.placements.at(i).pieceId == id)
                {
                    sheet.placements.removeAt(i);
                    state.unplaced.append(id);
                    moved = true;
                }
            }
        }
    }
    if (moved)
    {
        replace(state, tr("Move to tray"));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::moveToSheet(const QVector<quint32> &pieces, int sheet)
{
    QVector<quint32> moving = unlocked(pieces);
    for (int i = moving.size() - 1; i >= 0; --i)
    {
        if (m_model->sheetOf(moving.at(i)) == sheet)
        {
            moving.removeAt(i);
        }
    }
    const int count = m_model->sheets().size();
    if (moving.isEmpty() || sheet < 0 || sheet > count || count == 0)
    {
        return;
    }

    LayoutModel model = *m_model;
    if (sheet == count)
    {
        LayoutState state = model.state();
        state.sheets.append(LayoutSheet{state.sheets.last().size, {}});
        model.setState(state);
    }
    replace(layout_packer::arrange(model, moving, sheet, false), tr("Move to sheet"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::placeAt(quint32 piece, int sheet, const QPointF &center)
{
    if (!m_model->pieceIds().contains(piece) || unlocked({piece}).isEmpty() || sheet < 0
        || sheet >= m_model->sheets().size())
    {
        return;
    }

    LayoutPlacement placement;
    placement.pieceId = piece;
    if (m_model->sheetOf(piece) >= 0)
    {
        placement = m_model->placement(piece);
    }
    placement.center = center;

    LayoutState state = m_model->state();
    state.unplaced.removeAll(piece);
    for (LayoutSheet &current : state.sheets)
    {
        for (int i = current.placements.size() - 1; i >= 0; --i)
        {
            if (current.placements.at(i).pieceId == piece)
            {
                current.placements.removeAt(i);
            }
        }
    }
    state.sheets[sheet].placements.append(placement);
    replace(state, tr("Place piece"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::setLocked(const QVector<quint32> &pieces, bool locked)
{
    QVector<LayoutPlacement> placements;
    for (const quint32 id : pieces)
    {
        if (m_model->sheetOf(id) >= 0 && m_model->placement(id).locked != locked)
        {
            LayoutPlacement placement = m_model->placement(id);
            placement.locked = locked;
            placements.append(placement);
        }
    }
    change(placements, locked ? tr("Lock pieces") : tr("Unlock pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::arrangeUnlocked()
{
    const QVector<quint32> moving = unlocked(m_model->pieceIds());
    if (moving.isEmpty() || m_model->sheets().isEmpty())
    {
        return;
    }

    LayoutState state = layout_packer::arrange(*m_model, moving, -1, true);
    // Sheets that are no longer needed, but not those that were empty before.
    const QVector<LayoutSheet> before = m_model->sheets();
    while (state.sheets.size() > 1 && state.sheets.last().placements.isEmpty()
           && (state.sheets.size() > before.size() || !before.at(state.sheets.size() - 1).placements.isEmpty()))
    {
        state.sheets.removeLast();
    }
    replace(state, tr("Arrange unlocked pieces"));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::apply(const LayoutState &state)
{
    m_model->setState(state);
    syncScenes();
    emit changed();
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutEditor::syncScenes()
{
    const int count = m_model->sheets().size();
    while (m_scenes.size() > count)
    {
        // The change may come from an event of this very scene.
        m_scenes.takeLast()->deleteLater();
    }
    for (LayoutEditorScene *scene : std::as_const(m_scenes))
    {
        scene->sync();
    }
    while (m_scenes.size() < count)
    {
        m_scenes.append(new LayoutEditorScene(this, m_scenes.size()));
    }
}
