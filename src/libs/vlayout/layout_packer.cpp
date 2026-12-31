//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_packer.cpp
//
//  @brief  Places pieces in the free room of layout sheets, leaving the other pieces where they are.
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

#include "layout_packer.h"

#include <QPair>
#include <QSet>
#include <QtMath>
#include <algorithm>

#include "layout_check.h"

namespace
{
const qreal cell = 4.0;     // Size of a grid cell in scene pixels, about 1 mm.
const qreal rounding = 1e-6;

using Span = QPair<int, int>; // First cell and the one after the last.

//---------------------------------------------------------------------------------------------------------------------
// The cells a polygon covers or touches, one list of spans per row of cells, starting at row firstRow.
struct Mask
{
    int                    firstRow{0};
    QVector<QVector<Span>> rows{};
};

//---------------------------------------------------------------------------------------------------------------------
Mask rasterize(const QPolygonF &polygon)
{
    const QRectF rect = polygon.boundingRect();
    Mask mask;
    mask.firstRow = qFloor(rect.top() / cell + rounding);
    const int count = qMax(1, qCeil(rect.bottom() / cell - rounding) - mask.firstRow);
    QVector<QVector<QPair<qreal, qreal>>> covered(count);
    QVector<QVector<QPair<qreal, int>>> crossings(count); // Of the middle line of each row.

    for (int i = 0; i < polygon.size(); ++i)
    {
        const QPointF a = polygon.at(i);
        const QPointF b = polygon.at((i + 1) % polygon.size());
        const qreal top = qMin(a.y(), b.y());
        const qreal bottom = qMax(a.y(), b.y());
        const int first = qMax(0, qFloor(top / cell + rounding) - mask.firstRow);
        const int last = qMin(count - 1, qCeil(bottom / cell - rounding) - 1 - mask.firstRow);

        for (int row = first; row <= last; ++row)
        {
            // The part of the edge inside the row.
            qreal from = a.x();
            qreal to = b.x();
            if (!qFuzzyCompare(1 + a.y(), 1 + b.y()))
            {
                const qreal y0 = qBound(top, (mask.firstRow + row) * cell, bottom);
                const qreal y1 = qBound(top, (mask.firstRow + row + 1) * cell, bottom);
                from = a.x() + (b.x() - a.x()) * (y0 - a.y()) / (b.y() - a.y());
                to = a.x() + (b.x() - a.x()) * (y1 - a.y()) / (b.y() - a.y());
            }
            covered[row].append({qMin(from, to), qMax(from, to)});

            const qreal middle = (mask.firstRow + row + 0.5) * cell;
            if ((a.y() < middle) != (b.y() < middle))
            {
                crossings[row].append({a.x() + (b.x() - a.x()) * (middle - a.y()) / (b.y() - a.y()),
                                       b.y() > a.y() ? 1 : -1});
            }
        }
    }

    mask.rows.resize(count);
    for (int row = 0; row < count; ++row)
    {
        std::sort(crossings[row].begin(), crossings[row].end());
        int winding = 0;
        qreal start = 0;
        for (const QPair<qreal, int> &crossing : std::as_const(crossings[row]))
        {
            if (winding == 0)
            {
                start = crossing.first;
            }
            winding += crossing.second;
            if (winding == 0)
            {
                covered[row].append({start, crossing.first});
            }
        }

        std::sort(covered[row].begin(), covered[row].end());
        for (const QPair<qreal, qreal> &span : std::as_const(covered[row]))
        {
            const int from = qFloor(span.first / cell + rounding);
            const int to = qCeil(span.second / cell - rounding);
            if (to <= from)
            {
                continue;
            }
            QVector<Span> &spans = mask.rows[row];
            if (!spans.isEmpty() && from <= spans.last().second)
            {
                spans.last().second = qMax(spans.last().second, to);
            }
            else
            {
                spans.append({from, to});
            }
        }
    }
    return mask;
}

//---------------------------------------------------------------------------------------------------------------------
// The taken cells of a sheet. A margin around it holds the gap outlines that reach over its edges.
class Grid
{
public:
    Grid(const QSize &sheet, int margin)
        : m_size(sheet)
        , m_margin(margin)
        , m_width(qCeil(sheet.width() / cell) + 2 * margin)
        , m_height(qCeil(sheet.height() / cell) + 2 * margin)
        , m_taken(m_width * m_height, -1)
    {}

