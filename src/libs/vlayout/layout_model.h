//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_model.h
//
//  @brief  Editable description of a layout: which piece lies on which sheet, and how.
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

#ifndef LAYOUT_MODEL_H
#define LAYOUT_MODEL_H

#include <QHash>
#include <QList>
#include <QPointF>
#include <QSize>
#include <QVector>

#include "vlayoutpiece.h"

class QGraphicsItem;

/// @brief Where one piece lies. It is independent of the piece's shape, so it survives a change of the shape.
struct LayoutPlacement
{
    quint32 pieceId{0};
    QPointF center{};         ///< Center of the piece's bounding rect, in sheet coordinates.
    qreal   angle{0};         ///< Degrees, as used by QTransform::rotate(). Applied after mirroring.
    bool    mirrored{false};  ///< The piece is flipped left to right, before it is rotated.
    bool    locked{false};    ///< The piece stays where it is until it is unlocked.
};

struct LayoutSheet
{
    QSize                    size{};
    QVector<LayoutPlacement> placements{};
};

/// @brief What editing changes: where the pieces lie, and which lie nowhere.
struct LayoutState
{
    QVector<LayoutSheet> sheets{};
    QVector<quint32>     unplaced{};
};

class LayoutModel
{
public:
    LayoutModel() = default;

    /// @brief Builds a model from the result of the autoplacer.
    /// @param sheetSizes size of each sheet.
    /// @param arranged the placed pieces of each sheet.
    /// @param allPieces every piece that was to be placed. Those found on no sheet are listed as unplaced.
    static LayoutModel fromArrangement(const QVector<QSize> &sheetSizes,
                                       const QVector<QVector<VLayoutPiece>> &arranged,
                                       const QVector<VLayoutPiece> &allPieces);

    /// @brief Builds a model from saved sheets. Pieces are matched by ID: saved pieces that are no longer in
    /// allPieces are dropped, as are sheets this leaves empty, and pieces that were not saved are listed as unplaced.
    static LayoutModel fromSaved(const QVector<LayoutSheet> &sheets, const QVector<VLayoutPiece> &allPieces,
                                 qreal gap);

    /// @brief Takes over the current shapes of the pieces after the pattern has changed. Placements are kept by ID,
    /// deleted pieces are dropped and new ones are listed as unplaced.
    /// @return true if pieces were added or removed.
    bool updatePieces(const QVector<VLayoutPiece> &allPieces, qreal gap);

    static LayoutPlacement placementOf(const VLayoutPiece &piece);
    static VLayoutPiece    applyPlacement(const VLayoutPiece &piece, const LayoutPlacement &placement);

    static LayoutPlacement translated(LayoutPlacement placement, const QPointF &offset);
    /// @brief The placement after turning the piece around a point of the sheet, as QTransform::rotate() does.
    static LayoutPlacement rotated(LayoutPlacement placement, qreal degrees, const QPointF &pivot);
    /// @brief The placement after flipping the piece left to right around the vertical line x = axisX.
    static LayoutPlacement flipped(LayoutPlacement placement, qreal axisX);

    void clear();

    LayoutState state() const;
    void        setState(const LayoutState &state);
    /// @brief The shape of a piece, without any placement.
    VLayoutPiece     piece(quint32 pieceId) const;
    QVector<quint32> pieceIds() const;
    /// @brief The sheet a piece lies on, or -1.
    int              sheetOf(quint32 pieceId) const;

    /// @brief Whether pieces may only be turned by 180 degrees, so that their grain keeps its direction.
    bool keepsGrain() const;
    void setKeepGrain(bool keep);

    /// @brief The placement of a piece that lies on a sheet.
    LayoutPlacement placement(quint32 pieceId) const;
    /// @brief Changes where a piece lies on its sheet.
    void            setPlacement(const LayoutPlacement &placement);
    VLayoutPiece    placedPiece(quint32 pieceId) const;

    QVector<LayoutSheet> sheets() const;
    QVector<quint32>     unplacedPieces() const;

    /// @brief The placed pieces of each sheet, as used for export.
    QVector<QVector<VLayoutPiece>> pieces() const;

    Q_REQUIRED_RESULT QList<QGraphicsItem *>        paperItems(bool autoCrop, bool textAsPaths) const;
    Q_REQUIRED_RESULT QList<QList<QGraphicsItem *>> pieceItems(bool textAsPaths) const;

private:
    QVector<LayoutSheet>         m_sheets{};
    QVector<quint32>             m_unplaced{};
    QHash<quint32, VLayoutPiece> m_pieces{};   ///< The pieces without any placement applied, by ID.
    bool                         m_keepGrain{false};
    bool                         m_edited{false}; ///< True once a placement has been changed.
};

#endif // LAYOUT_MODEL_H
