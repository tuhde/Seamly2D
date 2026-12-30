/***************************************************************************
 **  @file   mcp_dialog.h
 **
 **  @brief  Dialog to switch the MCP server on or off and to configure a client.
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


#ifndef MCP_DIALOG_H
#define MCP_DIALOG_H

#include <QDialog>

class McpIntegration;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;

/// Switches the server on or off, shows its port and token and the configuration a client needs.
class McpDialog : public QDialog
{
    Q_OBJECT
public:
    McpDialog(McpIntegration *integration, QWidget *parent = nullptr);

private slots:
    void apply();
    void newToken();

private:
    void refresh();

    McpIntegration *m_integration;
    QCheckBox      *m_enabled;
    QSpinBox       *m_port;
    QLabel         *m_status;
    QLineEdit      *m_token;
    QPlainTextEdit *m_config;
};

#endif // MCP_DIALOG_H
