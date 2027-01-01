/***************************************************************************
 **  @file   agent_work.cpp
 **
 **  @brief  What the shell panel and the terminal window give an agent alike.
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

#include "agent_work.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>

//---------------------------------------------------------------------------------------------------------------------
QString agentWorkFolder()
{
    // The name is older than the other agents; Claude Code remembers that it trusts this folder.
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                           + QStringLiteral("/claude-shell");
    QDir().mkpath(folder);
    return folder;
}

//---------------------------------------------------------------------------------------------------------------------
QString agentHint()
{
    return QCoreApplication::translate("Agent", "You were started by Seamly2D. The 'seamly2d' MCP server controls the "
                                                "pattern that is open in it; use its tools to read and change the "
                                                "pattern instead of editing files.");
}
