/***************************************************************************
 **  @file   pattern_editor_files.h
 **
 **  @brief  Asking the user before an MCP tool reads or writes a file.
 **  @copyright
 **  This source code is part of the Seamly2D project, a pattern making
 **  program to create and model patterns of clothing.
 **  Copyright (C) 2017-2026 Seamly2D project
 **  <https://github.com/fashionfreedom/seamly2d> All Rights Reserved.
 **
 **  Seamly2D is free software: you can redistribute it and/or modify
 **  it under the terms of the GNU General Public License as published by
 **  the Free Software Foundation, either version 3 of the License, or
 **  (at your option) any later version.
 **
 **  Seamly2D is distributed in the hope that it will be useful,
 **  but WITHOUT ANY WARRANTY; without even the implied warranty of
 **  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 **  GNU General Public License for more details.
 **
 **  You should have received a copy of the GNU General Public License
 **  along with Seamly2D.  If not, see <http://www.gnu.org/licenses/>.
 **
 **************************************************************************/

#ifndef PATTERN_EDITOR_FILES_H
#define PATTERN_EDITOR_FILES_H

#include <QString>

class QWidget;

namespace mcp_files
{
/// Asks the user whether the tool may access `key` (a file path or folder). Remembered for the session when the
/// box is ticked. Returns true when allowed.
bool confirmFileAccess(QWidget *parent, const QString &title, const QString &text, const QString &key);
}

#endif // PATTERN_EDITOR_FILES_H
