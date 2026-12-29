/***************************************************************************
 **  @brief  Tests for the window routing of the MCP server (MCP).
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
#include "tst_mcprouter.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QtTest>

#include "../../libs/vmcp/mcpinstances.h"
#include "../../libs/vmcp/mcprouter.h"
#include "../../libs/vmcp/mcpserver.h"
#include "../../libs/vmcp/mcptoolregistry.h"

namespace
{
const char *const token = "router-token";

/// A tool that tells which window ran it.
McpTool whoTool(const QString &window)
{
    McpTool tool;
    tool.name = QStringLiteral("who");
    tool.description = QStringLiteral("Names the window.");
    tool.input_schema = QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}};
    tool.read_only = true;
    tool.handler = [window](const QJsonObject &arguments)
    {
        return McpToolResult::ok(QStringLiteral("window %1").arg(window),
                                 QJsonObject{{QStringLiteral("window"), window},
                                             {QStringLiteral("pattern"), arguments.value(QStringLiteral("pattern"))}});
    };
    return tool;
}

/// The pid of a process that has just ended.
qint64 deadPid()
{
    QProcess process;
    process.start(QStringLiteral("true"), QStringList());
    const qint64 pid = process.processId();
    process.waitForFinished(5000);
    return pid;
}

McpInstance instance(quint16 port, const QString &file, const QString &title, qint64 activated)
{
    McpInstance result;
    result.port = port;
    result.pattern_file = file;
    result.title = title;
    result.last_activated = activated;
    return result;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::instancesArePublishedAndRemoved()
{
    QTemporaryDir dir;
    McpInstanceRegistry registry(dir.path());
    QVERIFY(registry.instances().isEmpty());
    QVERIFY(registry.publish(instance(4000, QStringLiteral("/a/skirt.val"), QStringLiteral("skirt"), 5)));
    QList<McpInstance> list = registry.instances();
    QCOMPARE(list.size(), 1);
    QCOMPARE(list.first().pid, registry.pid());
    QCOMPARE(list.first().port, quint16(4000));
    QCOMPARE(list.first().pattern_file, QStringLiteral("/a/skirt.val"));
    QCOMPARE(list.first().last_activated, qint64(5));
    registry.remove();
    QVERIFY(registry.instances().isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::instancesOfDeadProcessesAreDropped()
{
    QTemporaryDir dir;
    const qint64 dead = deadPid();
    QVERIFY(dead > 0);
    McpInstanceRegistry ghost(dir.path(), dead);
    QVERIFY(ghost.publish(instance(4001, QString(), QStringLiteral("ghost"), 1)));
    McpInstanceRegistry registry(dir.path());
    QVERIFY(registry.publish(instance(4002, QString(), QStringLiteral("alive"), 2)));
    const QList<McpInstance> list = registry.instances();
    QCOMPARE(list.size(), 1);
    QCOMPARE(list.first().title, QStringLiteral("alive"));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("%1.json").arg(dead))));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::noPatternMeansTheWindowUsedLast()
{
    QTemporaryDir dir;
    const qint64 other_pid = QCoreApplication::applicationPid();   // a live process stands in for the other window
    McpInstanceRegistry first(dir.path());
    McpInstanceRegistry second(dir.path(), 1);                      // pid 1 always exists
    QVERIFY(first.publish(instance(4000, QStringLiteral("/a.val"), QStringLiteral("a"), 10)));
    QVERIFY(second.publish(instance(4001, QStringLiteral("/b.val"), QStringLiteral("b"), 20)));
    McpToolRegistry local;
    McpRouter router(&local, &first, []() { return QString::fromLatin1(token); });
    McpRouter::Target target = router.resolve(QString());
    QVERIFY(target.is_ok);
    QCOMPARE(target.instance.pid, qint64(1));
    QVERIFY(first.publish(instance(4000, QStringLiteral("/a.val"), QStringLiteral("a"), 30)));
    target = router.resolve(QString());
    QCOMPARE(target.instance.pid, other_pid);
    second.remove();
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::aPatternIsFoundByIdFileOrTitle()
{
    QTemporaryDir dir;
    McpInstanceRegistry first(dir.path());
    McpInstanceRegistry second(dir.path(), 1);
    QVERIFY(first.publish(instance(4000, QStringLiteral("/x/skirt.val"), QStringLiteral("Skirt"), 10)));
    QVERIFY(second.publish(instance(4001, QString(), QStringLiteral("untitled"), 20)));
    McpToolRegistry local;
    McpRouter router(&local, &first, []() { return QString::fromLatin1(token); });
    QCOMPARE(router.resolve(QStringLiteral("skirt.val")).instance.pid, first.pid());
    QCOMPARE(router.resolve(QStringLiteral("/x/skirt.val")).instance.pid, first.pid());
    QCOMPARE(router.resolve(QStringLiteral("SKIRT")).instance.pid, first.pid());
    QCOMPARE(router.resolve(QStringLiteral("untitled")).instance.pid, qint64(1));
    QCOMPARE(router.resolve(QString::number(first.pid())).instance.pid, first.pid());
    second.remove();
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::unknownOrAmbiguousPatternsAreErrors()
{
    QTemporaryDir dir;
    McpInstanceRegistry first(dir.path());
    McpInstanceRegistry second(dir.path(), 1);
    QVERIFY(first.publish(instance(4000, QStringLiteral("/x/dress.val"), QStringLiteral("dress"), 10)));
    QVERIFY(second.publish(instance(4001, QStringLiteral("/y/dress.val"), QStringLiteral("dress"), 20)));
    McpToolRegistry local;
    McpRouter router(&local, &first, []() { return QString::fromLatin1(token); });
    McpRouter::Target target = router.resolve(QStringLiteral("trousers"));
    QVERIFY(!target.is_ok);
    QVERIFY(target.error.contains(QStringLiteral("list_patterns")));
    target = router.resolve(QStringLiteral("dress.val"));
    QVERIFY(!target.is_ok);
    QVERIFY(target.error.contains(QStringLiteral("2 windows")));
    second.remove();
    first.remove();
    QVERIFY(!router.resolve(QString()).is_ok);   // no window at all
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::callsRunLocallyOrInTheOtherWindow()
{
    QTemporaryDir dir;
    McpToolRegistry local_tools;
    local_tools.registerTool(whoTool(QStringLiteral("local")));
    McpToolRegistry remote_tools;
    remote_tools.registerTool(whoTool(QStringLiteral("remote")));
    McpServer remote_server(&remote_tools);
    remote_server.setToken(QString::fromLatin1(token));
    QVERIFY2(remote_server.start(0), qPrintable(remote_server.errorString()));

    McpInstanceRegistry self(dir.path());
    McpInstanceRegistry other(dir.path(), 1);
    QVERIFY(self.publish(instance(1, QStringLiteral("/a.val"), QStringLiteral("a"), 10)));
    QVERIFY(other.publish(instance(remote_server.port(), QStringLiteral("/b.val"), QStringLiteral("b"), 5)));
    McpRouter router(&local_tools, &self, []() { return QString::fromLatin1(token); });
    McpToolRegistry routed;
    router.populate(&routed);
    QStringList log;
    router.setLogger([&log](const QString &tool, const McpInstance &, bool is_error, bool is_local)
                     { log << QStringLiteral("%1 %2 %3").arg(tool).arg(is_error).arg(is_local); });

    McpToolResult result = routed.call(QStringLiteral("who"), QJsonObject());   // the newest window is this one
    QVERIFY(!result.is_error);
    QVERIFY(result.text.contains(QStringLiteral("window local")));
    QVERIFY(result.text.startsWith(QStringLiteral("[window")));   // two windows: the answer says which one

    result = routed.call(QStringLiteral("who"), QJsonObject{{QStringLiteral("pattern"), QStringLiteral("b.val")}});
    QVERIFY2(!result.is_error, qPrintable(result.text));
    QVERIFY(result.text.contains(QStringLiteral("window remote")));
    QCOMPARE(result.structured.toObject().value(QStringLiteral("window")).toString(), QStringLiteral("remote"));
    QVERIFY(!result.structured.toObject().contains(QStringLiteral("pattern")));   // not passed on to the tool
    QCOMPARE(log, (QStringList{QStringLiteral("who 0 1"), QStringLiteral("who 0 0")}));

    remote_server.stop();   // the window went away without cleaning up
    result = routed.call(QStringLiteral("who"), QJsonObject{{QStringLiteral("pattern"), QStringLiteral("b.val")}});
    QVERIFY(result.is_error);
    other.remove();
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::listPatternsDescribesTheWindows()
{
    QTemporaryDir dir;
    McpInstanceRegistry self(dir.path());
    McpInstanceRegistry other(dir.path(), 1);
    QVERIFY(self.publish(instance(4000, QStringLiteral("/a.val"), QStringLiteral("a"), 10)));
    QVERIFY(other.publish(instance(4001, QString(), QStringLiteral("b"), 20)));
    McpToolRegistry local;
    McpRouter router(&local, &self, []() { return QString::fromLatin1(token); });
    McpToolRegistry routed;
    router.populate(&routed);
    const McpToolResult result = routed.call(QStringLiteral("list_patterns"), QJsonObject());
    QVERIFY(!result.is_error);
    const QJsonArray windows = result.structured.toArray();
    QCOMPARE(windows.size(), 2);
    for (const QJsonValue &item : windows)   // ordered by pid; pid 1 is the "other" window
    {
        const QJsonObject window = item.toObject();
        const bool is_other = window.value(QStringLiteral("id")).toDouble() == 1;
        QCOMPARE(window.value(QStringLiteral("lastUsed")).toBool(), is_other);
        QCOMPARE(window.value(QStringLiteral("file")).toString(), is_other ? QString() : QStringLiteral("/a.val"));
    }
    other.remove();
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpRouter::toolSchemasGetThePatternArgument()
{
    QTemporaryDir dir;
    McpInstanceRegistry self(dir.path());
    McpToolRegistry local;
    local.registerTool(whoTool(QStringLiteral("local")));
    McpRouter router(&local, &self, []() { return QString::fromLatin1(token); });
    McpToolRegistry routed;
    router.populate(&routed);
    QStringList names;
    for (const McpTool &tool : routed.tools())
    {
        names << tool.name;
        if (tool.name == QLatin1String("who"))
        {
            QVERIFY(tool.input_schema.value(QStringLiteral("properties")).toObject()
                        .contains(QStringLiteral("pattern")));
        }
    }
    names.sort();
    QCOMPARE(names, (QStringList{QStringLiteral("list_patterns"), QStringLiteral("who")}));
}
