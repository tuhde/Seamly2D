/***************************************************************************
 **  @file   mcp_integration.cpp
 **
 **  @brief  Connects the MCP server library to the Seamly2D main window.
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


#include "mcp_integration.h"

#include <QAction>
#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMenu>
#include <QSettings>

#include "../../../libs/vmcp/mcprouter.h"
#include "../../../libs/vmcp/mcpserver.h"
#include "../../../libs/vmisc/vcommonsettings.h"
#include "../core/application_2d.h"
#include "mcp_dialog.h"
#include "pattern_editor.h"

namespace
{
const char *const group_name = "mcp";
const int tick_interval_ms = 2000;
const char *const instructions =
    "Seamly2D is a pattern-making application. This server controls the pattern that is open in a running "
    "Seamly2D window. Every change appears on the canvas at once and can be undone.\n"
    "Work like this: read the current state first (get_pattern_info, list_objects, list_variables). The pattern needs "
    "a draft block (add_draft_block). Then draw with add_point and add_line; points refer to earlier points by their "
    "id. Check the result with list_objects. undo and redo work like Ctrl+Z and Ctrl+Y.\n"
    "Angles are in degrees: 0 = right, 90 = up, 180 = left, 270 = down, so a point below another one is at angle 270."
    "\n"
    "Several Seamly2D windows can be open, each with its own pattern. list_patterns shows them; every tool accepts an "
    "optional `pattern` (id, file name or title) to choose the window. Without it the window the user used last is "
    "taken, so name the pattern when more than one is open; with only one window, leave `pattern` out.";

//---------------------------------------------------------------------------------------------------------------------
/// The application's settings object, used with an own group so that the shared settings classes stay untouched.
QSettings *settings()
{
    return qApp->Settings();
}

//---------------------------------------------------------------------------------------------------------------------
bool isForcedByEnvironment()
{
    return qEnvironmentVariableIntValue("SEAMLY_MCP") == 1;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
McpIntegration::McpIntegration(QMainWindow *window)
    : QObject(window)
    , m_window(window)
    , m_server(new McpServer(&m_registry, this))
    , m_hub_server(new McpServer(&m_hub_registry, this))
{
    for (McpServer *server : {m_server, m_hub_server})
    {
        server->setServerInfo(QStringLiteral("seamly2d"), QStringLiteral("Seamly2D"),
                              QCoreApplication::applicationVersion());
        server->setInstructions(QString::fromUtf8(instructions));
    }
    PatternEditor::registerTools(m_registry);
    m_router.reset(new McpRouter(&m_registry, &m_instances, [this]() { return token(); }));
    m_router->setLogger([this](const QString &tool, const McpInstance &target, bool is_error, bool is_local)
    {
        const QString result = is_error ? tr("error") : tr("ok");
        emit activity(is_local ? QStringLiteral("%1: %2").arg(tool, result)
                               : tr("%1 -> window %2: %3").arg(tool).arg(target.pid).arg(result));
    });
    m_router->populate(&m_hub_registry);

    connect(m_server, &McpServer::listeningChanged, this, [this](bool) { emit stateChanged(); });
    connect(m_hub_server, &McpServer::listeningChanged, this, [this](bool) { emit stateChanged(); });
    connect(m_hub_server, &McpServer::clientInitialized, this, [this](const QString &name, const QString &)
    {
        m_client_name = name;
        emit activity(tr("Client connected: %1").arg(name));
        emit stateChanged();
    });
    connect(m_hub_server, &McpServer::requestReceived, this,
            [this](const QString &) { m_last_request = QDateTime::currentDateTime(); });
    // Calls that the hub of another window routed to this window.
    connect(m_server, &McpServer::toolCalled, this, [this](const QString &tool, bool is_error)
            { emit activity(QStringLiteral("%1: %2").arg(tool, is_error ? tr("error") : tr("ok"))); });
    m_timer.setInterval(tick_interval_ms);
    connect(&m_timer, &QTimer::timeout, this, &McpIntegration::tick);
    window->installEventFilter(this);

    addMenuEntry();
    if (isEnabled() || isForcedByEnvironment())
    {
        start();
    }
}

//---------------------------------------------------------------------------------------------------------------------
McpIntegration::~McpIntegration()
{
    m_instances.remove();
}

//---------------------------------------------------------------------------------------------------------------------
bool McpIntegration::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window && event->type() == QEvent::WindowActivate)
    {
        m_last_activated = QDateTime::currentMSecsSinceEpoch();
        if (m_is_running)
        {
            publishWindow();
        }
    }
    return QObject::eventFilter(watched, event);
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::ensureToken()
{
    QString token;
    m_is_token_forced = qEnvironmentVariableIsSet("SEAMLY_MCP_TOKEN");
    if (m_is_token_forced)
    {
        token = qEnvironmentVariable("SEAMLY_MCP_TOKEN");   // test hook: neither saved nor replaced
    }
    else
    {
        settings()->sync();
        token = settings()->value(QStringLiteral("%1/token").arg(group_name)).toString();
        if (token.isEmpty())
        {
            token = m_server->regenerateToken();
            settings()->setValue(QStringLiteral("%1/token").arg(group_name), token);   // keeps clients configured
        }
    }
    m_server->setToken(token);
    m_hub_server->setToken(token);
}

//---------------------------------------------------------------------------------------------------------------------
/// Another window may have created a new token; every window has to use the saved one, or the hub cannot route.
void McpIntegration::adoptSavedToken()
{
    if (!m_is_token_forced)
    {
        settings()->sync();
        const QString saved = settings()->value(QStringLiteral("%1/token").arg(group_name)).toString();
        if (!saved.isEmpty() && saved != token())
        {
            m_server->setToken(saved);
            m_hub_server->setToken(saved);
            emit stateChanged();
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
bool McpIntegration::start()
{
    m_public_port = savedPort();
    bool is_port_given = false;
    const quint16 forced_port = qEnvironmentVariable("SEAMLY_MCP_PORT").toUShort(&is_port_given);
    m_public_port = is_port_given ? forced_port : m_public_port;
    ensureToken();
    const bool is_started = m_server->isListening() || m_server->start(0);
    m_last_error = is_started ? QString() : m_server->errorString();
    if (is_started)
    {
        m_is_running = true;
        m_last_activated = m_last_activated == 0 ? QDateTime::currentMSecsSinceEpoch() : m_last_activated;
        publishWindow();
        tryBecomeHub();
        m_timer.start();
    }
    emit stateChanged();
    return is_started;
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::tryBecomeHub()
{
    if (m_is_running && !m_hub_server->isListening())
    {
        if (m_hub_server->start(m_public_port))
        {
            publishWindow();
        }
    }
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::publishWindow()
{
    const McpToolResult info = m_registry.call(QStringLiteral("get_pattern_info"), QJsonObject());
    const QJsonObject details = info.structured.toObject();
    McpInstance self;
    self.port = m_server->port();
    self.pattern_file = details.value(QStringLiteral("file")).toString();
    self.modified = details.value(QStringLiteral("modified")).toBool();
    self.title = m_window->windowTitle().remove(QStringLiteral("[*]")).trimmed();
    self.last_activated = m_last_activated;
    m_instances.publish(self);
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::tick()
{
    adoptSavedToken();
    publishWindow();
    tryBecomeHub();
    const QList<McpInstance> now = m_instances.instances();
    if (now != m_known_windows)
    {
        m_known_windows = now;
        emit stateChanged();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::stop()
{
    m_timer.stop();
    m_is_running = false;
    m_hub_server->stop();
    m_server->stop();
    m_instances.remove();
    m_known_windows.clear();
    emit stateChanged();
}

//---------------------------------------------------------------------------------------------------------------------
bool McpIntegration::isRunning() const
{
    return m_is_running && m_server->isListening();
}

//---------------------------------------------------------------------------------------------------------------------
bool McpIntegration::isHub() const
{
    return m_hub_server->isListening();
}

//---------------------------------------------------------------------------------------------------------------------
quint16 McpIntegration::port() const
{
    return m_hub_server->isListening() ? m_hub_server->port() : m_public_port;
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::token() const
{
    return m_hub_server->token();
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::lastError() const
{
    return m_last_error;
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::statusText() const
{
    QString text = m_last_error.isEmpty() ? tr("off") : m_last_error;
    if (isRunning() && isHub())
    {
        text = tr("listening on port %1").arg(port());
    }
    else if (isRunning() && windows().size() > 1)
    {
        text = tr("reached through another window on port %1").arg(port());
    }
    else if (isRunning())
    {
        text = tr("port %1 is used by another program").arg(port());
    }
    return text;
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::clientName() const
{
    return m_client_name;
}

//---------------------------------------------------------------------------------------------------------------------
QDateTime McpIntegration::lastRequest() const
{
    return m_last_request;
}

//---------------------------------------------------------------------------------------------------------------------
QList<McpInstance> McpIntegration::windows() const
{
    return m_instances.instances();
}

//---------------------------------------------------------------------------------------------------------------------
bool McpIntegration::isEnabled() const
{
    return settings()->value(QStringLiteral("%1/enabled").arg(group_name), false).toBool();
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::setEnabled(bool enabled)
{
    settings()->setValue(QStringLiteral("%1/enabled").arg(group_name), enabled);
}

//---------------------------------------------------------------------------------------------------------------------
quint16 McpIntegration::savedPort() const
{
    return static_cast<quint16>(settings()->value(QStringLiteral("%1/port").arg(group_name), default_port).toUInt());
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::setSavedPort(quint16 port)
{
    settings()->setValue(QStringLiteral("%1/port").arg(group_name), port);
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::regenerateToken()
{
    const QString token = m_server->regenerateToken();
    m_hub_server->setToken(token);
    if (!m_is_token_forced)
    {
        settings()->setValue(QStringLiteral("%1/token").arg(group_name), token);
        settings()->sync();
    }
    emit stateChanged();
    return token;
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::clientConfig() const
{
    const QJsonObject server{{QStringLiteral("type"), QStringLiteral("http")},
                             {QStringLiteral("url"), QStringLiteral("http://127.0.0.1:%1%2").arg(port())
                                                         .arg(McpServer::Endpoint)},
                             {QStringLiteral("headers"),
                              QJsonObject{{QStringLiteral("Authorization"),
                                           QStringLiteral("Bearer %1").arg(token())}}}};
    const QJsonObject config{{QStringLiteral("mcpServers"), QJsonObject{{QStringLiteral("seamly2d"), server}}}};
    return QString::fromUtf8(QJsonDocument(config).toJson(QJsonDocument::Indented));
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::addMenuEntry()
{
    QMenu *view_menu = m_window->findChild<QMenu *>(QStringLiteral("view_Menu"));
    if (view_menu != nullptr)
    {
        QAction *action = view_menu->addAction(tr("MCP server..."));
        connect(action, &QAction::triggered, this, &McpIntegration::showDialog);
    }
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::showDialog()
{
    McpDialog dialog(this, m_window);
    dialog.exec();
}
