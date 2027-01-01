/***************************************************************************
 **  @file   claude_session_store.cpp
 **
 **  @brief  The Claude shell session that is saved next to a pattern file.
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

#include "claude_session_store.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

namespace
{
//---------------------------------------------------------------------------------------------------------------------
QString tr(const char *text)
{
    return QCoreApplication::translate("ClaudeSessionStore", text);
}

//---------------------------------------------------------------------------------------------------------------------
/// Quotes a path for the shell that runs a hook.
QString quoted(QString path)
{
    return QLatin1Char('\'') + path.replace(QLatin1Char('\''), QLatin1String("'\\''")) + QLatin1Char('\'');
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject commandHook(const QString &command, const QString &matcher = QString())
{
    const QJsonObject hook{{QStringLiteral("type"), QStringLiteral("command")},
                           {QStringLiteral("command"), command}};
    QJsonObject group{{QStringLiteral("hooks"), QJsonArray{hook}}};
    if (!matcher.isEmpty())
    {
        group.insert(QStringLiteral("matcher"), matcher);
    }
    return group;
}

//---------------------------------------------------------------------------------------------------------------------
bool readAll(const QString &file_name, QByteArray &content, QString &error)
{
    QFile file(file_name);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = file.errorString();
        return false;
    }
    content = file.readAll();
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
bool writeOwnerOnly(const QString &file_name, const QByteArray &content, QString &error)
{
    QSaveFile file(file_name);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(content) != content.size() || !file.commit())
    {
        error = file.errorString();
        return false;
    }
    return true;
}

//---------------------------------------------------------------------------------------------------------------------
/// The value of `key` in the first transcript line that has it.
QString firstValue(const QByteArray &transcript, const QString &key)
{
    const QList<QByteArray> lines = transcript.split('\n');
    for (const QByteArray &line : lines)
    {
        const QString value = QJsonDocument::fromJson(line).object().value(key).toString();
        if (!value.isEmpty())
        {
            return value;
        }
    }
    return QString();
}

//---------------------------------------------------------------------------------------------------------------------
bool containsReply(const QByteArray &transcript)
{
    const QList<QByteArray> lines = transcript.split('\n');
    for (const QByteArray &line : lines)
    {
        const QJsonObject entry = QJsonDocument::fromJson(line).object();
        if (entry.value(QStringLiteral("type")).toString() == QLatin1String("assistant"))
        {
            return true;
        }
    }
    return false;
}
} // namespace

namespace claude_session
{
//---------------------------------------------------------------------------------------------------------------------
QString sessionFile(const QString &pattern_file)
{
    if (pattern_file.isEmpty())
    {
        return QString();
    }
    const QFileInfo info(pattern_file);
    return info.absoluteDir().filePath(info.completeBaseName() + QStringLiteral(".claude.jsonl"));
}

//---------------------------------------------------------------------------------------------------------------------
QByteArray hookSettings(const QString &hook_file)
{
    // Written to a second file first, so that a reader never sees half of the input.
    const QString part = hook_file + QStringLiteral(".part");
    const QString record = QStringLiteral("cat > %1 && mv -f %1 %2").arg(quoted(part), quoted(hook_file));
    // What a SessionStart hook prints is added to the context. (A resumed session keeps its first system prompt, so the
    // note cannot be passed with --append-system-prompt.)
    const QString note = QStringLiteral("echo 'This session was resumed. The pattern may have changed since the last "
                                        "conversation, also on another computer: read it again with the seamly2d tools "
                                        "before you rely on anything you know about it.'");
    const QJsonObject hooks{
        {QStringLiteral("SessionStart"), QJsonArray{commandHook(record),
                                                    commandHook(note, QStringLiteral("resume"))}},
        {QStringLiteral("Stop"), QJsonArray{commandHook(record)}}};
    return QJsonDocument(QJsonObject{{QStringLiteral("hooks"), hooks}}).toJson(QJsonDocument::Compact);
}

//---------------------------------------------------------------------------------------------------------------------
QString transcriptPath(const QByteArray &hook_input)
{
    return QJsonDocument::fromJson(hook_input).object().value(QStringLiteral("transcript_path")).toString();
}

//---------------------------------------------------------------------------------------------------------------------
bool hasReply(const QString &transcript)
{
    QByteArray content;
    QString error;
    return readAll(transcript, content, error) && containsReply(content);
}

//---------------------------------------------------------------------------------------------------------------------
bool save(const QString &source, const QString &target, QString &error)
{
    QByteArray content;
    if (!readAll(source, content, error))
    {
        return false;
    }
    return !containsReply(content) || writeOwnerOnly(target, content, error);
}

//---------------------------------------------------------------------------------------------------------------------
QString prepareResume(const QString &session_file, const QString &folder, QString &error)
{
    QByteArray content;
    if (!readAll(session_file, content, error))
    {
        return QString();
    }
    // The file may come from anywhere: only a real UUID becomes part of a file name.
    const QUuid id = QUuid::fromString(firstValue(content, QStringLiteral("sessionId")));
    if (id.isNull())
    {
        error = tr("it is not a Claude Code transcript");
        return QString();
    }
    if (!QDir().mkpath(folder))
    {
        error = tr("the folder %1 cannot be created").arg(folder);
        return QString();
    }
    const QString copy = QDir(folder).filePath(id.toString(QUuid::WithoutBraces) + QStringLiteral(".jsonl"));
    return writeOwnerOnly(copy, content, error) ? copy : QString();
}
} // namespace claude_session
