/***************************************************************************
 **  @brief  Tests of the saved Claude shell session.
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
#include "tst_claudesessionstore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include "claude_session_store.h"

namespace
{
const char *const question = "{\"type\":\"user\",\"sessionId\":\"19f0c97e-6d07-4809-8ac9-08a8c5bef891\"}\n";
const char *const reply = "{\"type\":\"assistant\",\"sessionId\":\"19f0c97e-6d07-4809-8ac9-08a8c5bef891\"}\n";

//---------------------------------------------------------------------------------------------------------------------
void write(const QString &name, const QByteArray &content)
{
    QFile file(name);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content), static_cast<qint64>(content.size()));
}

//---------------------------------------------------------------------------------------------------------------------
QByteArray read(const QString &name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_ClaudeSessionStore::theSessionFileLiesNextToThePattern()
{
    QCOMPARE(claude_session::sessionFile(QStringLiteral("/tmp/a b/shirt.v2.sm2d")),
             QStringLiteral("/tmp/a b/shirt.v2.claude.jsonl"));
    QVERIFY(claude_session::sessionFile(QString()).isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ClaudeSessionStore::theHooksRecordTheirInput()
{
#ifdef Q_OS_WIN
    QSKIP("The Claude shell panel, which installs the hooks, is not built on Windows.");
#endif
    QTemporaryDir dir;
    const QString hook_file = dir.filePath(QStringLiteral("it's a hook.json"));
    const QJsonObject hooks = QJsonDocument::fromJson(claude_session::hookSettings(hook_file))
                                  .object().value(QStringLiteral("hooks")).toObject();
    const QString command = hooks.value(QStringLiteral("Stop")).toArray().at(0).toObject()
                                .value(QStringLiteral("hooks")).toArray().at(0).toObject()
                                .value(QStringLiteral("command")).toString();

    QProcess shell;
    shell.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), command});
    shell.write("{\"transcript_path\":\"/somewhere/t.jsonl\"}");
    shell.closeWriteChannel();
    QVERIFY(shell.waitForFinished());
    QCOMPARE(shell.exitCode(), 0);
    QCOMPARE(claude_session::transcriptPath(read(hook_file)), QStringLiteral("/somewhere/t.jsonl"));
    QCOMPARE(hooks.value(QStringLiteral("SessionStart")).toArray().size(), 2);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ClaudeSessionStore::onlyASessionWithAReplyIsSaved()
{
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("source.jsonl"));
    const QString target = dir.filePath(QStringLiteral("shirt.claude.jsonl"));
    QString error;

    write(target, "saved before");
    write(source, question);
    QVERIFY(claude_session::save(source, target, error));
    QCOMPARE(read(target), QByteArray("saved before"));

    write(source, QByteArray(question) + reply);
    QVERIFY(claude_session::hasReply(source));
    QVERIFY(claude_session::save(source, target, error));
    QCOMPARE(read(target), QByteArray(question) + reply);
#ifndef Q_OS_WIN
    QVERIFY(!(QFile::permissions(target) & (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
#endif
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ClaudeSessionStore::aPrivateCopyIsResumed()
{
    QTemporaryDir dir;
    const QString saved = dir.filePath(QStringLiteral("shirt.claude.jsonl"));
    write(saved, QByteArray("{\"type\":\"mode\"}\n") + question + reply);

    QString error;
    const QString folder = dir.filePath(QStringLiteral("private"));
    const QString copy = claude_session::prepareResume(saved, folder, error);
    QCOMPARE(copy, folder + QStringLiteral("/19f0c97e-6d07-4809-8ac9-08a8c5bef891.jsonl"));
    QCOMPARE(read(copy), read(saved));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_ClaudeSessionStore::aForeignSessionIdIsRejected()
{
    QTemporaryDir dir;
    const QString saved = dir.filePath(QStringLiteral("shirt.claude.jsonl"));
    write(saved, "{\"type\":\"assistant\",\"sessionId\":\"../../escape\"}\n");

    QString error;
    QVERIFY(claude_session::prepareResume(saved, dir.filePath(QStringLiteral("private")), error).isEmpty());
    QVERIFY(!error.isEmpty());
}
