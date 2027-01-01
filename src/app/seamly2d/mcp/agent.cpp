/***************************************************************************
 **  @file   agent.cpp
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

#include "agent.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace
{
/// The Claude Code CLI.
class ClaudeCodeAgent : public Agent
{
public:
    QString id() const override { return QStringLiteral("claude"); }
    QString name() const override { return QStringLiteral("Claude Code"); }
    QString executable() const override { return agents::findExecutable(QStringLiteral("claude")); }
    bool supportsSessions() const override { return true; }

    AgentCommand command(const AgentContext &context) const override
    {
        AgentCommand command;
        command.program = executable();
        if (command.program.isEmpty())
        {
            command.error = QCoreApplication::translate("Agent", "%1 was not found.").arg(name());
            return command;
        }

        // The configuration contains the token: owner-only file instead of an argument.
        QFile config(QDir(context.folder).filePath(QStringLiteral("mcp.json")));
        const QByteArray content = context.mcp_config.toUtf8();
        if (!config.open(QIODevice::WriteOnly)
            || !config.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            || config.write(content) != content.size())
        {
            command.error = config.errorString();
            return command;
        }

        command.arguments << QStringLiteral("--mcp-config") << config.fileName()
                          << QStringLiteral("--append-system-prompt") << context.hint;
        if (!context.hook_settings.isEmpty())
        {
            command.arguments << QStringLiteral("--settings") << context.hook_settings;
        }
        if (!context.resume_file.isEmpty())
        {
            command.arguments << QStringLiteral("--resume") << context.resume_file;
        }
        return command;
    }
};
} // namespace

namespace agents
{
//---------------------------------------------------------------------------------------------------------------------
QList<const Agent *> all()
{
    static const ClaudeCodeAgent claude_code;
    return {&claude_code};
}

//---------------------------------------------------------------------------------------------------------------------
const Agent *byId(const QString &id)
{
    const QList<const Agent *> list = all();
    for (const Agent *agent : list)
    {
        if (agent->id() == id)
        {
            return agent;
        }
    }
    return list.first();
}

//---------------------------------------------------------------------------------------------------------------------
QString findExecutable(const QString &name)
{
    const QString path = QStandardPaths::findExecutable(name);
    return path.isEmpty()
        ? QStandardPaths::findExecutable(name, {QDir::homePath() + QStringLiteral("/.local/bin")})
        : path;
}
} // namespace agents
