/***************************************************************************
 **  @file   claude_extras.h
 **
 **  @brief  Dock panel with the MCP configuration and a log of what Claude does.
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

#ifndef CLAUDE_EXTRAS_H
#define CLAUDE_EXTRAS_H

#include <QObject>
#include <QList>
#include <QString>
#include <QTemporaryDir>
#include <memory>
#include <vector>

class Agent;
class AgentShellPanel;
class McpIntegration;
class QAction;
class QLabel;
class QMainWindow;
class QMenu;

/// @brief The ClaudeExtras class adds the Claude-specific user interface to a window that has an McpIntegration:
/// the "MCP Config and Log" dock, one View menu entry per command line agent (shell dock or
/// terminal window) and a status text. It uses only the public
/// interface of the main window and of McpIntegration.
class ClaudeExtras : public QObject
{
    Q_OBJECT
public:
    ClaudeExtras(QMainWindow *window, McpIntegration *mcp);

    /// `claude mcp add ...` command line that configures Claude Code for the running server.
    static QString claudeCodeCommand(const McpIntegration *mcp);
    /// Short text: the active client, or when the last one was seen.
    static QString clientText(const McpIntegration *mcp);

private:
    void addPanels();
    void addAgentEntries(QMenu *view_menu, QAction *after);
    void updateAgentEntries();
    void openAgent(const Agent *agent);
    void openInTerminal(const Agent *agent);
    void updateStatus();

    QMainWindow    *m_window;
    McpIntegration *m_mcp;
    QLabel         *m_status;
    AgentShellPanel *m_shell = nullptr;   ///< only with QTermWidget
    QAction         *m_in_terminal = nullptr;
    QList<QAction *> m_agent_actions;
    std::vector<std::unique_ptr<QTemporaryDir>> m_folders; ///< configuration of the agents in terminal windows
};

#endif // CLAUDE_EXTRAS_H
