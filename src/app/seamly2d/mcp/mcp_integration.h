/***************************************************************************
 **  @file   mcp_integration.h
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


#ifndef MCP_INTEGRATION_H
#define MCP_INTEGRATION_H

#include <QObject>
#include <QString>

#include "../../../libs/vmcp/mcptoolregistry.h"

class McpServer;
class QMainWindow;

/// Owns the MCP server and its tools and adds the "MCP server" entry to the View menu.
///
/// The feature is opt-in: nothing listens unless the user switches it on in the dialog (or a test hook forces it).
/// The class only uses the application's public interface; the main window knows nothing about it.
class McpIntegration : public QObject
{
    Q_OBJECT
public:
    /// Port used when the user has not chosen another one.
    static const quint16 default_port = 47800;

    /// Creates the integration for the main window; starts the server if it is enabled in the settings.
    explicit McpIntegration(QMainWindow *window);
    ~McpIntegration() override;

    /// Starts listening on the saved port. Returns false (see `lastError`) when that fails.
    bool    start();

    /// Stops listening.
    void    stop();

    bool    isRunning() const;
    quint16 port() const;
    QString token() const;
    QString lastError() const;

    /// Saved settings. The port applies at the next start.
    bool    isEnabled() const;
    void    setEnabled(bool enabled);
    quint16 savedPort() const;
    void    setSavedPort(quint16 port);

    /// Replaces the saved token. Clients have to be configured again.
    QString regenerateToken();

    /// Ready-to-paste client configuration (`.mcp.json` content).
    QString clientConfig() const;

signals:
    /// The server started or stopped.
    void stateChanged();

private slots:
    void showDialog();

private:
    void addMenuEntry();

    QMainWindow *m_window;
    McpToolRegistry m_registry;
    McpServer   *m_server;
    QString      m_last_error;
};

#endif // MCP_INTEGRATION_H
