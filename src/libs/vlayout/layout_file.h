//---------------------------------------------------------------------------------------------------------------------
//  @file   layout_file.h
//
//  @brief  Reads and writes the layout file that is kept next to a pattern.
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

#ifndef LAYOUT_FILE_H
#define LAYOUT_FILE_H

#include <QMarginsF>
#include <QSizeF>
#include <QString>
#include <QVector>

#include "layout_model.h"

/// @brief The content of a layout file. It holds no piece shapes, those always come from the pattern.
struct LayoutDocument
{
    QSizeF               paperSize{};
    QMarginsF            margins{};
    bool                 ignoreMargins{false};
    qreal                gap{0};
    bool                 autoCrop{false};
    bool                 unitePages{false};
    bool                 textAsPaths{false};
    bool                 keepGrain{false}; ///< Optional in the file.
    QVector<LayoutSheet> sheets{};
};

namespace layout_file
{
const int version = 1;

enum class Status { Ok, Missing, Damaged, Newer };

/// @brief The layout file of a pattern: same folder and base name.
QString pathFor(const QString &patternPath);

bool   write(const QString &path, const LayoutDocument &document, QString &error);
Status read(const QString &path, LayoutDocument &document);
}

#endif // LAYOUT_FILE_H
