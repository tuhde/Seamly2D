/***************************************************************************
 **  @file   claude_extras.cpp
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

#include "claude_extras.h"

#include <QAction>
#include <QDateTime>
#include <QDockWidget>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QStatusBar>

#include "../../libs/vmcp/mcpserver.h"
#include "../../../libs/vmisc/vcommonsettings.h"
#include "../core/application_2d.h"
#include "agent.h"
#include "agent_terminal.h"
#include "agent_work.h"
#include "mcp_integration.h"
#include "mcp_panel.h"
#ifdef SEAMLY_HAVE_QTERMWIDGET
#include "agent_shell_panel.h"
#endif

namespace
{
/// A client counts as connected for this long after its last request.
const int active_seconds = 90;

const char *const agent_key = "mcp/agent";
const char *const terminal_key = "mcp/agentInTerminal";

//---------------------------------------------------------------------------------------------------------------------
/// Inserts `action` into the View menu right after `after`, or at the end when `after` is not there.
void insertAfter(QMenu *menu, QAction *after, QAction *action)
{
    const QList<QAction *> actions = menu->actions();
    const int index = actions.indexOf(after);
    menu->insertAction(index >= 0 && index + 1 < actions.size() ? actions.at(index + 1) : nullptr, action);
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
ClaudeExtras::ClaudeExtras(QMainWindow *window, McpIntegration *mcp)
    : QObject(window)
    , m_window(window)
    , m_mcp(mcp)
    , m_status(new QLabel(window))
{
    m_status->setVisible(false);
    m_window->statusBar()->addPermanentWidget(m_status);
    connect(m_mcp, &McpIntegration::stateChanged, this, &ClaudeExtras::updateStatus);
    addPanels();
    updateStatus();
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeExtras::addPanels()
{
    QMenu *view_menu = m_window->findChild<QMenu *>(QStringLiteral("view_Menu"));
    QDockWidget *tool_properties = m_window->findChild<QDockWidget *>(QStringLiteral("toolProperties_DockWidget"));
    QDockWidget *toolbox = m_window->findChild<QDockWidget *>(QStringLiteral("toolbox_DockWidget"));

    // The panel replaces the plain dialog of the core.
    if (view_menu != nullptr)
    {
        const QList<QAction *> actions = view_menu->actions();
        for (QAction *action : actions)
        {
            if (action->text() == tr("MCP server..."))
            {
                action->setVisible(false);
            }
        }
    }

    McpPanel *panel = new McpPanel(m_mcp, m_window);
    m_window->addDockWidget(Qt::RightDockWidgetArea, panel);
    if (tool_properties != nullptr)
    {
        m_window->tabifyDockWidget(tool_properties, panel);
    }
    m_window->resizeDocks({panel}, {420}, Qt::Horizontal);
    panel->hide();
    if (view_menu != nullptr && toolbox != nullptr)
    {
        insertAfter(view_menu, toolbox->toggleViewAction(), panel->toggleViewAction());
    }

    addAgentEntries(view_menu, panel->toggleViewAction());

    // Test hook: open the panels at once (tests and demos cannot click through the menus).
    if (qEnvironmentVariableIsSet("SEAMLY_MCP_SHOW_PANELS"))
    {
        panel->show();
#ifdef SEAMLY_HAVE_QTERMWIDGET
        m_shell->show();
        m_shell->raise();
#endif
    }
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeExtras::addAgentEntries(QMenu *view_menu, QAction *after)
{
#ifdef SEAMLY_HAVE_QTERMWIDGET
    // Dockable terminal that runs an agent against this window's MCP server (starts when first shown).
    m_shell = new AgentShellPanel(m_mcp, m_window);
    m_shell->setAgent(agents::byId(qApp->Settings()->value(agent_key).toString()));
    m_window->addDockWidget(Qt::RightDockWidgetArea, m_shell);
    QDockWidget *tool_properties = m_window->findChild<QDockWidget *>(QStringLiteral("toolProperties_DockWidget"));
    if (tool_properties != nullptr)
    {
        m_window->tabifyDockWidget(tool_properties, m_shell);
    }
    m_window->resizeDocks({m_shell}, {520}, Qt::Horizontal);
    m_shell->hide();
    connect(m_shell, &QDockWidget::visibilityChanged, this, &ClaudeExtras::updateAgentEntries);

    m_in_terminal = new QAction(tr("Open agents in a terminal window"), this);
    m_in_terminal->setMenuRole(QAction::NoRole);
    m_in_terminal->setCheckable(true);
    m_in_terminal->setChecked(qApp->Settings()->value(terminal_key, false).toBool());
    connect(m_in_terminal, &QAction::toggled, this,
            [](bool checked) { qApp->Settings()->setValue(terminal_key, checked); });
#endif

    const QList<const Agent *> list = agents::all();
    for (const Agent *agent : list)
    {
        QAction *action = new QAction(agent->name(), this);
        action->setMenuRole(QAction::NoRole);
        action->setCheckable(true);
        action->setData(agent->id());
        connect(action, &QAction::triggered, this, [this, agent]() { openAgent(agent); });
        m_agent_actions.append(action);
    }

    if (view_menu != nullptr)
    {
        for (QAction *action : qAsConst(m_agent_actions))
        {
            insertAfter(view_menu, after, action);
            after = action;
        }
        if (m_in_terminal != nullptr)
        {
            insertAfter(view_menu, after, m_in_terminal);
        }
        view_menu->setToolTipsVisible(true);
        // Looked up again every time: an agent may have been installed since the program started.
        connect(view_menu, &QMenu::aboutToShow, this, &ClaudeExtras::updateAgentEntries);
    }
    updateAgentEntries();
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeExtras::updateAgentEntries()
{
    for (QAction *action : qAsConst(m_agent_actions))
    {
        const Agent *agent = agents::byId(action->data().toString());
        const bool installed = !agent->executable().isEmpty();
        action->setEnabled(installed);
        action->setToolTip(installed ? agent->name() : tr("%1 is not installed").arg(agent->name()));
        bool open = false;
#ifdef SEAMLY_HAVE_QTERMWIDGET
        open = m_shell->agent() == agent && !m_shell->isHidden();
#endif
        action->setChecked(open);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeExtras::openAgent(const Agent *agent)
{
#ifdef SEAMLY_HAVE_QTERMWIDGET
    if (!m_in_terminal->isChecked())
    {
        // A restored window layout can show the panel behind another tab: then bring it to the front.
        if (m_shell->agent() == agent && m_shell->isVisible() && !m_shell->visibleRegion().isEmpty())
        {
            m_shell->hide();
        }
        else if (m_shell->setAgent(agent))
        {
            qApp->Settings()->setValue(agent_key, agent->id());
            m_shell->show();
            m_shell->raise();
        }
        updateAgentEntries();
        return;
    }
#endif
    openInTerminal(agent);
    updateAgentEntries();
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeExtras::openInTerminal(const Agent *agent)
{
    QString error;
    // Kept until the program ends: the agent reads its configuration after the terminal has opened.
    std::unique_ptr<QTemporaryDir> folder(new QTemporaryDir());
    if (!m_mcp->isRunning() && !m_mcp->start())
    {
        error = m_mcp->lastError();
    }
    else if (!folder->isValid())
    {
        error = folder->errorString();
    }
    else
    {
        AgentContext context;
        context.mcp_config = m_mcp->clientConfig();
        context.folder = folder->path();
        context.hint = agentHint();
        const AgentCommand command = agent->command(context);
        error = command.error;
        if (error.isEmpty())
        {
            agent_terminal::start(command, agentWorkFolder(), error);
        }
    }

    if (!error.isEmpty())
    {
        QMessageBox::warning(m_window, agent->name(), error);
        return;
    }
    qApp->Settings()->setValue(agent_key, agent->id());
    m_folders.push_back(std::move(folder));
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeExtras::updateStatus()
{
    QString text;
    if (m_mcp->isRunning())
    {
        const QDateTime last = m_mcp->lastRequest();
        const bool is_active = m_mcp->isHub() && last.isValid()
                               && last.secsTo(QDateTime::currentDateTime()) < active_seconds;
        if (!m_mcp->isHub())
        {
            text = tr("Claude: via another window (port %1)").arg(m_mcp->port());
        }
        else if (is_active)
        {
            text = tr("Claude connected (%1)").arg(m_mcp->clientName());
        }
        else
        {
            text = tr("Claude: listening on port %1").arg(m_mcp->port());
        }
    }
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
QString ClaudeExtras::claudeCodeCommand(const McpIntegration *mcp)
{
    return QStringLiteral("claude mcp add --transport http seamly2d http://127.0.0.1:%1%2 "
                          "--header \"Authorization: Bearer %3\"")
        .arg(mcp->port()).arg(McpServer::Endpoint, mcp->token());
}

//---------------------------------------------------------------------------------------------------------------------
QString ClaudeExtras::clientText(const McpIntegration *mcp)
{
    QString text = tr("no client yet");
    const QDateTime last = mcp->lastRequest();
    if (last.isValid())
    {
        const QString name = mcp->clientName().isEmpty() ? tr("a client") : mcp->clientName();
        const qint64 seconds = last.secsTo(QDateTime::currentDateTime());
        if (seconds < active_seconds)
        {
            text = tr("connected: %1").arg(name);
        }
        else
        {
            const QString ago = seconds < 120 ? tr("%1 s").arg(seconds)
                              : seconds < 7200 ? tr("%1 min").arg(seconds / 60)
                                               : tr("%1 h").arg(seconds / 3600);
            text = tr("idle, last request from %1 %2 ago").arg(name, ago);
        }
    }
    return text;
}