    void occupy(const VLayoutPiece &placed)
    {
        const Mask mask = rasterize(layout_check::spacingOutline(placed));
        for (int i = 0; i < mask.rows.size(); ++i)
        {
            const int row = mask.firstRow + i + m_margin;
            if (row < 0 || row >= m_height)
            {
                continue;
            }
            int *cells = m_taken.data() + row * m_width;
            for (const Span &span : mask.rows.at(i))
            {
                for (int x = qMax(0, span.first + m_margin); x < qMin(m_width, span.second + m_margin); ++x)
                {
                    cells[x] = x;
                }
            }
            // Each cell holds the column of the last taken one up to it.
            for (int x = 1; x < m_width; ++x)
            {
                cells[x] = qMax(cells[x], cells[x - 1]);
            }
        }
    }

    // The topmost, then leftmost free position of a piece that is turned as wanted and whose gap outline starts
    // at the origin. The result is where that origin goes.
    bool find(const Mask &mask, const QRectF &outline, QPointF &position) const
    {
        const int firstX = qCeil(-outline.left() / cell - rounding);
        const int lastX = qFloor((m_size.width() - outline.right()) / cell + rounding);
        const int firstY = qCeil(-outline.top() / cell - rounding);
        const int lastY = qFloor((m_size.height() - outline.bottom()) / cell + rounding);

        for (int y = firstY; y <= lastY; ++y)
        {
            int x = firstX;
            while (x <= lastX)
            {
                const int next = blockedUntil(mask, x, y);
                if (next == x)
                {
                    position = QPointF(x * cell, y * cell);
                    return true;
                }
                x = next;
            }
        }
        return false;
    }

private:
    QSize        m_size;
    int          m_margin;
    int          m_width;
    int          m_height;
    QVector<int> m_taken;

    // x if the mask fits there, else the next column worth a try.
    int blockedUntil(const Mask &mask, int x, int y) const
    {
        for (int i = 0; i < mask.rows.size(); ++i)
        {
            const int row = y + mask.firstRow + i + m_margin;
            if (row < 0 || row >= m_height)
            {
                continue;
            }
            for (const Span &span : mask.rows.at(i))
            {
                const int from = qMax(0, x + span.first + m_margin);
                const int to = qMin(m_width, x + span.second + m_margin);
                if (to > from)
                {
                    const int taken = m_taken.at(row * m_width + to - 1);
                    if (taken >= from)
                    {
                        return taken - span.first - m_margin + 1;
                    }
                }
            }
        }
        return x;
    }
};

//---------------------------------------------------------------------------------------------------------------------
// A way of turning a piece, ready to be tried on the sheets.
struct Turn
{
    LayoutPlacement placement{};
    Mask            mask{};
    QRectF          outline{};   // Relative to the upper left corner of the gap outline.
    QPointF         toCenter{};  // From that corner to the center of the placement.
    qreal           height{0};
};
}

