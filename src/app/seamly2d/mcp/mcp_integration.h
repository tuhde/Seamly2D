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

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <memory>

#include "../../../libs/vmcp/mcpinstances.h"
#include "../../../libs/vmcp/mcptoolregistry.h"

class McpRouter;
class McpServer;
class QMainWindow;

/// Owns the MCP servers and the tools and adds the "MCP server" entry to the View menu.
///
/// The feature is opt-in: nothing listens unless the user switches it on in the dialog (or a test hook forces it).
/// The class only uses the application's public interface; the main window knows nothing about it.
///
/// Every Seamly2D window is its own process, but a client is configured with one URL and one token only. So each
/// window runs a private server (random port, reached only by the other windows) and tries to also own the public
/// port. The window that gets it is the hub: it answers the clients and routes every tool call to the window the
/// client means (see McpRouter). When the hub window closes, another window takes the public port over.
class McpIntegration : public QObject
{
    Q_OBJECT
public:
    /// Port used when the user has not chosen another one.
    static const quint16 default_port = 47800;

    /// Creates the integration for the main window; starts the server if it is enabled in the settings.
    explicit McpIntegration(QMainWindow *window);
    ~McpIntegration() override;

    /// Starts this window's server and tries to become the hub on the saved port. Returns false (see `lastError`)
    /// when the window's own server cannot start.
    bool    start();

    /// Stops listening.
    void    stop();

    bool    isRunning() const;
    /// True when this window owns the public port and answers the clients.
    bool    isHub() const;
    /// The public port the clients connect to (the saved one until a window owns it).
    quint16 port() const;
    QString token() const;
    QString lastError() const;
    /// Short text for the dialog: where the clients connect, or why they cannot.
    QString statusText() const;

    /// Name the last client reported when it connected; empty until one did.
    QString clientName() const;
    /// When a client last sent a request to the public port (invalid until one did). HTTP has no connection to
    /// watch, so this is how a user interface can tell whether a client is still there.
    QDateTime lastRequest() const;

    /// All open Seamly2D windows that run the server (this one included).
    QList<McpInstance> windows() const;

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
    /// The servers started or stopped, or the open windows changed.
    void stateChanged();
    /// A line for a log (client connected, tool called), without time stamp.
    void activity(const QString &message);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void showDialog();
    void tick();

private:
    void addMenuEntry();
    void ensureToken();
    void adoptSavedToken();
    void tryBecomeHub();
    void publishWindow();

    QMainWindow         *m_window;
    McpToolRegistry      m_registry;       ///< the tools of this window
    McpServer           *m_server;         ///< private port: reached by the hub only
    McpToolRegistry      m_hub_registry;   ///< the tools of m_registry plus `pattern` routing
    McpServer           *m_hub_server;     ///< public port: the clients
    McpInstanceRegistry  m_instances;
    std::unique_ptr<McpRouter> m_router;
    QTimer               m_timer;
    QString              m_last_error;
    QString              m_client_name;
    QDateTime            m_last_request;
    qint64               m_last_activated = 0;
    quint16              m_public_port = 0;
    bool                 m_is_running = false;
    bool                 m_is_token_forced = false;
    QList<McpInstance>   m_known_windows;
};

#endif // MCP_INTEGRATION_H
