/***************************************************************************
 **  @brief  Tests of starting command line agents.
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
#include "tst_agent.h"

#include <QTemporaryDir>
#include <QtTest>

#include "agent.h"
#include "agent_terminal.h"

//---------------------------------------------------------------------------------------------------------------------
void TST_Agent::claudeCodeGetsTheConfigurationAsAPrivateFile()
{
    const Agent *claude = agents::byId(QStringLiteral("claude"));
    QCOMPARE(claude->id(), QStringLiteral("claude"));
    QCOMPARE(agents::byId(QStringLiteral("unknown"))->id(), agents::all().first()->id());
    if (claude->executable().isEmpty())
    {
        QSKIP("Claude Code is not installed.");
    }

    QTemporaryDir dir;
    AgentContext context;
    context.mcp_config = QStringLiteral("{\"token\":\"secret\"}");
    context.folder = dir.path();
    context.hint = QStringLiteral("use the tools");
    context.resume_file = QStringLiteral("/somewhere/session.jsonl");

    const AgentCommand command = claude->command(context);
    QVERIFY2(command.error.isEmpty(), qPrintable(command.error));
    QVERIFY(!command.arguments.join(QLatin1Char(' ')).contains(QStringLiteral("secret")));
    QVERIFY(!command.arguments.contains(QStringLiteral("--settings")));
    QCOMPARE(command.arguments.value(command.arguments.indexOf(QStringLiteral("--resume")) + 1), context.resume_file);

    QFile config(command.arguments.value(command.arguments.indexOf(QStringLiteral("--mcp-config")) + 1));
    QVERIFY(config.open(QIODevice::ReadOnly));
    QCOMPARE(config.readAll(), context.mcp_config.toUtf8());
#ifndef Q_OS_WIN
    QVERIFY(!(config.permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
#endif
}

//---------------------------------------------------------------------------------------------------------------------
void TST_Agent::theTerminalOfTheDesktopComesFirst()
{
    QCOMPARE(agent_terminal::candidates(QStringLiteral("KDE")).first(), QStringLiteral("konsole"));
    QCOMPARE(agent_terminal::candidates(QStringLiteral("ubuntu:GNOME")).first(), QStringLiteral("gnome-terminal"));
    QCOMPARE(agent_terminal::candidates(QString()).first(), QStringLiteral("x-terminal-emulator"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_Agent::eachTerminalGetsTheCommandItsWay()
{
    const AgentCommand agent{QStringLiteral("/bin/agent"), {QStringLiteral("--flag"), QStringLiteral("two words")}, {}};
    const QString folder = QStringLiteral("/a folder");
    const QStringList tail{agent.program, QStringLiteral("--flag"), QStringLiteral("two words")};

    const auto arguments = [&](const char *terminal)
    {
        return agent_terminal::wrap(QString::fromLatin1(terminal), agent, folder).arguments;
    };
    QCOMPARE(arguments("/nowhere/konsole"), QStringList({"--workdir", folder, "-e"}) + tail);
    QCOMPARE(arguments("/nowhere/gnome-terminal"), QStringList({"--working-directory=" + folder, "--"}) + tail);
    QCOMPARE(arguments("/nowhere/xfce4-terminal"), QStringList({"--working-directory=" + folder, "-x"}) + tail);
    QCOMPARE(arguments("/nowhere/xterm"), QStringList({"-e"}) + tail);
}
