//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_model.cpp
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

#include "layout_model.h"

#include <QGraphicsItem>
#include <QGraphicsRectItem>
#include <QSet>
#include <QTransform>
#include <QtMath>
#include <algorithm>
#include <cmath>

#include "layout_check.h"
#include "vlayoutpaper.h"

namespace
{
//---------------------------------------------------------------------------------------------------------------------
VLayoutPiece withoutPlacement(VLayoutPiece piece)
{
    piece.setTransform(QTransform());
    piece.setMirror(false);
    return piece;
}

//---------------------------------------------------------------------------------------------------------------------
QPointF localCenter(const VLayoutPiece &piece)
{
    return withoutPlacement(piece).pieceBoundingRect().center();
}

//---------------------------------------------------------------------------------------------------------------------
VLayoutPaper toPaper(const LayoutSheet &sheet, const QVector<VLayoutPiece> &pieces)
{
    VLayoutPaper paper(sheet.size.height(), sheet.size.width());
    paper.setPieces(pieces);
    return paper;
}
}

//---------------------------------------------------------------------------------------------------------------------
LayoutModel LayoutModel::fromArrangement(const QVector<QSize> &sheetSizes,
                                         const QVector<QVector<VLayoutPiece>> &arranged,
                                         const QVector<VLayoutPiece> &allPieces)
{
    Q_ASSERT(sheetSizes.size() == arranged.size());

    LayoutModel model;
    QSet<quint32> placed;

    for (int i = 0; i < arranged.size(); ++i)
    {
        LayoutSheet sheet;
        sheet.size = sheetSizes.at(i);

        for (const VLayoutPiece &piece : arranged.at(i))
        {
            Q_ASSERT(!placed.contains(piece.getId()));
            placed.insert(piece.getId());
            sheet.placements.append(placementOf(piece));
            // Keep the arranged piece: the autoplacer has added the layout gap outline to it.
            model.m_pieces.insert(piece.getId(), withoutPlacement(piece));
        }

        model.m_sheets.append(sheet);
    }

    for (const VLayoutPiece &piece : allPieces)
    {
        if (!placed.contains(piece.getId()))
        {
            model.m_unplaced.append(piece.getId());
            model.m_pieces.insert(piece.getId(), withoutPlacement(piece));
        }
    }

    return model;
}

