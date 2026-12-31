//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_check.cpp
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

#include "layout_check.h"

#include <QLineF>
#include <QPair>
#include <QtMath>
#include <algorithm>

namespace
{
// Pieces that touch share an edge, which rounding can turn into a sliver. Both values are in scene pixels.
const qreal ignoredArea = 10.0;
const qreal edgeTolerance = 0.5;

// The stretches of the horizontal line at y that lie inside the polygon, by the winding rule.
QVector<QPair<qreal, qreal>> spans(const QPolygonF &polygon, qreal y)
{
    QVector<QPair<qreal, int>> crossings;
    for (int i = 0; i < polygon.size(); ++i)
    {
        const QPointF &a = polygon.at(i);
        const QPointF &b = polygon.at((i + 1) % polygon.size());
        if ((a.y() < y) != (b.y() < y))
        {
            const qreal x = a.x() + (b.x() - a.x()) * (y - a.y()) / (b.y() - a.y());
            crossings.append({x, b.y() > a.y() ? 1 : -1});
        }
    }
    std::sort(crossings.begin(), crossings.end());

    QVector<QPair<qreal, qreal>> result;
    int winding = 0;
    qreal start = 0;
    for (const QPair<qreal, int> &crossing : std::as_const(crossings))
    {
        if (winding == 0)
        {
            start = crossing.first;
        }
        winding += crossing.second;
        if (winding == 0)
        {
            result.append({start, crossing.first});
        }
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
// The area that two polygons have in common. QPainterPath::intersected() is not used, as it can return nothing when
// edges of the two lie on the same line, which is usual for pieces side by side.
qreal commonArea(const QPolygonF &first, const QPolygonF &second)
{
    const QRectF common = first.boundingRect().intersected(second.boundingRect());
    if (common.isEmpty())
    {
        return 0;
    }

    // Between two neighboring levels no edge starts, ends or crosses one of the other polygon, so the common width
    // changes linearly and its value halfway gives the area.
    QVector<qreal> levels{common.top(), common.bottom()};
    const auto addLevel = [&levels, &common](qreal y)
    {
        if (y > common.top() && y < common.bottom())
        {
            levels.append(y);
        }
    };
    for (const QPointF &point : first)
    {
        addLevel(point.y());
    }
    for (const QPointF &point : second)
    {
        addLevel(point.y());
    }
    for (int i = 0; i < first.size(); ++i)
    {
        const QLineF edge(first.at(i), first.at((i + 1) % first.size()));
        for (int j = 0; j < second.size(); ++j)
        {
            QPointF crossing;
            if (edge.intersects(QLineF(second.at(j), second.at((j + 1) % second.size())), &crossing)
                == QLineF::BoundedIntersection)
            {
                addLevel(crossing.y());
            }
        }
    }
    std::sort(levels.begin(), levels.end());

    qreal area = 0;
    for (int i = 1; i < levels.size(); ++i)
    {
        const qreal height = levels.at(i) - levels.at(i - 1);
        if (height <= 0)
        {
            continue;
        }
        const qreal y = levels.at(i - 1) + height / 2;
        const QVector<QPair<qreal, qreal>> secondSpans = spans(second, y);
        for (const QPair<qreal, qreal> &a : spans(first, y))
        {
            for (const QPair<qreal, qreal> &b : secondSpans)
            {
                area += height * qMax(0.0, qMin(a.second, b.second) - qMax(a.first, b.first));
            }
        }
    }
    return area;
}

//---------------------------------------------------------------------------------------------------------------------
void keepNearest(qreal candidate, qreal &best)
{
    if (qAbs(candidate) < qAbs(best))
    {
        best = candidate;
    }
}
}

//---------------------------------------------------------------------------------------------------------------------
QPolygonF layout_check::outline(const VLayoutPiece &piece)
{
    QVector<QPointF> points;
    if (piece.hasSeamAllowance() && !piece.hasSeamAllowanceBuiltIn())
    {
        points = piece.getSeamAllowancePoints();
    }
    if (points.isEmpty())
    {
        points = piece.getContourPoints();
    }
    return QPolygonF(points);
}

//---------------------------------------------------------------------------------------------------------------------
QPolygonF layout_check::spacingOutline(const VLayoutPiece &piece)
{
    const QVector<QPointF> points = piece.getLayoutAllowancePoints();
    return points.isEmpty() ? outline(piece) : QPolygonF(points);
}

//---------------------------------------------------------------------------------------------------------------------
layout_check::Problems layout_check::check(const QVector<VLayoutPiece> &pieces, const QSize &sheet)
{
    const QRectF sheetRect = QRectF(QPointF(0, 0), QSizeF(sheet))
                                 .adjusted(-edgeTolerance, -edgeTolerance, edgeTolerance, edgeTolerance);

    Problems problems;
    QVector<QPolygonF> spacings;
    for (const VLayoutPiece &piece : pieces)
    {
        if (!sheetRect.contains(outline(piece).boundingRect()))
        {
            problems.offSheet.insert(piece.getId());
        }
        spacings.append(spacingOutline(piece));
    }

    for (int i = 0; i < pieces.size(); ++i)
    {
        for (int j = i + 1; j < pieces.size(); ++j)
        {
            // The bounding rects are cheap to compare and rule out most pairs.
            if (spacings.at(i).boundingRect().intersects(spacings.at(j).boundingRect())
                && commonArea(spacings.at(i), spacings.at(j)) > ignoredArea)
            {
                problems.overlapping.insert(pieces.at(i).getId());
                problems.overlapping.insert(pieces.at(j).getId());
            }
        }
    }
    return problems;
}

//---------------------------------------------------------------------------------------------------------------------
layout_check::Usage layout_check::usage(const QVector<VLayoutPiece> &pieces)
{
    Usage result;
    for (const VLayoutPiece &piece : pieces)
    {
        const QPolygonF polygon = outline(piece);
        result.length = qMax(result.length, polygon.boundingRect().bottom());
        qreal twice = 0;
        for (int i = 0; i < polygon.size(); ++i)
        {
            const QPointF &a = polygon.at(i);
            const QPointF &b = polygon.at((i + 1) % polygon.size());
            twice += a.x() * b.y() - b.x() * a.y();
        }
        result.area += qAbs(twice) / 2;
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QPointF layout_check::snapOffset(const Bounds &moving, const QVector<Bounds> &others, const QSize &sheet,
                                 qreal threshold)
{
    const qreal none = threshold + 1;
    qreal x = none;
    qreal y = none;

    keepNearest(-moving.outline.left(), x);
    keepNearest(sheet.width() - moving.outline.right(), x);
    keepNearest(-moving.outline.top(), y);
    keepNearest(sheet.height() - moving.outline.bottom(), y);

    for (const Bounds &other : others)
    {
        if (!other.spacing.adjusted(-threshold, -threshold, threshold, threshold).intersects(moving.spacing))
        {
            continue; // Not a neighbor.
        }

        // Side by side, as close as the gap allows.
        keepNearest(other.spacing.right() - moving.spacing.left(), x);
        keepNearest(other.spacing.left() - moving.spacing.right(), x);
        keepNearest(other.spacing.bottom() - moving.spacing.top(), y);
        keepNearest(other.spacing.top() - moving.spacing.bottom(), y);
        // In line with each other.
        keepNearest(other.outline.left() - moving.outline.left(), x);
        keepNearest(other.outline.right() - moving.outline.right(), x);
        keepNearest(other.outline.top() - moving.outline.top(), y);
        keepNearest(other.outline.bottom() - moving.outline.bottom(), y);
    }

    return QPointF(qAbs(x) <= threshold ? x : 0, qAbs(y) <= threshold ? y : 0);
}
