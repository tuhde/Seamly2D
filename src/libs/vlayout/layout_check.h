//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_check.h
//
//  @brief  Which pieces of a layout sheet are in the way of each other, and where a dragged piece snaps to.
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

#ifndef LAYOUT_CHECK_H
#define LAYOUT_CHECK_H

#include <QPolygonF>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QVector>

#include "vlayoutpiece.h"

namespace layout_check
{
/// @brief The cutting line of a placed piece. It has to stay on the sheet.
QPolygonF outline(const VLayoutPiece &piece);

/// @brief The outline enlarged by the layout gap. Those of two pieces must not overlap, as in the autoplacer.
/// Without a gap it is the outline itself.
QPolygonF spacingOutline(const VLayoutPiece &piece);

struct Problems
{
    QSet<quint32> offSheet{};    ///< Pieces that reach over an edge of the sheet.
    QSet<quint32> overlapping{}; ///< Pieces that overlap another one, or are closer to it than the gap allows.

    QSet<quint32> pieces() const { return offSheet + overlapping; }
};

/// @brief Checks the placed pieces of one sheet.
Problems check(const QVector<VLayoutPiece> &pieces, const QSize &sheet);

struct Usage
{
    qreal length{0}; ///< From the top of the sheet to the lowest point of a piece.
    qreal area{0};   ///< Area inside the cutting lines of the pieces.
};

/// @brief How much of one sheet is used.
Usage usage(const QVector<VLayoutPiece> &pieces);

/// @brief The bounding rects of the two outlines of a piece.
struct Bounds
{
    QRectF outline{};
    QRectF spacing{};
};

/// @brief How far to move a dragged rect so that it meets an edge of the sheet or a neighboring piece.
/// Each axis snaps on its own, and only over distances up to threshold.
QPointF snapOffset(const Bounds &moving, const QVector<Bounds> &others, const QSize &sheet, qreal threshold);
}

#endif // LAYOUT_CHECK_H
