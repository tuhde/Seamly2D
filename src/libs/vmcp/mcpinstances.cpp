/***************************************************************************
 **  @file   mcpinstances.cpp
 **
 **  @brief  The Seamly2D windows that are open, published for routing MCP calls.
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

#include "mcpinstances.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

#if defined(Q_OS_WIN)
#   include <windows.h>
#else
#   include <cerrno>
#   include <csignal>
#   include <sys/types.h>
#endif

//---------------------------------------------------------------------------------------------------------------------
bool McpInstance::operator==(const McpInstance &other) const
{
    return pid == other.pid && port == other.port && pattern_file == other.pattern_file && title == other.title
           && modified == other.modified && last_activated == other.last_activated;
}

//---------------------------------------------------------------------------------------------------------------------
QString McpInstanceRegistry::defaultDirectory()
{
    QString directory = qEnvironmentVariable("SEAMLY_MCP_INSTANCE_DIR");
    if (directory.isEmpty())
    {
        QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (base.isEmpty())
        {
            base = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        }
        directory = base + QStringLiteral("/seamly2d-mcp");
    }
    return directory;
}

//---------------------------------------------------------------------------------------------------------------------
McpInstanceRegistry::McpInstanceRegistry(const QString &directory, qint64 pid)
    : m_directory(directory)
    , m_pid(pid != 0 ? pid : QCoreApplication::applicationPid())
{
}

//---------------------------------------------------------------------------------------------------------------------
QString McpInstanceRegistry::fileFor(qint64 pid) const
{
    return m_directory + QLatin1Char('/') + QString::number(pid) + QStringLiteral(".json");
}

//---------------------------------------------------------------------------------------------------------------------
bool McpInstanceRegistry::publish(const McpInstance &self)
{
    McpInstance record = self;
    record.pid = m_pid;
    bool is_published = m_has_published && m_published == record;
    if (!is_published && QDir().mkpath(m_directory))
    {
        QFile::setPermissions(m_directory, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        const QJsonObject json{{QStringLiteral("pid"), static_cast<double>(record.pid)},
                               {QStringLiteral("port"), record.port},
                               {QStringLiteral("patternFile"), record.pattern_file},
                               {QStringLiteral("title"), record.title},
                               {QStringLiteral("modified"), record.modified},
                               {QStringLiteral("lastActivated"), static_cast<double>(record.last_activated)}};
        QSaveFile file(fileFor(m_pid));   // atomic: a reader never sees a half-written file
        if (file.open(QIODevice::WriteOnly))
        {
            file.write(QJsonDocument(json).toJson(QJsonDocument::Compact));
            file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            is_published = file.commit();
        }
        if (is_published)
        {
            m_published = record;
            m_has_published = true;
        }
    }
    return is_published;
}

//---------------------------------------------------------------------------------------------------------------------
void McpInstanceRegistry::remove()
{
    QFile::remove(fileFor(m_pid));
    m_has_published = false;
}

//---------------------------------------------------------------------------------------------------------------------
/// Reads one record; false when the file cannot be read or holds no usable record.
bool McpInstanceRegistry::readInstance(const QString &path, McpInstance &instance)
{
    QFile file(path);
    const bool is_open = file.open(QIODevice::ReadOnly);
    const QJsonObject json = is_open ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    instance.pid = static_cast<qint64>(json.value(QStringLiteral("pid")).toDouble());
    instance.port = static_cast<quint16>(json.value(QStringLiteral("port")).toInt());
    instance.pattern_file = json.value(QStringLiteral("patternFile")).toString();
    instance.title = json.value(QStringLiteral("title")).toString();
    instance.modified = json.value(QStringLiteral("modified")).toBool();
    instance.last_activated = static_cast<qint64>(json.value(QStringLiteral("lastActivated")).toDouble());
    return is_open && instance.pid > 0 && instance.port != 0;
}

//---------------------------------------------------------------------------------------------------------------------
QList<McpInstance> McpInstanceRegistry::instances() const
{
    QList<McpInstance> result;
    const QDir dir(m_directory);
    const QStringList files = dir.entryList(QStringList() << QStringLiteral("*.json"), QDir::Files);
    for (const QString &name : files)
    {
        McpInstance instance;
        if (readInstance(dir.filePath(name), instance))
        {
            if (processExists(instance.pid))
            {
                result.append(instance);
            }
            else
            {
                QFile::remove(dir.filePath(name));   // left behind by a crashed window
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const McpInstance &a, const McpInstance &b) { return a.pid < b.pid; });
    return result;
}

//---------------------------------------------------------------------------------------------------------------------
bool McpInstanceRegistry::processExists(qint64 pid)
{
#if defined(Q_OS_WIN)
    bool is_alive = false;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (process != nullptr)
    {
        DWORD exit_code = 0;
        is_alive = GetExitCodeProcess(process, &exit_code) && exit_code == STILL_ACTIVE;
        CloseHandle(process);
    }
    return is_alive;
#else
    return ::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#endif
}
