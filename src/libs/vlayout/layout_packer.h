//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_packer.h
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

#ifndef LAYOUT_PACKER_H
#define LAYOUT_PACKER_H

#include <QVector>

#include "layout_model.h"

/// @brief Unlike the autoplacer, which grows one outline, this works around pieces that are already there. It
/// marks the taken room in a grid, so pieces can end up about a millimeter further apart than needed.
namespace layout_packer
{
/// @brief Takes the given pieces off their sheets or out of the tray and puts them into free room, largest first.
/// Pieces that are not listed stay.
/// @param onlySheet the sheet to use, or -1 for any, adding sheets of the size of the last one as needed.
/// @param rotate whether pieces may be turned by quarter turns (half turns if the model keeps the grain).
/// @return the new sheets and tray. A piece that fits nowhere goes to the tray, or with onlySheet stays at the
/// center it had, on that sheet.
LayoutState arrange(const LayoutModel &model, const QVector<quint32> &pieces, int onlySheet, bool rotate);
}

#endif // LAYOUT_PACKER_H