//---------------------------------------------------------------------------------------------------------------------
LayoutState layout_packer::arrange(const LayoutModel &model, const QVector<quint32> &pieces, int onlySheet,
                                   bool rotate)
{
    LayoutState state = model.state();
    const QSet<quint32> moving(pieces.begin(), pieces.end());

    QHash<quint32, LayoutPlacement> previous;
    for (LayoutSheet &sheet : state.sheets)
    {
        for (int i = sheet.placements.size() - 1; i >= 0; --i)
        {
            const LayoutPlacement placement = sheet.placements.at(i);
            if (moving.contains(placement.pieceId))
            {
                previous.insert(placement.pieceId, placement);
                sheet.placements.removeAt(i);
            }
        }
    }
    for (const quint32 id : pieces)
    {
        state.unplaced.removeAll(id);
    }

    // The margin has to hold how far a gap outline reaches beyond its piece.
    qreal overhang = 0;
    QHash<quint32, qreal> areas;
    const QVector<quint32> all = model.pieceIds();
    for (const quint32 id : all)
    {
        const VLayoutPiece piece = model.piece(id);
        const QRectF outline = layout_check::outline(piece).boundingRect();
        const QRectF spacing = layout_check::spacingOutline(piece).boundingRect();
        overhang = qMax(overhang, qMax(spacing.width() - outline.width(), spacing.height() - outline.height()));
        areas.insert(id, outline.width() * outline.height());
    }
    const int margin = qCeil(overhang / cell) + 2;

    QVector<Grid> grids;
    const auto addGrid = [&grids, &state, &model, margin](int sheet)
    {
        Grid grid(state.sheets.at(sheet).size, margin);
        for (const LayoutPlacement &placement : std::as_const(state.sheets[sheet].placements))
        {
            grid.occupy(LayoutModel::applyPlacement(model.piece(placement.pieceId), placement));
        }
        grids.append(grid);
    };
    for (int i = 0; i < state.sheets.size(); ++i)
    {
        addGrid(i);
    }

    QVector<quint32> order = pieces;
    std::stable_sort(order.begin(), order.end(), [&areas](quint32 a, quint32 b) { return areas[a] > areas[b]; });

    for (const quint32 id : std::as_const(order))
    {
        const VLayoutPiece shape = model.piece(id);
        LayoutPlacement base = previous.value(id);
        base.pieceId = id;

        QVector<qreal> angles{0};
        if (rotate)
        {
            angles = model.keepsGrain() ? QVector<qreal>{0, 180} : QVector<qreal>{0, 90, 180, 270};
        }

        QVector<Turn> turns;
        for (const qreal angle : std::as_const(angles))
        {
            Turn turn;
            turn.placement = LayoutModel::rotated(base, angle, base.center);
            turn.placement.center = QPointF(0, 0);
            const VLayoutPiece turned = LayoutModel::applyPlacement(shape, turn.placement);
            const QPolygonF spacing = layout_check::spacingOutline(turned);
            const QPointF corner = spacing.boundingRect().topLeft();
            turn.mask = rasterize(spacing.translated(-corner));
            turn.outline = layout_check::outline(turned).boundingRect().translated(-corner);
            turn.toCenter = -corner;
            turn.height = spacing.boundingRect().height();
            turns.append(turn);
        }

        // Takes the turn that ends highest up, so the used length stays short.
        const auto tryOn = [&turns, &grids, &state, &shape](int sheet)
        {
            qreal best = 0;
            LayoutPlacement chosen;
            bool found = false;
            for (const Turn &turn : std::as_const(turns))
            {
                QPointF position;
                if (grids.at(sheet).find(turn.mask, turn.outline, position)
                    && (!found || position.y() + turn.height < best))
                {
                    found = true;
                    best = position.y() + turn.height;
                    chosen = turn.placement;
                    chosen.center = position + turn.toCenter;
                }
            }
            if (found)
            {
                state.sheets[sheet].placements.append(chosen);
                grids[sheet].occupy(LayoutModel::applyPlacement(shape, chosen));
            }
            return found;
        };

        bool placed = false;
        if (onlySheet >= 0)
        {
            placed = tryOn(onlySheet);
            if (!placed)
            {
                if (!previous.contains(id))
                {
                    base.center = QRectF(QPointF(0, 0), QSizeF(state.sheets.at(onlySheet).size)).center();
                }
                state.sheets[onlySheet].placements.append(base);
                grids[onlySheet].occupy(LayoutModel::applyPlacement(shape, base));
                placed = true;
            }
        }
        else
        {
            for (int sheet = 0; !placed && sheet < state.sheets.size(); ++sheet)
            {
                placed = tryOn(sheet);
            }
            if (!placed && !state.sheets.isEmpty())
            {
                LayoutSheet sheet;
                sheet.size = state.sheets.last().size;
                state.sheets.append(sheet);
                addGrid(state.sheets.size() - 1);
                placed = tryOn(state.sheets.size() - 1);
                if (!placed)
                {
                    state.sheets.removeLast();
                    grids.removeLast();
                }
            }
        }
        if (!placed)
        {
            state.unplaced.append(id);
        }
    }

    return state;
}
