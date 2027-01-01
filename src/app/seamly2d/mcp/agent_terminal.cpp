/***************************************************************************
 **  @file   agent_terminal.cpp
 **
 **  @brief  Starts an agent in a terminal window of the desktop.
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

#include "agent_terminal.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace
{
#ifdef Q_OS_MACOS
//---------------------------------------------------------------------------------------------------------------------
QString quoted(QString text)
{
    return QLatin1Char('\'') + text.replace(QLatin1Char('\''), QLatin1String("'\\''")) + QLatin1Char('\'');
}
#endif
} // namespace

namespace agent_terminal
{
//---------------------------------------------------------------------------------------------------------------------
QStringList candidates(const QString &desktop)
{
    QStringList names;
    if (desktop.contains(QLatin1String("KDE"), Qt::CaseInsensitive))
    {
        names << QStringLiteral("konsole");
    }
    else if (desktop.contains(QLatin1String("GNOME"), Qt::CaseInsensitive))
    {
        names << QStringLiteral("gnome-terminal") << QStringLiteral("kgx");
    }
    else if (desktop.contains(QLatin1String("XFCE"), Qt::CaseInsensitive))
    {
        names << QStringLiteral("xfce4-terminal");
    }
    names << QStringLiteral("x-terminal-emulator") << QStringLiteral("konsole") << QStringLiteral("gnome-terminal")
          << QStringLiteral("xfce4-terminal") << QStringLiteral("xterm");
    names.removeDuplicates();
    return names;
}

//---------------------------------------------------------------------------------------------------------------------
QString findTerminal()
{
    QStringList names = candidates(qEnvironmentVariable("XDG_CURRENT_DESKTOP"));
    const QString chosen = qEnvironmentVariable("TERMINAL");
    if (!chosen.isEmpty())
    {
        names.prepend(chosen);
    }
    for (const QString &name : qAsConst(names))
    {
        const QString path = agents::findExecutable(name);
        if (!path.isEmpty())
        {
            return path;
        }
    }
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
AgentCommand wrap(const QString &terminal, const AgentCommand &command, const QString &folder)
{
    // x-terminal-emulator is a link to one of the others: their options are only known by their own name.
    const QString target = QFileInfo(terminal).canonicalFilePath();
    const QString name = QFileInfo(target.isEmpty() ? terminal : target).fileName();

    AgentCommand result;
    result.program = terminal;
    if (name.startsWith(QLatin1String("konsole")))
    {
        result.arguments << QStringLiteral("--workdir") << folder << QStringLiteral("-e");
    }
    else if (name.startsWith(QLatin1String("gnome-terminal")) || name == QLatin1String("kgx"))
    {
        // gnome-terminal hands the window to a server process, which does not have our working directory.
        result.arguments << QStringLiteral("--working-directory=") + folder << QStringLiteral("--");
    }
    else if (name.startsWith(QLatin1String("xfce4-terminal")))
    {
        result.arguments << QStringLiteral("--working-directory=") + folder << QStringLiteral("-x");
    }
    else
    {
        result.arguments << QStringLiteral("-e");
    }
    result.arguments << command.program << command.arguments;
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
bool start(const AgentCommand &command, const QString &folder, QString &error)
{
#if defined(Q_OS_WIN)
    // Qt gives a detached console program its own console window.
    if (QProcess::startDetached(command.program, command.arguments, folder))
    {
        return true;
    }
    error = QCoreApplication::translate("Agent", "%1 could not be started.").arg(command.program);
    return false;
#elif defined(Q_OS_MACOS)
    // Terminal.app takes no command line, only a script to open. It is next to the agent's other private files.
    QFile script(QDir(QFileInfo(command.arguments.value(1)).absolutePath()).filePath(QStringLiteral("start.command")));
    QString line = QStringLiteral("#!/bin/sh\ncd %1 && exec %2").arg(quoted(folder), quoted(command.program));
    for (const QString &argument : command.arguments)
    {
        line += QLatin1Char(' ') + quoted(argument);
    }
    if (!script.open(QIODevice::WriteOnly) || script.write(line.toUtf8() + '\n') < 0
        || !script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
    {
        error = script.errorString();
        return false;
    }
    script.close();
    if (QProcess::startDetached(QStringLiteral("open"), {script.fileName()}))
    {
        return true;
    }
    error = QCoreApplication::translate("Agent", "%1 could not be started.").arg(QStringLiteral("Terminal"));
    return false;
#else
    const QString terminal = findTerminal();
    if (terminal.isEmpty())
    {
        error = QCoreApplication::translate("Agent", "No terminal program was found. Set $TERMINAL to one.");
        return false;
    }
    const AgentCommand wrapped = wrap(terminal, command, folder);
    if (QProcess::startDetached(wrapped.program, wrapped.arguments, folder))
    {
        return true;
    }
    error = QCoreApplication::translate("Agent", "%1 could not be started.").arg(terminal);
    return false;
#endif
}
} // namespace agent_terminal
