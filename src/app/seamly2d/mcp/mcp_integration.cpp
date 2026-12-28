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
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMenu>
#include <QSettings>

#include "../../../libs/vmcp/mcpserver.h"
#include "../../../libs/vmisc/vcommonsettings.h"
#include "../core/application_2d.h"
#include "mcp_dialog.h"
#include "pattern_editor.h"

namespace
{
const char *const group_name = "mcp";
const char *const instructions =
    "Seamly2D is a pattern-making application. This server controls the pattern that is open in the running "
    "Seamly2D window. Every change appears on the canvas at once and can be undone.\n"
    "Work like this: read the current state first (get_pattern_info, list_objects, list_variables). The pattern needs "
    "a draft block, which the user creates in Seamly2D. Then draw with add_point and add_line; points refer to "
    "earlier points by their id. Check the result with list_objects. undo and redo work like Ctrl+Z and Ctrl+Y.";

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
{
    m_server->setServerInfo(QStringLiteral("seamly2d"), QStringLiteral("Seamly2D"),
                            QCoreApplication::applicationVersion());
    m_server->setInstructions(QString::fromUtf8(instructions));
    PatternEditor::registerTools(m_registry);

    const QString saved_token = settings()->value(QStringLiteral("%1/token").arg(group_name)).toString();
    const QString forced_token = qEnvironmentVariable("SEAMLY_MCP_TOKEN");
    if (!forced_token.isEmpty())
    {
        m_server->setToken(forced_token);
    }
    else if (!saved_token.isEmpty())
    {
        m_server->setToken(saved_token);
    }
    else
    {
        settings()->setValue(QStringLiteral("%1/token").arg(group_name), m_server->regenerateToken());
    }

    addMenuEntry();
    if (isEnabled() || isForcedByEnvironment())
    {
        start();
    }
}

//---------------------------------------------------------------------------------------------------------------------
McpIntegration::~McpIntegration()
{
    stop();
}

//---------------------------------------------------------------------------------------------------------------------
bool McpIntegration::start()
{
    quint16 wanted_port = savedPort();
    bool is_port_ok = false;
    const quint16 forced_port = qEnvironmentVariable("SEAMLY_MCP_PORT").toUShort(&is_port_ok);
    if (is_port_ok)
    {
        wanted_port = forced_port;
    }
    const bool is_started = m_server->start(wanted_port);
    m_last_error = is_started ? QString() : m_server->errorString();
    emit stateChanged();
    return is_started;
}

//---------------------------------------------------------------------------------------------------------------------
void McpIntegration::stop()
{
    m_server->stop();
    emit stateChanged();
}

//---------------------------------------------------------------------------------------------------------------------
bool McpIntegration::isRunning() const
{
    return m_server->isListening();
}

//---------------------------------------------------------------------------------------------------------------------
quint16 McpIntegration::port() const
{
    return m_server->port();
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::token() const
{
    return m_server->token();
}

//---------------------------------------------------------------------------------------------------------------------
QString McpIntegration::lastError() const
{
    return m_last_error;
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
    settings()->setValue(QStringLiteral("%1/token").arg(group_name), token);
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
