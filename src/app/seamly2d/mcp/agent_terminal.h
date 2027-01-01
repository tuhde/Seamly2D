/***************************************************************************
 **  @file   agent_terminal.h
 **
 **  @brief  Starts an agent in a terminal window of the desktop.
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

#ifndef AGENT_TERMINAL_H
#define AGENT_TERMINAL_H

#include <QString>
#include <QStringList>

#include "agent.h"

namespace agent_terminal
{
/// The terminal program to use on Linux: $TERMINAL, then the one of the desktop (`XDG_CURRENT_DESKTOP`), then
/// whatever is installed. An empty string when there is none.
QString findTerminal();

/// The names findTerminal() tries for a desktop, best first (without $TERMINAL).
QStringList candidates(const QString &desktop);

/// How `terminal` is told to run `command` in `folder`.
AgentCommand wrap(const QString &terminal, const AgentCommand &command, const QString &folder);

/// Runs `command` in a new terminal window. The window stays open independently of this program.
bool start(const AgentCommand &command, const QString &folder, QString &error);
} // namespace agent_terminal

#endif // AGENT_TERMINAL_H
