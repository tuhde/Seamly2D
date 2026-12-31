//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_editor.h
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

#ifndef LAYOUT_EDITOR_H
#define LAYOUT_EDITOR_H

#include <QGraphicsPathItem>
#include <QHash>
#include <QObject>
#include <QUndoStack>
#include <QVector>

#include "vmaingraphicsscene.h"
#include "../vlayout/layout_check.h"
#include "../vlayout/layout_model.h"

class LayoutEditor;

/// @brief Format of a piece dragged from the tray onto a sheet: its ID as text.
const char *const layoutPieceMimeType = "application/x-seamly2d-layout-piece";

/// @brief A piece that can be selected and dragged. Its outline is the hit area; the drawing is a child item.
class LayoutPieceItem : public QGraphicsPathItem
{
public:
    explicit LayoutPieceItem(const VLayoutPiece &piece);

    quint32 pieceId() const;
    void    setPiece(const VLayoutPiece &piece);
    /// @brief The bounds of the piece where the item is now, also while it is dragged.
    layout_check::Bounds bounds() const;
    /// @brief Marks the piece as off the sheet or in the way of another one.
    void    setProblems(bool offSheet, bool overlapping);
    bool    hasProblem() const;
    /// @brief A locked piece can be selected but not changed.
    void    setLocked(bool locked);
    bool    isLocked() const;

    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    Q_DISABLE_COPY(LayoutPieceItem)
    quint32        m_pieceId{0};
    QGraphicsItem *m_drawing{nullptr};
    QRectF         m_spacingRect{};
    bool           m_offSheet{false};
    bool           m_overlapping{false};
    bool           m_locked{false};
};

/// @brief The editor of one sheet.
class LayoutEditorScene : public VMainGraphicsScene
{
    Q_OBJECT
public:
    LayoutEditorScene(LayoutEditor *editor, int sheet);
    virtual ~LayoutEditorScene() override;

    LayoutPieceItem          *pieceItem(quint32 pieceId) const;
    QList<LayoutPieceItem *>  selectedPieces() const;
    /// @brief The selected pieces that are not locked.
    QList<LayoutPieceItem *>  movablePieces() const;
    QGraphicsItem            *rotationHandle() const;

    void moveSelected(const QPointF &offset);
    void rotateSelected(qreal degrees);
    void flipSelected();
    /// @brief Lines up the selected pieces: Qt::AlignLeft, AlignRight, AlignTop, AlignBottom, AlignHCenter or
    /// AlignVCenter.
    void alignSelected(Qt::Alignment alignment);
    /// @brief Gives at least three selected pieces equal space between them. The outer two stay.
    void distributeSelected(Qt::Orientation orientation);
    /// @brief Brings the items in line with the model.
    void sync();
    void updateRotationHandle();
    /// @brief Checks the sheet and marks the pieces that have a problem.
    void updateProblems();
    /// @brief False if a selected piece must not be flipped.
    bool canFlipSelected() const;

protected:
    virtual bool event(QEvent *event) override;
    virtual void keyPressEvent(QKeyEvent *event) override;
    virtual void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    virtual void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    virtual void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    virtual void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
    virtual void dragEnterEvent(QGraphicsSceneDragDropEvent *event) override;
    virtual void dragMoveEvent(QGraphicsSceneDragDropEvent *event) override;
    virtual void dropEvent(QGraphicsSceneDragDropEvent *event) override;

private:
    Q_DISABLE_COPY(LayoutEditorScene)
    LayoutEditor                      *m_editor;
    int                                m_sheet;
    QHash<quint32, LayoutPieceItem *>  m_items{};
    QGraphicsPathItem                 *m_handle{nullptr};
    QGraphicsRectItem                 *m_shadow{nullptr};
    QGraphicsRectItem                 *m_paper{nullptr};
    bool                               m_rotating{false};
    QPointF                            m_pivot{};
    qreal                              m_startAngle{0};
    qreal                              m_turn{0};

    bool    handlesKey(const QKeyEvent *event) const;
    QPointF selectionCenter() const;
    QVector<quint32> selectedIds() const;
    void    snapDraggedPieces(const QWidget *viewport);
};

/// @brief Owns the editor scenes and the undo stack of a layout. The stack is separate from the pattern's.
class LayoutEditor : public QObject
{
    Q_OBJECT
public:
    explicit LayoutEditor(LayoutModel *model, QObject *parent = nullptr);
    virtual ~LayoutEditor() override = default;

    int                sheetCount() const;
    LayoutEditorScene *scene(int sheet) const;
    QUndoStack        *undoStack();
    const LayoutModel &model() const;

    /// @brief The number of pieces that are off their sheet or in the way of another one.
    int problemCount() const;

    bool isSnapping() const;
    void setSnapping(bool snapping);
    /// @brief Restricts rotation to steps of 180 degrees. It is kept with the layout, not on the undo stack.
    void setKeepGrain(bool keep);

    /// @brief Applies new placements as one step that can be undone.
    void change(const QVector<LayoutPlacement> &placements, const QString &text);
    /// @brief Takes over a model whose shapes have changed, but not its set of pieces.
    void refresh();
    /// @brief Applies new sheets and a new tray as one step that can be undone.
    void replace(const LayoutState &state, const QString &text);

    /// @brief Adds an empty sheet of the size of the given one at the end.
    void addSheet(int likeSheet);
    /// @brief False for the only sheet and for one with locked pieces.
    bool canRemoveSheet(int sheet) const;
    /// @brief Removes a sheet. Its pieces go to the tray.
    void removeSheet(int sheet);
    void moveToTray(const QVector<quint32> &pieces);
    /// @brief Moves pieces to free room on a sheet. sheet == sheetCount() makes a new one.
    void moveToSheet(const QVector<quint32> &pieces, int sheet);
    /// @brief Puts a piece from the tray or another sheet at a point of a sheet.
    void placeAt(quint32 piece, int sheet, const QPointF &center);
    void setLocked(const QVector<quint32> &pieces, bool locked);
    /// @brief Puts all pieces that are not locked, also those in the tray, into the free room.
    void arrangeUnlocked();

signals:
    void changed();
    void optionsChanged();
    /// @brief Pieces were dragged out of the view. They have not moved.
    void droppedOutside(const QVector<quint32> &pieces, const QPoint &screenPos);

private:
    Q_DISABLE_COPY(LayoutEditor)
    friend class LayoutChange;

    LayoutModel                  *m_model;
    QUndoStack                    m_undoStack{};
    bool                          m_snapping{true};
    QVector<LayoutEditorScene *>  m_scenes{};

    void apply(const LayoutState &state);
    void syncScenes();
    QVector<quint32> unlocked(const QVector<quint32> &pieces) const;
};

#endif // LAYOUT_EDITOR_H
