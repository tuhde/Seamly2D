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

    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    Q_DISABLE_COPY(LayoutPieceItem)
    quint32        m_pieceId{0};
    QGraphicsItem *m_drawing{nullptr};
    QRectF         m_spacingRect{};
    bool           m_offSheet{false};
    bool           m_overlapping{false};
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
    QGraphicsItem            *rotationHandle() const;

    void moveSelected(const QPointF &offset);
    void rotateSelected(qreal degrees);
    void flipSelected();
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

private:
    Q_DISABLE_COPY(LayoutEditorScene)
    LayoutEditor                      *m_editor;
    int                                m_sheet;
    QHash<quint32, LayoutPieceItem *>  m_items{};
    QGraphicsPathItem                 *m_handle{nullptr};
    bool                               m_rotating{false};
    QPointF                            m_pivot{};
    qreal                              m_startAngle{0};
    qreal                              m_turn{0};

    bool    handlesKey(const QKeyEvent *event) const;
    QPointF selectionCenter() const;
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

signals:
    void changed();
    void optionsChanged();

private:
    Q_DISABLE_COPY(LayoutEditor)
    friend class LayoutChange;

    LayoutModel                  *m_model;
    QUndoStack                    m_undoStack{};
    bool                          m_snapping{true};
    QVector<LayoutEditorScene *>  m_scenes{};

    void apply(const QVector<LayoutPlacement> &placements);
};

#endif // LAYOUT_EDITOR_H
