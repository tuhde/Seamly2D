/***************************************************************************
 **  @file   agent.h
 **
 **  @brief  The command line agents Seamly2D can start.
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

#ifndef AGENT_H
#define AGENT_H

#include <QList>
#include <QString>
#include <QStringList>

/// What Seamly2D hands to an agent it starts.
struct AgentContext
{
    QString mcp_config;    ///< `.mcp.json` content for this program's MCP server, with the token
    QString folder;        ///< private folder of this start, for files the agent reads
    QString hint;          ///< tells the agent to use the pattern tools
    QString hook_settings; ///< only for agents with sessions: the hooks that report the transcript
    QString resume_file;   ///< only for agents with sessions: transcript to continue, or empty
};

/// A program and its arguments, or why it cannot be started.
struct AgentCommand
{
    QString     program;
    QStringList arguments;
    QString     error;
};

/**
 * @brief The Agent class describes one command line AI agent: how to find it and how to start it against the MCP server
 * of this program.
 *
 * An implementation must not change the user's own configuration of the agent, and must not put the token into the
 * arguments (other users can see them): it writes what the agent needs into AgentContext::folder.
 */
class Agent
{
public:
    virtual ~Agent() = default;

    /// Stable identifier, saved in the settings.
    virtual QString id() const = 0;
    /// Product name, shown in the menu.
    virtual QString name() const = 0;
    /// Path of the program, or an empty string if it is not installed.
    virtual QString executable() const = 0;
    /// True when the shell panel can save its sessions with the pattern and resume them.
    virtual bool    supportsSessions() const { return false; }
    virtual AgentCommand command(const AgentContext &context) const = 0;
};

namespace agents
{
/// Every supported agent, in menu order.
QList<const Agent *> all();
/// The agent with this id, or the first one when there is none.
const Agent *byId(const QString &id);
/// Looks in PATH and then in ~/.local/bin, which GUI programs often do not have in PATH.
QString findExecutable(const QString &name);
} // namespace agents

#endif // AGENT_H