LayoutModel LayoutModel::fromSaved(const QVector<LayoutSheet> &sheets, const QVector<VLayoutPiece> &allPieces,
                                   qreal gap)
{
    LayoutModel model;
    model.updatePieces(allPieces, gap);
    model.m_edited = true;
    model.m_unplaced.clear();

    QSet<quint32> placed;
    for (const LayoutSheet &saved : sheets)
    {
        LayoutSheet sheet;
        sheet.size = saved.size;
        for (const LayoutPlacement &placement : saved.placements)
        {
            if (model.m_pieces.contains(placement.pieceId))
            {
                sheet.placements.append(placement);
                placed.insert(placement.pieceId);
            }
        }
        // A sheet that was saved empty was added on purpose.
        if (!sheet.placements.isEmpty() || saved.placements.isEmpty())
        {
            model.m_sheets.append(sheet);
        }
    }
    if (model.m_sheets.isEmpty() && !sheets.isEmpty())
    {
        model.m_sheets.append(LayoutSheet{sheets.first().size, {}});
    }

    for (const VLayoutPiece &piece : allPieces)
    {
        if (!placed.contains(piece.getId()))
        {
            model.m_unplaced.append(piece.getId());
        }
    }

    return model;
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutModel::updatePieces(const QVector<VLayoutPiece> &allPieces, qreal gap)
{
    QHash<quint32, VLayoutPiece> shapes;
    QVector<quint32> added;
    for (VLayoutPiece piece : allPieces)
    {
        // As the autoplacer does.
        piece.setLayoutGap(gap);
        piece.SetLayoutAllowancePoints();
        const quint32 id = piece.getId();
        piece = withoutPlacement(piece);
        if (!m_pieces.contains(id))
        {
            added.append(id);
        }
        else if (layout_check::outline(m_pieces.value(id)) != layout_check::outline(piece))
        {
            m_edited = true; // An automatic crop no longer fits.
        }
        shapes.insert(id, piece);
    }

    const bool removed = shapes.size() - added.size() != m_pieces.size();
    m_pieces = shapes;
    for (LayoutSheet &sheet : m_sheets)
    {
        for (int i = sheet.placements.size() - 1; i >= 0; --i)
        {
            if (!m_pieces.contains(sheet.placements.at(i).pieceId))
            {
                sheet.placements.removeAt(i);
            }
        }
    }
    for (int i = m_unplaced.size() - 1; i >= 0; --i)
    {
        if (!m_pieces.contains(m_unplaced.at(i)))
        {
            m_unplaced.removeAt(i);
        }
    }
    m_unplaced.append(added);

    return removed || !added.isEmpty();
}

//---------------------------------------------------------------------------------------------------------------------
LayoutPlacement LayoutModel::placementOf(const VLayoutPiece &piece)
{
    const QTransform transform = piece.getTransform();

    LayoutPlacement placement;
    placement.pieceId  = piece.getId();
    placement.center   = transform.map(localCenter(piece));
    placement.mirrored = piece.isMirror();
    // The transform is a rotation, preceded by a flip of the x axis if the piece is mirrored.
    placement.angle    = placement.mirrored ? qRadiansToDegrees(qAtan2(-transform.m21(), transform.m22()))
                                            : qRadiansToDegrees(qAtan2(transform.m12(), transform.m11()));
    return placement;
}

//---------------------------------------------------------------------------------------------------------------------
VLayoutPiece LayoutModel::applyPlacement(const VLayoutPiece &piece, const LayoutPlacement &placement)
{
    const QPointF center = localCenter(piece);

    // QTransform applies the last of these operations to a point first.
    QTransform transform;
    transform.translate(placement.center.x(), placement.center.y());
    transform.rotate(placement.angle);
    if (placement.mirrored)
    {
        transform.scale(-1, 1);
    }
    transform.translate(-center.x(), -center.y());

    VLayoutPiece placedPiece = piece;
    placedPiece.setTransform(transform);
    placedPiece.setMirror(placement.mirrored);
    return placedPiece;
}

//---------------------------------------------------------------------------------------------------------------------
LayoutPlacement LayoutModel::translated(LayoutPlacement placement, const QPointF &offset)
{
    placement.center += offset;
    return placement;
}

//---------------------------------------------------------------------------------------------------------------------
LayoutPlacement LayoutModel::rotated(LayoutPlacement placement, qreal degrees, const QPointF &pivot)
{
    QTransform rotation;
    rotation.rotate(degrees);
    placement.center = rotation.map(placement.center - pivot) + pivot;
    placement.angle  = std::remainder(placement.angle + degrees, 360.0);
    return placement;
}

//---------------------------------------------------------------------------------------------------------------------
LayoutPlacement LayoutModel::flipped(LayoutPlacement placement, qreal axisX)
{
    placement.center.setX(2 * axisX - placement.center.x());
    placement.angle    = -placement.angle;
    placement.mirrored = !placement.mirrored;
    return placement;
}

//---------------------------------------------------------------------------------------------------------------------
LayoutPlacement LayoutModel::placement(quint32 pieceId) const
{
    for (const LayoutSheet &sheet : m_sheets)
    {
        for (const LayoutPlacement &placement : sheet.placements)
        {
            if (placement.pieceId == pieceId)
            {
                return placement;
            }
        }
    }

    Q_ASSERT_X(false, Q_FUNC_INFO, "The piece is on no sheet.");
    return LayoutPlacement();
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutModel::setPlacement(const LayoutPlacement &placement)
{
    for (LayoutSheet &sheet : m_sheets)
    {
        for (LayoutPlacement &current : sheet.placements)
        {
            if (current.pieceId == placement.pieceId)
            {
                current = placement;
                m_edited = true;
                return;
            }
        }
    }

    Q_ASSERT_X(false, Q_FUNC_INFO, "The piece is on no sheet.");
}

//---------------------------------------------------------------------------------------------------------------------
VLayoutPiece LayoutModel::placedPiece(quint32 pieceId) const
{
    return applyPlacement(m_pieces.value(pieceId), placement(pieceId));
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutModel::clear()
{
    m_edited = false;
    m_keepGrain = false;
    m_sheets.clear();
    m_unplaced.clear();
    m_pieces.clear();
}

//---------------------------------------------------------------------------------------------------------------------
LayoutState LayoutModel::state() const
{
    return {m_sheets, m_unplaced};
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutModel::setState(const LayoutState &state)
{
    m_sheets = state.sheets;
    m_unplaced = state.unplaced;
    m_edited = true;
}

//---------------------------------------------------------------------------------------------------------------------
VLayoutPiece LayoutModel::piece(quint32 pieceId) const
{
    return m_pieces.value(pieceId);
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> LayoutModel::pieceIds() const
{
    QVector<quint32> ids = m_pieces.keys().toVector();
    std::sort(ids.begin(), ids.end());
    return ids;
}

//---------------------------------------------------------------------------------------------------------------------
int LayoutModel::sheetOf(quint32 pieceId) const
{
    for (int i = 0; i < m_sheets.size(); ++i)
    {
        for (const LayoutPlacement &placement : m_sheets.at(i).placements)
        {
            if (placement.pieceId == pieceId)
            {
                return i;
            }
        }
    }
    return -1;
}

//---------------------------------------------------------------------------------------------------------------------
bool LayoutModel::keepsGrain() const
{
    return m_keepGrain;
}

//---------------------------------------------------------------------------------------------------------------------
void LayoutModel::setKeepGrain(bool keep)
{
    m_keepGrain = keep;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<LayoutSheet> LayoutModel::sheets() const
{
    return m_sheets;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<quint32> LayoutModel::unplacedPieces() const
{
    return m_unplaced;
}

//---------------------------------------------------------------------------------------------------------------------
QVector<QVector<VLayoutPiece>> LayoutModel::pieces() const
{
    QVector<QVector<VLayoutPiece>> result;
    for (const LayoutSheet &sheet : m_sheets)
    {
        QVector<VLayoutPiece> sheetPieces;
        for (const LayoutPlacement &placement : sheet.placements)
        {
            sheetPieces.append(applyPlacement(m_pieces.value(placement.pieceId), placement));
        }
        result.append(sheetPieces);
    }
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
QList<QGraphicsItem *> LayoutModel::paperItems(bool autoCrop, bool textAsPaths) const
{
    const QVector<QVector<VLayoutPiece>> placed = pieces();

    QList<QGraphicsItem *> items;
    for (int i = 0; i < m_sheets.size(); ++i)
    {
        QGraphicsRectItem *paper = toPaper(m_sheets.at(i), placed.at(i))
                                       .getPaperItem(autoCrop && !placed.at(i).isEmpty(), textAsPaths);
        if (autoCrop && m_edited && !placed.at(i).isEmpty())
        {
            // The autoplacer starts at the top of the sheet, so it crops to the height of the pieces. A piece that
            // has been moved down needs the sheet to reach its lower edge instead.
            qreal bottom = 0;
            for (const VLayoutPiece &piece : placed.at(i))
            {
                bottom = qMax(bottom, piece.pieceBoundingRect().bottom());
            }
            QRectF rect = paper->rect();
            rect.setHeight(qMin(static_cast<qreal>(m_sheets.at(i).size.height()), std::ceil(bottom)));
            paper->setRect(rect);
        }
        items.append(paper);
    }
    return items;
}

//---------------------------------------------------------------------------------------------------------------------
QList<QList<QGraphicsItem *>> LayoutModel::pieceItems(bool textAsPaths) const
{
    const QVector<QVector<VLayoutPiece>> placed = pieces();

    QList<QList<QGraphicsItem *>> items;
    for (int i = 0; i < m_sheets.size(); ++i)
    {
        items.append(toPaper(m_sheets.at(i), placed.at(i)).getPieceItems(textAsPaths));
    }
    return items;
}
