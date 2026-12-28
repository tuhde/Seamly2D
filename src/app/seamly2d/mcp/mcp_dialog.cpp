/***************************************************************************
 **  @file   mcp_dialog.cpp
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


#include "mcp_dialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "mcp_integration.h"

//---------------------------------------------------------------------------------------------------------------------
McpDialog::McpDialog(McpIntegration *integration, QWidget *parent)
    : QDialog(parent)
    , m_integration(integration)
    , m_enabled(new QCheckBox(tr("Allow MCP clients to connect"), this))
    , m_port(new QSpinBox(this))
    , m_status(new QLabel(this))
    , m_token(new QLineEdit(this))
    , m_config(new QPlainTextEdit(this))
{
    setWindowTitle(tr("MCP server"));
    m_port->setRange(1024, 65535);
    m_port->setValue(integration->savedPort());
    m_enabled->setChecked(integration->isRunning());
    m_token->setReadOnly(true);
    m_config->setReadOnly(true);
    m_config->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    QPushButton *new_token = new QPushButton(tr("New token"), this);
    QPushButton *copy_config = new QPushButton(tr("Copy configuration"), this);
    QFormLayout *form = new QFormLayout;
    form->addRow(m_enabled);
    form->addRow(tr("Port"), m_port);
    form->addRow(tr("Status"), m_status);
    form->addRow(tr("Token"), m_token);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(new_token);
    layout->addWidget(new QLabel(tr("Client configuration"), this));
    layout->addWidget(m_config);
    layout->addWidget(copy_config);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &McpDialog::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(new_token, &QPushButton::clicked, this, &McpDialog::newToken);
    connect(copy_config, &QPushButton::clicked, this,
            [this]() { QApplication::clipboard()->setText(m_config->toPlainText()); });
    refresh();
}

//---------------------------------------------------------------------------------------------------------------------
void McpDialog::apply()
{
    m_integration->setEnabled(m_enabled->isChecked());
    m_integration->setSavedPort(static_cast<quint16>(m_port->value()));
    m_integration->stop();
    if (m_enabled->isChecked())
    {
        m_integration->start();
    }
    refresh();
    accept();
}

//---------------------------------------------------------------------------------------------------------------------
void McpDialog::newToken()
{
    m_integration->regenerateToken();
    refresh();
}

//---------------------------------------------------------------------------------------------------------------------
void McpDialog::refresh()
{
    if (m_integration->isRunning())
    {
        m_status->setText(tr("listening on port %1").arg(m_integration->port()));
    }
    else
    {
        m_status->setText(m_integration->lastError().isEmpty() ? tr("off") : m_integration->lastError());
    }
    m_token->setText(m_integration->token());
    m_config->setPlainText(m_integration->clientConfig());
}
