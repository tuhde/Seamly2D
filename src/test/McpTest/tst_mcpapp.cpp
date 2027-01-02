/***************************************************************************
 **  @file   tst_mcpapp.cpp
 **
 **  @brief  Tests of the MCP tools against the running application.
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


#include "tst_mcpapp.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcessEnvironment>
#include <QSettings>
#include <QTcpServer>
#include <QtMath>
#include <QtTest>

#include "mcptestclient.h"

namespace
{
const int startup_attempts = 300;
const int probe_timeout_ms = 2000;

bool isNear(double a, double b)
{
    return qAbs(a - b) <= 0.01;
}

QJsonObject textOf(const QJsonObject &result, QString &text)
{
    text = result.value(QStringLiteral("content")).toArray().at(0).toObject().value(QStringLiteral("text")).toString();
    return result.value(QStringLiteral("structuredContent")).toObject();
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
QString TST_McpApp::appBinary() const
{
    // <build>/src/test/McpTest/bin -> <build>/src/app/seamly2d/bin
    return QCoreApplication::applicationDirPath() + QStringLiteral("/../../../app/seamly2d/bin/seamly2d");
}

//---------------------------------------------------------------------------------------------------------------------
bool TST_McpApp::startApp()
{
    bool is_started = false;
    {
        QTcpServer probe;
        if (probe.listen(QHostAddress::LocalHost, 0))
        {
            m_port = probe.serverPort();
            is_started = true;
        }
    }
    const QString pattern = m_work_dir.path() + QStringLiteral("/blank.sm2d");
    is_started = is_started && QFile::copy(QStringLiteral(SRCDIR) + QStringLiteral("tst_mcpapp/blank.sm2d"), pattern);

    if (is_started)
    {
        // Settings of the test instance: no first-run welcome dialog (it would block the start).
        const QString settings_dir = m_data_dir.path() + QStringLiteral("/settings/Seamly2DTeam");
        QDir().mkpath(settings_dir);
        QDir().mkpath(m_data_dir.path() + QStringLiteral("/logs/seamly2d"));
        QSettings settings(settings_dir + QStringLiteral("/qt6_seamly2d.ini"), QSettings::IniFormat);
        settings.setValue(QStringLiteral("configuration/showWelcome"), true);
        settings.sync();

        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("SEAMLY_DATA_DIR"), m_data_dir.path());
        environment.insert(QStringLiteral("SEAMLY_MCP"), QStringLiteral("1"));
        environment.insert(QStringLiteral("SEAMLY_MCP_PORT"), QString::number(m_port));
        environment.insert(QStringLiteral("SEAMLY_MCP_TOKEN"), m_token);
        environment.insert(QStringLiteral("SEAMLY_MCP_INSTANCE_DIR"), m_data_dir.path() + QStringLiteral("/windows"));
        environment.insert(QStringLiteral("SEAMLY_MCP_ASSUME_YES"), QStringLiteral("1"));   // no dialog to click
        environment.insert(QStringLiteral("LANG"), QStringLiteral("C"));
        environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
        m_app.reset(new QProcess());
        m_app->setProcessEnvironment(environment);
        m_app->setWorkingDirectory(m_work_dir.path());
        m_app->start(appBinary(), QStringList{pattern});
        is_started = m_app->waitForStarted(20000);
    }

    // Wait until the server answers and the pattern is loaded.
    bool is_ready = false;
    for (int i = 0; is_started && !is_ready && i < startup_attempts; ++i)
    {
        is_started = m_app->state() == QProcess::Running;
        if (is_started)
        {
            const QJsonObject result = tool(QStringLiteral("get_pattern_info"), QJsonObject(), probe_timeout_ms);
            is_ready = !result.isEmpty() && !result.value(QStringLiteral("isError")).toBool();
            if (!is_ready)
            {
                QTest::qWait(200);
            }
        }
    }
    return is_ready;
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::initTestCase()
{
    if (!QFileInfo::exists(appBinary()))
    {
        QSKIP(qPrintable(QStringLiteral("The program is not built (%1).").arg(appBinary())));
    }
    if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
    {
        QSKIP("No display. Run the tests under xvfb-run.");
    }
    QVERIFY(m_data_dir.isValid() && m_work_dir.isValid());
    QVERIFY2(startApp(), qPrintable(QStringLiteral("The program did not start or its MCP server did not answer.\n")
                                    + QString::fromUtf8(m_app ? m_app->readAllStandardError() : QByteArray())));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::cleanupTestCase()
{
    if (m_app && m_app->state() != QProcess::NotRunning)
    {
        m_app->terminate();
        if (!m_app->waitForFinished(5000))
        {
            m_app->kill();
            m_app->waitForFinished(5000);
        }
    }
    m_app.reset();
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject TST_McpApp::tool(const QString &name, const QJsonObject &arguments, int timeout_ms)
{
    const QJsonObject message{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                              {QStringLiteral("id"), 1},
                              {QStringLiteral("method"), QStringLiteral("tools/call")},
                              {QStringLiteral("params"), QJsonObject{{QStringLiteral("name"), name},
                                                                     {QStringLiteral("arguments"), arguments}}}};
    return rpc(m_port, m_token, message, timeout_ms).json().value(QStringLiteral("result")).toObject();
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject TST_McpApp::ok(const QString &name, const QJsonObject &arguments)
{
    const QJsonObject result = tool(name, arguments);
    QString text;
    const QJsonObject structured = textOf(result, text);
    [&]() { QVERIFY2(!result.isEmpty() && !result.value(QStringLiteral("isError")).toBool(), qPrintable(text)); }();
    return structured;
}

//---------------------------------------------------------------------------------------------------------------------
QString TST_McpApp::fails(const QString &name, const QJsonObject &arguments)
{
    const QJsonObject result = tool(name, arguments);
    QString text;
    textOf(result, text);
    [&]() { QVERIFY2(result.value(QStringLiteral("isError")).toBool(),
                     qPrintable(QStringLiteral("%1 should have failed but said: %2").arg(name, text))); }();
    return text;
}

//---------------------------------------------------------------------------------------------------------------------
QJsonObject TST_McpApp::point(const QString &name)
{
    const QJsonArray objects = ok(QStringLiteral("list_objects"), QJsonObject{{QStringLiteral("name_contains"), name}})
                                   .value(QStringLiteral("objects")).toArray();
    QJsonObject found;
    for (const QJsonValue &value : objects)
    {
        if (value.toObject().value(QStringLiteral("name")).toString() == name)
        {
            found = value.toObject();
        }
    }
    return found;
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::patternInfoDescribesThePattern()
{
    const QJsonObject info = ok(QStringLiteral("get_pattern_info"));
    QCOMPARE(info.value(QStringLiteral("unit")).toString(), QStringLiteral("cm"));
    QCOMPARE(info.value(QStringLiteral("activeDraftBlock")).toString(), QStringLiteral("Pattern piece 1"));
    QCOMPARE(info.value(QStringLiteral("draftBlocks")).toArray().size(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::listObjectsShowsTheBasePoint()
{
    const QJsonObject base = point(QStringLiteral("A"));
    QVERIFY(!base.isEmpty());
    QVERIFY(base.value(QStringLiteral("id")).toInt() > 0);
    fails(QStringLiteral("list_objects"), QJsonObject{{QStringLiteral("ids"), QStringLiteral("not an array")}});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::listVariablesAnswers()
{
    const QJsonObject variables = ok(QStringLiteral("list_variables"));
    QCOMPARE(variables.value(QStringLiteral("unit")).toString(), QStringLiteral("cm"));
    QVERIFY(variables.contains(QStringLiteral("variables")));
    QVERIFY(variables.contains(QStringLiteral("measurements")));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::addEndLinePoint()
{
    const QJsonObject base = point(QStringLiteral("A"));
    const QJsonObject added = ok(QStringLiteral("add_point"),
                                 QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                             {QStringLiteral("name"), QStringLiteral("B")},
                                             {QStringLiteral("base_point_id"), base.value(QStringLiteral("id"))},
                                             {QStringLiteral("length"), QStringLiteral("10")},
                                             {QStringLiteral("angle"), QStringLiteral("0")}});
    QCOMPARE(added.value(QStringLiteral("name")).toString(), QStringLiteral("B"));
    QVERIFY(isNear(added.value(QStringLiteral("x")).toDouble() - base.value(QStringLiteral("x")).toDouble(), 10.0));
    QVERIFY(isNear(added.value(QStringLiteral("y")).toDouble(), base.value(QStringLiteral("y")).toDouble()));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::addAlongLinePoint()
{
    const QJsonObject a = point(QStringLiteral("A"));
    const QJsonObject b = point(QStringLiteral("B"));
    QVERIFY(!b.isEmpty());
    const QJsonObject added = ok(QStringLiteral("add_point"),
                                 QJsonObject{{QStringLiteral("type"), QStringLiteral("alongLine")},
                                             {QStringLiteral("name"), QStringLiteral("C")},
                                             {QStringLiteral("base_point_id"), a.value(QStringLiteral("id"))},
                                             {QStringLiteral("second_point_id"), b.value(QStringLiteral("id"))},
                                             {QStringLiteral("length"), QStringLiteral("CurrentLength/2")}});
    QVERIFY(isNear(added.value(QStringLiteral("x")).toDouble() - a.value(QStringLiteral("x")).toDouble(), 5.0));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::addPointRejectsBadInput()
{
    const int base_id = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int before = ok(QStringLiteral("get_pattern_info")).value(QStringLiteral("geometricObjects")).toInt();
    fails(QStringLiteral("add_point"), QJsonObject{{QStringLiteral("type"), QStringLiteral("nonsense")}});
    QVERIFY(fails(QStringLiteral("add_point"), QJsonObject{{QStringLiteral("name"), QStringLiteral("C")}})
                .startsWith(QStringLiteral("'type' is missing.")));
    fails(QStringLiteral("add_point"), QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                                   {QStringLiteral("base_point_id"), 9999},
                                                   {QStringLiteral("length"), QStringLiteral("10")},
                                                   {QStringLiteral("angle"), QStringLiteral("0")}});
    fails(QStringLiteral("add_point"), QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                                   {QStringLiteral("base_point_id"), base_id},
                                                   {QStringLiteral("length"), QStringLiteral("2*(")},
                                                   {QStringLiteral("angle"), QStringLiteral("0")}});
    fails(QStringLiteral("add_point"), QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                                   {QStringLiteral("name"), QStringLiteral("B")},
                                                   {QStringLiteral("base_point_id"), base_id},
                                                   {QStringLiteral("length"), QStringLiteral("1")},
                                                   {QStringLiteral("angle"), QStringLiteral("0")}});
    QCOMPARE(ok(QStringLiteral("get_pattern_info")).value(QStringLiteral("geometricObjects")).toInt(), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::addLineDrawsOnce()
{
    const int b = point(QStringLiteral("B")).value(QStringLiteral("id")).toInt();
    const int c = point(QStringLiteral("C")).value(QStringLiteral("id")).toInt();
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    // The endLine point B already draws a line to A.
    fails(QStringLiteral("add_line"), QJsonObject{{QStringLiteral("first_point_id"), a},
                                                  {QStringLiteral("second_point_id"), b}});
    fails(QStringLiteral("add_line"), QJsonObject{{QStringLiteral("first_point_id"), b},
                                                  {QStringLiteral("second_point_id"), b}});
    const QJsonObject line = ok(QStringLiteral("add_line"), QJsonObject{{QStringLiteral("first_point_id"), c},
                                                                        {QStringLiteral("second_point_id"), b}});
    QVERIFY(line.value(QStringLiteral("id")).toInt() > 0);
    fails(QStringLiteral("add_line"), QJsonObject{{QStringLiteral("first_point_id"), b},
                                                  {QStringLiteral("second_point_id"), c}});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::addCurvesOfEveryType()
{
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int b = point(QStringLiteral("B")).value(QStringLiteral("id")).toInt();
    const int c = point(QStringLiteral("C")).value(QStringLiteral("id")).toInt();
    const int before = ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt();

    // Handles along the chord make the spline a straight line of the chord length (10).
    const QJsonObject spline = ok(QStringLiteral("add_curve"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("spline")},
                                              {QStringLiteral("start_point_id"), a},
                                              {QStringLiteral("end_point_id"), b},
                                              {QStringLiteral("angle1"), QStringLiteral("0")},
                                              {QStringLiteral("angle2"), QStringLiteral("180")},
                                              {QStringLiteral("length1"), QStringLiteral("3")},
                                              {QStringLiteral("length2"), QStringLiteral("3")}});
    QVERIFY(spline.value(QStringLiteral("id")).toInt() > 0);
    QVERIFY(isNear(spline.value(QStringLiteral("length")).toDouble(), 10.0));

    const QJsonObject bezier = ok(QStringLiteral("add_curve"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("cubicBezier")},
                                              {QStringLiteral("start_point_id"), a},
                                              {QStringLiteral("control1_point_id"), c},
                                              {QStringLiteral("control2_point_id"), c},
                                              {QStringLiteral("end_point_id"), b}});
    QVERIFY(bezier.value(QStringLiteral("id")).toInt() > 0);

    const QJsonObject path = ok(QStringLiteral("add_curve"),
                                QJsonObject{{QStringLiteral("type"), QStringLiteral("path")},
                                            {QStringLiteral("points"), QJsonArray{a, c, b}}});
    QVERIFY(path.value(QStringLiteral("id")).toInt() > 0);
    QCOMPARE(path.value(QStringLiteral("points")).toInt(), 3);
    QVERIFY(isNear(path.value(QStringLiteral("length")).toDouble(), 10.0));

    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before + 3);
    // Undo removes the curves; redo brings them back (and leaves the redo stack empty for the other tests).
    ok(QStringLiteral("undo"), QJsonObject{{QStringLiteral("steps"), 3}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before);
    ok(QStringLiteral("redo"), QJsonObject{{QStringLiteral("steps"), 3}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before + 3);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::addArcs()
{
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int before = ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt();

    // A quarter of a circle with radius 5: 5 * pi / 2.
    const QJsonObject arc = ok(QStringLiteral("add_arc"),
                               QJsonObject{{QStringLiteral("center_point_id"), a},
                                           {QStringLiteral("radius"), QStringLiteral("5")},
                                           {QStringLiteral("start_angle"), QStringLiteral("0")},
                                           {QStringLiteral("end_angle"), QStringLiteral("90")}});
    QVERIFY(isNear(arc.value(QStringLiteral("length")).toDouble(), 5.0 * M_PI / 2.0));

    const QJsonObject ellipse = ok(QStringLiteral("add_elliptical_arc"),
                                   QJsonObject{{QStringLiteral("center_point_id"), a},
                                               {QStringLiteral("radius1"), QStringLiteral("6")},
                                               {QStringLiteral("radius2"), QStringLiteral("3")},
                                               {QStringLiteral("start_angle"), QStringLiteral("0")},
                                               {QStringLiteral("end_angle"), QStringLiteral("90")}});
    QVERIFY(ellipse.value(QStringLiteral("length")).toDouble() > 0.0);

    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before + 2);
    ok(QStringLiteral("undo"), QJsonObject{{QStringLiteral("steps"), 2}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before);
    ok(QStringLiteral("redo"), QJsonObject{{QStringLiteral("steps"), 2}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before + 2);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::curveToolsRejectBadInput()
{
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int b = point(QStringLiteral("B")).value(QStringLiteral("id")).toInt();
    const int before = ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt();

    fails(QStringLiteral("add_curve"), QJsonObject{{QStringLiteral("type"), QStringLiteral("nonsense")}});
    fails(QStringLiteral("add_curve"), QJsonObject{{QStringLiteral("type"), QStringLiteral("spline")},
                                                   {QStringLiteral("start_point_id"), a},
                                                   {QStringLiteral("end_point_id"), a},
                                                   {QStringLiteral("angle1"), QStringLiteral("0")},
                                                   {QStringLiteral("angle2"), QStringLiteral("180")},
                                                   {QStringLiteral("length1"), QStringLiteral("3")},
                                                   {QStringLiteral("length2"), QStringLiteral("3")}});
    fails(QStringLiteral("add_curve"), QJsonObject{{QStringLiteral("type"), QStringLiteral("spline")},
                                                   {QStringLiteral("start_point_id"), a},
                                                   {QStringLiteral("end_point_id"), b},
                                                   {QStringLiteral("angle1"), QStringLiteral("0")},
                                                   {QStringLiteral("angle2"), QStringLiteral("2*(")},
                                                   {QStringLiteral("length1"), QStringLiteral("3")},
                                                   {QStringLiteral("length2"), QStringLiteral("3")}});
    fails(QStringLiteral("add_curve"), QJsonObject{{QStringLiteral("type"), QStringLiteral("path")},
                                                   {QStringLiteral("points"), QJsonArray{a, b}}});
    fails(QStringLiteral("add_curve"), QJsonObject{{QStringLiteral("type"), QStringLiteral("path")},
                                                   {QStringLiteral("points"), QJsonArray{a, b, a}}});
    fails(QStringLiteral("add_arc"), QJsonObject{{QStringLiteral("center_point_id"), a},
                                                 {QStringLiteral("radius"), QStringLiteral("0")},
                                                 {QStringLiteral("start_angle"), QStringLiteral("0")},
                                                 {QStringLiteral("end_angle"), QStringLiteral("90")}});
    fails(QStringLiteral("add_arc"), QJsonObject{{QStringLiteral("center_point_id"), 9999},
                                                 {QStringLiteral("radius"), QStringLiteral("5")},
                                                 {QStringLiteral("start_angle"), QStringLiteral("0")},
                                                 {QStringLiteral("end_angle"), QStringLiteral("90")}});
    fails(QStringLiteral("add_elliptical_arc"), QJsonObject{{QStringLiteral("center_point_id"), a},
                                                            {QStringLiteral("radius1"), QStringLiteral("5")},
                                                            {QStringLiteral("radius2"), QStringLiteral("-1")},
                                                            {QStringLiteral("start_angle"), QStringLiteral("0")},
                                                            {QStringLiteral("end_angle"), QStringLiteral("90")}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::undoAndRedoStepThroughTheStack()
{
    const int before = ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt();
    const QJsonObject undone = ok(QStringLiteral("undo"), QJsonObject{{QStringLiteral("steps"), 2}});
    QCOMPARE(undone.value(QStringLiteral("steps")).toArray().size(), 2);
    QVERIFY(undone.value(QStringLiteral("steps")).toArray().at(0).toString().startsWith(QStringLiteral("MCP: ")));
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before - 2);
    ok(QStringLiteral("redo"), QJsonObject{{QStringLiteral("steps"), 2}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before);
    fails(QStringLiteral("undo"), QJsonObject{{QStringLiteral("steps"), 0}});
    fails(QStringLiteral("redo"), QJsonObject{{QStringLiteral("steps"), 50}});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::deleteObjectRemovesUnusedObjects()
{
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int b = point(QStringLiteral("B")).value(QStringLiteral("id")).toInt();
    const int before = ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt();
    const int extra = ok(QStringLiteral("add_point"),
                         QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                     {QStringLiteral("name"), QStringLiteral("D")},
                                     {QStringLiteral("base_point_id"), a},
                                     {QStringLiteral("length"), QStringLiteral("3")},
                                     {QStringLiteral("angle"), QStringLiteral("90")}})
                          .value(QStringLiteral("id")).toInt();
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before + 1);

    // Objects that are still needed, the base point and unknown ids are refused and nothing changes.
    fails(QStringLiteral("delete_object"), QJsonObject{{QStringLiteral("id"), a}});
    fails(QStringLiteral("delete_object"), QJsonObject{{QStringLiteral("id"), b}});
    fails(QStringLiteral("delete_object"), QJsonObject{{QStringLiteral("id"), 9999}});
    fails(QStringLiteral("delete_object"), QJsonObject{{QStringLiteral("id"), QStringLiteral("x")}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before + 1);

    ok(QStringLiteral("delete_object"), QJsonObject{{QStringLiteral("id"), extra}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before);
    QVERIFY(point(QStringLiteral("D")).isEmpty());

    // Undo restores it; redo deletes it again (and leaves the redo stack empty for the other tests).
    ok(QStringLiteral("undo"));
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before + 1);
    QVERIFY(!point(QStringLiteral("D")).isEmpty());
    ok(QStringLiteral("redo"));
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before);
}

namespace
{
/// Arguments of an `update_object` call that sets one property of the object `id`.
QJsonObject change(int id, const char *key, const QJsonValue &value)
{
    return QJsonObject{{QStringLiteral("id"), id}, {QLatin1String(key), value}};
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::updateObjectChangesAndValidates()
{
    const QJsonObject a = point(QStringLiteral("A"));
    const int a_id = a.value(QStringLiteral("id")).toInt();
    const int e_id = ok(QStringLiteral("add_point"),
                        QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                    {QStringLiteral("name"), QStringLiteral("E")},
                                    {QStringLiteral("base_point_id"), a_id},
                                    {QStringLiteral("length"), QStringLiteral("4")},
                                    {QStringLiteral("angle"), QStringLiteral("0")}})
                         .value(QStringLiteral("id")).toInt();
    const int f_id = ok(QStringLiteral("add_point"),
                        QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                    {QStringLiteral("name"), QStringLiteral("F")},
                                    {QStringLiteral("base_point_id"), e_id},
                                    {QStringLiteral("length"), QStringLiteral("1")},
                                    {QStringLiteral("angle"), QStringLiteral("0")}})
                         .value(QStringLiteral("id")).toInt();

    // The change moves the point and everything that depends on it.
    const QJsonObject changed = ok(QStringLiteral("update_object"),
                                   change(e_id, "length", QStringLiteral("6")));
    QVERIFY(isNear(changed.value(QStringLiteral("x")).toDouble() - a.value(QStringLiteral("x")).toDouble(), 6.0));
    QVERIFY(isNear(point(QStringLiteral("F")).value(QStringLiteral("x")).toDouble()
                       - a.value(QStringLiteral("x")).toDouble(), 7.0));
    ok(QStringLiteral("update_object"), change(e_id, "name", QStringLiteral("E2")));
    QVERIFY(!point(QStringLiteral("E2")).isEmpty());
    QVERIFY(point(QStringLiteral("E")).isEmpty());

    // Bad input is refused and changes nothing.
    fails(QStringLiteral("update_object"), QJsonObject{{QStringLiteral("id"), e_id}});
    fails(QStringLiteral("update_object"), change(e_id, "colour", QStringLiteral("red")));
    fails(QStringLiteral("update_object"), change(e_id, "name", QStringLiteral("A")));
    fails(QStringLiteral("update_object"), change(e_id, "name", QStringLiteral("")));
    fails(QStringLiteral("update_object"), change(e_id, "length", QStringLiteral("2*(")));
    fails(QStringLiteral("update_object"), change(e_id, "base_point_id", e_id));
    fails(QStringLiteral("update_object"), change(e_id, "base_point_id", f_id));
    fails(QStringLiteral("update_object"), change(a_id, "length", QStringLiteral("1")));   // a base point has none
    fails(QStringLiteral("update_object"), change(9999, "length", QStringLiteral("1")));
    QVERIFY(isNear(point(QStringLiteral("E2")).value(QStringLiteral("x")).toDouble()
                       - a.value(QStringLiteral("x")).toDouble(), 6.0));

    // Undo restores the old name and then the old length; redo repeats both.
    ok(QStringLiteral("undo"), QJsonObject{{QStringLiteral("steps"), 2}});
    QVERIFY(isNear(point(QStringLiteral("E")).value(QStringLiteral("x")).toDouble()
                       - a.value(QStringLiteral("x")).toDouble(), 4.0));
    ok(QStringLiteral("redo"), QJsonObject{{QStringLiteral("steps"), 2}});
    QVERIFY(isNear(point(QStringLiteral("E2")).value(QStringLiteral("x")).toDouble()
                       - a.value(QStringLiteral("x")).toDouble(), 6.0));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::variablesAreCreatedChangedAndDeleted()
{
    const auto value_of = [this](const QString &name)
    {
        double value = -1;
        const QJsonArray variables = ok(QStringLiteral("list_variables")).value(QStringLiteral("variables")).toArray();
        for (const QJsonValue &entry : variables)
        {
            if (entry.toObject().value(QStringLiteral("name")).toString() == name)
            {
                value = entry.toObject().value(QStringLiteral("value")).toDouble();
            }
        }
        return value;
    };
    const auto set = [this](const QString &name, const QString &formula)
    {
        return QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("formula"), formula}};
    };

    ok(QStringLiteral("set_variable"), set(QStringLiteral("base_v"), QStringLiteral("10")));
    QVERIFY(isNear(value_of(QStringLiteral("base_v")), 10.0));
    ok(QStringLiteral("set_variable"), set(QStringLiteral("double_v"), QStringLiteral("#base_v*2")));
    QVERIFY(isNear(value_of(QStringLiteral("double_v")), 20.0));

    // A change reaches the variables that use it.
    ok(QStringLiteral("set_variable"), set(QStringLiteral("base_v"), QStringLiteral("12")));
    QVERIFY(isNear(value_of(QStringLiteral("double_v")), 24.0));
    // Only the given properties change.
    ok(QStringLiteral("set_variable"), QJsonObject{{QStringLiteral("name"), QStringLiteral("base_v")},
                                                   {QStringLiteral("description"), QStringLiteral("test")}});
    QVERIFY(isNear(value_of(QStringLiteral("base_v")), 12.0));

    // Bad input changes nothing.
    fails(QStringLiteral("set_variable"), set(QStringLiteral("#bad"), QStringLiteral("1")));
    fails(QStringLiteral("set_variable"), set(QStringLiteral("new_v"), QString()));
    fails(QStringLiteral("set_variable"), set(QStringLiteral("new_v"), QStringLiteral("2*(")));
    fails(QStringLiteral("set_variable"), set(QStringLiteral("base_v"), QStringLiteral("#double_v")));
    fails(QStringLiteral("set_variable"), set(QStringLiteral("self_v"), QStringLiteral("#self_v")));
    QVERIFY(value_of(QStringLiteral("new_v")) < 0);
    QVERIFY(isNear(value_of(QStringLiteral("base_v")), 12.0));

    // A variable that is still used cannot be deleted; unused ones can, and undo brings them back.
    fails(QStringLiteral("delete_variable"), QJsonObject{{QStringLiteral("name"), QStringLiteral("base_v")}});
    fails(QStringLiteral("delete_variable"), QJsonObject{{QStringLiteral("name"), QStringLiteral("missing_v")}});
    ok(QStringLiteral("delete_variable"), QJsonObject{{QStringLiteral("name"), QStringLiteral("double_v")}});
    QVERIFY(value_of(QStringLiteral("double_v")) < 0);
    ok(QStringLiteral("undo"));
    QVERIFY(isNear(value_of(QStringLiteral("double_v")), 24.0));
    ok(QStringLiteral("redo"));
    ok(QStringLiteral("delete_variable"), QJsonObject{{QStringLiteral("name"), QStringLiteral("base_v")}});
    QVERIFY(value_of(QStringLiteral("base_v")) < 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::piecesAreCreatedChangedAndDeleted()
{
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int b = point(QStringLiteral("B")).value(QStringLiteral("id")).toInt();
    const int c = point(QStringLiteral("C")).value(QStringLiteral("id")).toInt();
    const int top = ok(QStringLiteral("add_point"),
                       QJsonObject{{QStringLiteral("type"), QStringLiteral("endLine")},
                                   {QStringLiteral("name"), QStringLiteral("T")},
                                   {QStringLiteral("base_point_id"), b},
                                   {QStringLiteral("length"), QStringLiteral("8")},
                                   {QStringLiteral("angle"), QStringLiteral("90")}})
                        .value(QStringLiteral("id")).toInt();
    QCOMPARE(ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray().size(), 0);

    // A right triangle with the legs 10 and 8 has the area 40 and the perimeter 10 + 8 + sqrt(164).
    const QJsonObject piece = ok(QStringLiteral("add_piece"),
                                 QJsonObject{{QStringLiteral("name"), QStringLiteral("Front")},
                                             {QStringLiteral("nodes"), QJsonArray{a, b, top}}});
    const int piece_id = piece.value(QStringLiteral("id")).toInt();
    QVERIFY(piece_id > 0);
    QVERIFY(isNear(piece.value(QStringLiteral("area")).toDouble(), 40.0));
    QVERIFY(isNear(piece.value(QStringLiteral("perimeter")).toDouble(), 18.0 + std::sqrt(164.0)));
    QCOMPARE(ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray().size(), 1);

    // Bad input creates nothing.
    fails(QStringLiteral("add_piece"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Front")},
                                                   {QStringLiteral("nodes"), QJsonArray{a, b, top}}});
    fails(QStringLiteral("add_piece"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Line")},
                                                   {QStringLiteral("nodes"), QJsonArray{a, b, c}}});
    fails(QStringLiteral("add_piece"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Few")},
                                                   {QStringLiteral("nodes"), QJsonArray{a, b}}});
    fails(QStringLiteral("add_piece"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Twice")},
                                                   {QStringLiteral("nodes"), QJsonArray{a, b, b}}});
    fails(QStringLiteral("add_piece"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Unknown")},
                                                   {QStringLiteral("nodes"), QJsonArray{a, b, 9999}}});
    fails(QStringLiteral("add_piece"), QJsonObject{{QStringLiteral("nodes"), QJsonArray{a, b, top}}});
    QCOMPARE(ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray().size(), 1);

    // Properties change; invalid ones are refused.
    const QJsonObject changed = ok(QStringLiteral("update_piece"),
                                   QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                               {QStringLiteral("name"), QStringLiteral("Back")},
                                               {QStringLiteral("quantity"), 2},
                                               {QStringLiteral("on_fold"), true}});
    QCOMPARE(changed.value(QStringLiteral("name")).toString(), QStringLiteral("Back"));
    QCOMPARE(changed.value(QStringLiteral("quantity")).toInt(), 2);
    QVERIFY(changed.value(QStringLiteral("onFold")).toBool());
    fails(QStringLiteral("update_piece"), QJsonObject{{QStringLiteral("piece_id"), piece_id}});
    fails(QStringLiteral("update_piece"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                      {QStringLiteral("quantity"), 0}});
    fails(QStringLiteral("update_piece"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                      {QStringLiteral("colour"), QStringLiteral("red")}});
    fails(QStringLiteral("update_piece"), QJsonObject{{QStringLiteral("piece_id"), 9999},
                                                      {QStringLiteral("name"), QStringLiteral("X")}});

    // Delete; undo brings the piece back; redo deletes it again.
    ok(QStringLiteral("delete_piece"), QJsonObject{{QStringLiteral("id"), piece_id}});
    QCOMPARE(ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray().size(), 0);
    fails(QStringLiteral("delete_piece"), QJsonObject{{QStringLiteral("id"), piece_id}});
    ok(QStringLiteral("undo"));
    QCOMPARE(ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray().size(), 1);
    ok(QStringLiteral("redo"));
    QCOMPARE(ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray().size(), 0);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::pieceDetailsGrainlineAnchorAndInternalPath()
{
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int b = point(QStringLiteral("B")).value(QStringLiteral("id")).toInt();
    const int c = point(QStringLiteral("C")).value(QStringLiteral("id")).toInt();
    const int top = point(QStringLiteral("T")).value(QStringLiteral("id")).toInt();
    const int piece_id = ok(QStringLiteral("add_piece"),
                            QJsonObject{{QStringLiteral("name"), QStringLiteral("Detail")},
                                        {QStringLiteral("nodes"), QJsonArray{a, b, top}}})
                             .value(QStringLiteral("id")).toInt();
    const auto piece = [this, piece_id]()
    {
        const QJsonArray pieces = ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray();
        QJsonObject found;
        for (const QJsonValue &entry : pieces)
        {
            if (entry.toObject().value(QStringLiteral("id")).toInt() == piece_id)
            {
                found = entry.toObject();
            }
        }
        return found;
    };

    // The grainline: a default one is vertical and 60 % of the height (8 * 0.6 = 4.8); it can be set and hidden.
    QVERIFY(!piece().value(QStringLiteral("grainline")).toObject().value(QStringLiteral("visible")).toBool());
    ok(QStringLiteral("set_grainline"), QJsonObject{{QStringLiteral("piece_id"), piece_id}});
    const QJsonObject grainline = piece().value(QStringLiteral("grainline")).toObject();
    QVERIFY(grainline.value(QStringLiteral("visible")).toBool());
    QVERIFY(isNear(grainline.value(QStringLiteral("length")).toString().toDouble(), 4.8));
    ok(QStringLiteral("set_grainline"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                    {QStringLiteral("angle"), QStringLiteral("45")},
                                                    {QStringLiteral("length"), QStringLiteral("3")},
                                                    {QStringLiteral("arrows"), QStringLiteral("top")}});
    QVERIFY(isNear(piece().value(QStringLiteral("grainline")).toObject().value(QStringLiteral("length"))
                       .toString().toDouble(), 3.0));
    fails(QStringLiteral("set_grainline"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                       {QStringLiteral("arrows"), QStringLiteral("left")}});
    fails(QStringLiteral("set_grainline"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                       {QStringLiteral("length"), QStringLiteral("0")}});
    fails(QStringLiteral("set_grainline"), QJsonObject{{QStringLiteral("piece_id"), 9999}});
    ok(QStringLiteral("set_grainline"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                    {QStringLiteral("visible"), false}});
    QVERIFY(!piece().value(QStringLiteral("grainline")).toObject().value(QStringLiteral("visible")).toBool());

    // An anchor point is a point of the drawing that the piece carries along; each point only once.
    QCOMPARE(piece().value(QStringLiteral("anchorPoints")).toArray().size(), 0);
    ok(QStringLiteral("add_anchor_point"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                       {QStringLiteral("point_id"), c}});
    QCOMPARE(piece().value(QStringLiteral("anchorPoints")).toArray().size(), 1);
    fails(QStringLiteral("add_anchor_point"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                          {QStringLiteral("point_id"), c}});
    fails(QStringLiteral("add_anchor_point"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                          {QStringLiteral("point_id"), 9999}});

    // An internal path runs inside the piece through the given points.
    QCOMPARE(piece().value(QStringLiteral("internalPaths")).toInt(), 0);
    ok(QStringLiteral("add_internal_path"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                        {QStringLiteral("nodes"), QJsonArray{c, top}},
                                                        {QStringLiteral("name"), QStringLiteral("Fold")},
                                                        {QStringLiteral("line_type"), QStringLiteral("solid")}});
    QCOMPARE(piece().value(QStringLiteral("internalPaths")).toInt(), 1);
    fails(QStringLiteral("add_internal_path"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                           {QStringLiteral("nodes"), QJsonArray{c}}});
    fails(QStringLiteral("add_internal_path"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                           {QStringLiteral("nodes"), QJsonArray{c, c}}});
    fails(QStringLiteral("add_internal_path"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                           {QStringLiteral("nodes"), QJsonArray{c, top}},
                                                           {QStringLiteral("line_type"), QStringLiteral("wavy")}});
    QCOMPARE(piece().value(QStringLiteral("internalPaths")).toInt(), 1);

    // Undo takes the internal path away again; redo brings it back.
    ok(QStringLiteral("undo"));
    QCOMPARE(piece().value(QStringLiteral("internalPaths")).toInt(), 0);
    ok(QStringLiteral("redo"));
    QCOMPARE(piece().value(QStringLiteral("internalPaths")).toInt(), 1);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::notchesCornersAndLabels()
{
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int c = point(QStringLiteral("C")).value(QStringLiteral("id")).toInt();
    int piece_id = 0;
    const QJsonArray all = ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray();
    for (const QJsonValue &entry : all)
    {
        if (entry.toObject().value(QStringLiteral("name")).toString() == QStringLiteral("Detail"))
        {
            piece_id = entry.toObject().value(QStringLiteral("id")).toInt();
        }
    }
    QVERIFY(piece_id > 0);
    const auto piece = [this, piece_id]()
    {
        QJsonObject found;
        const QJsonArray pieces = ok(QStringLiteral("list_pieces")).value(QStringLiteral("pieces")).toArray();
        for (const QJsonValue &entry : pieces)
        {
            if (entry.toObject().value(QStringLiteral("id")).toInt() == piece_id)
            {
                found = entry.toObject();
            }
        }
        return found;
    };
    const auto args = [piece_id](int point_id)
    {
        return QJsonObject{{QStringLiteral("piece_id"), piece_id}, {QStringLiteral("point_id"), point_id}};
    };

    // Notches: added with defaults, changed, removed; only outline points can have one.
    QCOMPARE(piece().value(QStringLiteral("notches")).toArray().size(), 0);
    ok(QStringLiteral("set_notch"), args(a));
    QCOMPARE(piece().value(QStringLiteral("notches")).toArray().size(), 1);
    QJsonObject two_marks = args(a);
    two_marks.insert(QStringLiteral("type"), QStringLiteral("t"));
    two_marks.insert(QStringLiteral("count"), 2);
    ok(QStringLiteral("set_notch"), two_marks);
    const QJsonObject notch = piece().value(QStringLiteral("notches")).toArray().at(0).toObject();
    QCOMPARE(notch.value(QStringLiteral("type")).toString(), QStringLiteral("t"));
    QCOMPARE(notch.value(QStringLiteral("count")).toInt(), 2);
    fails(QStringLiteral("set_notch"), args(c));
    QJsonObject bad = args(a);
    bad.insert(QStringLiteral("type"), QStringLiteral("zigzag"));
    fails(QStringLiteral("set_notch"), bad);
    bad = args(a);
    bad.insert(QStringLiteral("count"), 4);
    fails(QStringLiteral("set_notch"), bad);
    bad = args(a);
    bad.insert(QStringLiteral("length"), -1);
    fails(QStringLiteral("set_notch"), bad);
    QJsonObject removal = args(a);
    removal.insert(QStringLiteral("notch"), false);
    ok(QStringLiteral("set_notch"), removal);
    QCOMPARE(piece().value(QStringLiteral("notches")).toArray().size(), 0);

    // Seam allowance corners need a seam allowance.
    QJsonObject corner = args(a);
    corner.insert(QStringLiteral("corner"), QStringLiteral("intersection"));
    corner.insert(QStringLiteral("width_before"), QStringLiteral("2"));
    fails(QStringLiteral("set_corner"), corner);
    ok(QStringLiteral("update_piece"), QJsonObject{{QStringLiteral("piece_id"), piece_id},
                                                   {QStringLiteral("seam_allowance"), true},
                                                   {QStringLiteral("seam_allowance_width"), QStringLiteral("1")}});
    ok(QStringLiteral("set_corner"), corner);
    const QJsonObject changed = piece().value(QStringLiteral("corners")).toArray().at(0).toObject();
    QCOMPARE(changed.value(QStringLiteral("corner")).toString(), QStringLiteral("intersection"));
    QCOMPARE(changed.value(QStringLiteral("widthBefore")).toString(), QStringLiteral("2"));
    QCOMPARE(changed.value(QStringLiteral("widthAfter")).toString(), QStringLiteral("default"));
    fails(QStringLiteral("set_corner"), args(a));
    bad = args(a);
    bad.insert(QStringLiteral("corner"), QStringLiteral("round"));
    fails(QStringLiteral("set_corner"), bad);
    bad = args(a);
    bad.insert(QStringLiteral("width_after"), QStringLiteral("-1"));
    fails(QStringLiteral("set_corner"), bad);
    bad = args(a);
    bad.insert(QStringLiteral("colour"), QStringLiteral("red"));
    fails(QStringLiteral("set_corner"), bad);
    fails(QStringLiteral("set_corner"), args(c));

    // Labels: switched on with a size and a position; bad input is refused.
    QJsonObject label{{QStringLiteral("piece_id"), piece_id}, {QStringLiteral("visible"), true},
                      {QStringLiteral("width"), QStringLiteral("6")}, {QStringLiteral("height"), QStringLiteral("3")},
                      {QStringLiteral("font_size"), 14}, {QStringLiteral("x"), QStringLiteral("3")},
                      {QStringLiteral("y"), QStringLiteral("2")}};
    ok(QStringLiteral("set_label"), label);
    const QJsonObject shown = piece().value(QStringLiteral("labels")).toObject().value(QStringLiteral("piece"))
                                  .toObject();
    QVERIFY(shown.value(QStringLiteral("visible")).toBool());
    QCOMPARE(shown.value(QStringLiteral("fontSize")).toInt(), 14);
    QVERIFY(isNear(shown.value(QStringLiteral("x")).toDouble(), 3.0));
    QVERIFY(isNear(shown.value(QStringLiteral("y")).toDouble(), 2.0));
    QVERIFY(!piece().value(QStringLiteral("labels")).toObject().value(QStringLiteral("pattern")).toObject()
                 .value(QStringLiteral("visible")).toBool());
    bad = QJsonObject{{QStringLiteral("piece_id"), piece_id}, {QStringLiteral("font_size"), 2}};
    fails(QStringLiteral("set_label"), bad);
    bad = QJsonObject{{QStringLiteral("piece_id"), piece_id}, {QStringLiteral("width"), QStringLiteral("0")}};
    fails(QStringLiteral("set_label"), bad);
    bad = QJsonObject{{QStringLiteral("piece_id"), piece_id}, {QStringLiteral("label"), QStringLiteral("other")}};
    fails(QStringLiteral("set_label"), bad);
    bad = QJsonObject{{QStringLiteral("piece_id"), piece_id}, {QStringLiteral("colour"), QStringLiteral("red")}};
    fails(QStringLiteral("set_label"), bad);
    ok(QStringLiteral("undo"));
    QVERIFY(!piece().value(QStringLiteral("labels")).toObject().value(QStringLiteral("piece")).toObject()
                 .value(QStringLiteral("visible")).toBool());
    ok(QStringLiteral("redo"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::draftBlocksAreAddedRenamedAndDeleted()
{
    const auto blocks = [this]() { return ok(QStringLiteral("get_pattern_info")).value(QStringLiteral("draftBlocks"))
                                              .toArray().size(); };
    const auto active = [this]() { return ok(QStringLiteral("get_pattern_info"))
                                              .value(QStringLiteral("activeDraftBlock")).toString(); };
    QCOMPARE(blocks(), 1);

    // A new block comes with its base point and becomes the active one.
    const QJsonObject added = ok(QStringLiteral("add_draft_block"),
                                 QJsonObject{{QStringLiteral("name"), QStringLiteral("Second")}});
    QCOMPARE(added.value(QStringLiteral("draftBlock")).toString(), QStringLiteral("Second"));
    QVERIFY(added.value(QStringLiteral("basePoint")).toObject().value(QStringLiteral("id")).toInt() > 0);
    QCOMPARE(blocks(), 2);
    QCOMPARE(active(), QStringLiteral("Second"));
    fails(QStringLiteral("add_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Second")}});
    fails(QStringLiteral("add_draft_block"), QJsonObject{{QStringLiteral("unit"), QStringLiteral("inch")}});
    fails(QStringLiteral("add_draft_block"), QJsonObject{{QStringLiteral("unit"), QStringLiteral("furlong")}});
    QCOMPARE(blocks(), 2);

    // Renaming keeps the active block.
    ok(QStringLiteral("rename_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Second")},
                                                         {QStringLiteral("new_name"), QStringLiteral("Third")}});
    QCOMPARE(active(), QStringLiteral("Third"));
    fails(QStringLiteral("rename_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Missing")},
                                                            {QStringLiteral("new_name"), QStringLiteral("X")}});
    fails(QStringLiteral("rename_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Third")},
                                                            {QStringLiteral("new_name"), QStringLiteral("Third")}});
    fails(QStringLiteral("rename_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Third")},
                                                            {QStringLiteral("new_name"),
                                                             QStringLiteral("Pattern piece 1")}});
    fails(QStringLiteral("rename_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Third")}});

    // Switching makes another block the active one.
    ok(QStringLiteral("switch_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Pattern piece 1")}});
    QCOMPARE(active(), QStringLiteral("Pattern piece 1"));
    ok(QStringLiteral("switch_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Third")}});
    QCOMPARE(active(), QStringLiteral("Third"));
    fails(QStringLiteral("switch_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Missing")}});
    fails(QStringLiteral("switch_draft_block"));

    // The block of the pieces cannot be deleted; the other one can, and undo restores it.
    fails(QStringLiteral("delete_draft_block"), QJsonObject{{QStringLiteral("name"),
                                                             QStringLiteral("Pattern piece 1")}});
    fails(QStringLiteral("delete_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Missing")}});
    ok(QStringLiteral("delete_draft_block"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Third")}});
    QCOMPARE(blocks(), 1);
    ok(QStringLiteral("undo"));
    QCOMPARE(blocks(), 2);
    ok(QStringLiteral("redo"));
    QCOMPARE(blocks(), 1);
    QCOMPARE(active(), QStringLiteral("Pattern piece 1"));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::groupsAreCreatedChangedFilledAndDeleted()
{
    const auto groups = [this]() { return ok(QStringLiteral("list_groups")).value(QStringLiteral("groups")).toArray(); };
    const auto named = [](const QJsonArray &list, const QString &name)
    {
        for (const QJsonValue &entry : list)
        {
            if (entry.toObject().value(QStringLiteral("name")).toString() == name)
            {
                return entry.toObject();
            }
        }
        return QJsonObject();
    };
    const QJsonValue base_id = point(QStringLiteral("A")).value(QStringLiteral("id"));
    QVERIFY(base_id.toInt() > 0);
    const QJsonArray base_ids{base_id};
    QCOMPARE(groups().size(), 0);

    // A group with a member, colour and line.
    const QJsonObject created = ok(QStringLiteral("add_group"),
                                   QJsonObject{{QStringLiteral("name"), QStringLiteral("Front")},
                                               {QStringLiteral("color"), QStringLiteral("darkRed")},
                                               {QStringLiteral("line_type"), QStringLiteral("dash")},
                                               {QStringLiteral("line_weight"), 0.5},
                                               {QStringLiteral("object_ids"), base_ids}});
    QCOMPARE(created.value(QStringLiteral("name")).toString(), QStringLiteral("Front"));
    QCOMPARE(created.value(QStringLiteral("objects")).toArray().size(), 1);
    QJsonObject front = named(groups(), QStringLiteral("Front"));
    QCOMPARE(front.value(QStringLiteral("color")).toString(), QStringLiteral("darkRed"));
    QCOMPARE(front.value(QStringLiteral("lineType")).toString(), QStringLiteral("dash"));
    QCOMPARE(front.value(QStringLiteral("lineWeight")).toString(), QStringLiteral("0.5"));
    QVERIFY(front.value(QStringLiteral("visible")).toBool());
    QCOMPARE(front.value(QStringLiteral("objects")).toArray().first().toObject().value(QStringLiteral("name"))
                 .toString(), QStringLiteral("A"));

    // Bad input.
    fails(QStringLiteral("add_group"));
    fails(QStringLiteral("add_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("front")}});
    fails(QStringLiteral("add_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("X")},
                                                   {QStringLiteral("color"), QStringLiteral("no-such-colour")}});
    fails(QStringLiteral("add_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("X")},
                                                   {QStringLiteral("line_type"), QStringLiteral("wavy")}});
    fails(QStringLiteral("add_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("X")},
                                                   {QStringLiteral("line_weight"), 0.77}});
    fails(QStringLiteral("add_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("X")},
                                                   {QStringLiteral("object_ids"), QJsonArray{99999}}});
    QCOMPARE(groups().size(), 1);

    // Members.
    ok(QStringLiteral("add_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Back")}});
    ok(QStringLiteral("add_to_group"), QJsonObject{{QStringLiteral("group"), QStringLiteral("Back")},
                                                   {QStringLiteral("object_ids"), base_ids}});
    QCOMPARE(named(groups(), QStringLiteral("Back")).value(QStringLiteral("objects")).toArray().size(), 1);
    fails(QStringLiteral("add_to_group"), QJsonObject{{QStringLiteral("group"), QStringLiteral("Back")},
                                                      {QStringLiteral("object_ids"), base_ids}});
    fails(QStringLiteral("add_to_group"), QJsonObject{{QStringLiteral("group"), QStringLiteral("Missing")},
                                                      {QStringLiteral("object_ids"), base_ids}});
    fails(QStringLiteral("add_to_group"), QJsonObject{{QStringLiteral("group"), QStringLiteral("Back")}});
    ok(QStringLiteral("remove_from_group"), QJsonObject{{QStringLiteral("group"), QStringLiteral("Back")},
                                                        {QStringLiteral("object_ids"), base_ids}});
    QCOMPARE(named(groups(), QStringLiteral("Back")).value(QStringLiteral("objects")).toArray().size(), 0);
    fails(QStringLiteral("remove_from_group"), QJsonObject{{QStringLiteral("group"), QStringLiteral("Back")},
                                                           {QStringLiteral("object_ids"), base_ids}});
    ok(QStringLiteral("undo"));   // puts the member back
    QCOMPARE(named(groups(), QStringLiteral("Back")).value(QStringLiteral("objects")).toArray().size(), 1);
    ok(QStringLiteral("undo"));   // takes it out again
    QCOMPARE(named(groups(), QStringLiteral("Back")).value(QStringLiteral("objects")).toArray().size(), 0);

    // Changing a group; a locked group only accepts unlocking.
    ok(QStringLiteral("update_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Back")},
                                                   {QStringLiteral("new_name"), QStringLiteral("Rear")},
                                                   {QStringLiteral("color"), QStringLiteral("blue")},
                                                   {QStringLiteral("visible"), false}});
    QJsonObject rear = named(groups(), QStringLiteral("Rear"));
    QCOMPARE(rear.value(QStringLiteral("color")).toString(), QStringLiteral("blue"));
    QVERIFY(!rear.value(QStringLiteral("visible")).toBool());
    fails(QStringLiteral("update_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Rear")},
                                                      {QStringLiteral("new_name"), QStringLiteral("Front")}});
    fails(QStringLiteral("update_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Rear")}});
    ok(QStringLiteral("update_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Rear")},
                                                   {QStringLiteral("locked"), true}});
    fails(QStringLiteral("update_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Rear")},
                                                      {QStringLiteral("visible"), true}});
    fails(QStringLiteral("delete_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Rear")}});
    ok(QStringLiteral("update_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Rear")},
                                                   {QStringLiteral("locked"), false},
                                                   {QStringLiteral("visible"), true}});
    QVERIFY(named(groups(), QStringLiteral("Rear")).value(QStringLiteral("visible")).toBool());
    ok(QStringLiteral("undo"));
    ok(QStringLiteral("undo"));
    ok(QStringLiteral("undo"));
    rear = named(groups(), QStringLiteral("Rear"));
    QVERIFY(rear.isEmpty());
    QVERIFY(!named(groups(), QStringLiteral("Back")).isEmpty());
    QVERIFY(named(groups(), QStringLiteral("Back")).value(QStringLiteral("visible")).toBool());

    // Deleting, and undo.
    ok(QStringLiteral("delete_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("front")}});
    QCOMPARE(groups().size(), 1);
    fails(QStringLiteral("delete_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Front")}});
    ok(QStringLiteral("undo"));
    front = named(groups(), QStringLiteral("Front"));
    QCOMPARE(front.value(QStringLiteral("objects")).toArray().size(), 1);
    ok(QStringLiteral("delete_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Front")}});
    ok(QStringLiteral("delete_group"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Back")}});
    QCOMPARE(groups().size(), 0);
    QVERIFY(!point(QStringLiteral("A")).isEmpty());   // the objects stay
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::savePatternWritesTheFile()
{
    const QString target = m_work_dir.path() + QStringLiteral("/saved");
    const QJsonObject saved = ok(QStringLiteral("save_pattern"), QJsonObject{{QStringLiteral("path"), target}});
    QCOMPARE(saved.value(QStringLiteral("path")).toString(), target + QStringLiteral(".sm2d"));
    QFile file(target + QStringLiteral(".sm2d"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray content = file.readAll();
    QVERIFY(content.contains("<pattern>"));
    QVERIFY(content.contains("Pattern piece 1"));
    QVERIFY(content.contains("Detail"));

    // Without a path the file the pattern now belongs to is written again.
    QVERIFY(ok(QStringLiteral("save_pattern")).value(QStringLiteral("replacedExistingFile")).toBool());
    fails(QStringLiteral("save_pattern"), QJsonObject{{QStringLiteral("path"), QStringLiteral("relative.sm2d")}});
    fails(QStringLiteral("save_pattern"), QJsonObject{{QStringLiteral("path"), target + QStringLiteral(".txt")}});
    fails(QStringLiteral("save_pattern"), QJsonObject{{QStringLiteral("path"),
                                                       m_work_dir.path() + QStringLiteral("/missing/x.sm2d")}});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::viewToolsZoomSwitchAndTakePictures()
{
    // The window can be zoomed, switched and photographed without changing the pattern.
    ok(QStringLiteral("fit_view"));
    ok(QStringLiteral("fit_view"), QJsonObject{{QStringLiteral("target"), QStringLiteral("block")}});
    fails(QStringLiteral("fit_view"), QJsonObject{{QStringLiteral("target"), QStringLiteral("nowhere")}});
    fails(QStringLiteral("fit_view"), QJsonObject{{QStringLiteral("target"), QStringLiteral("piece")}});
    fails(QStringLiteral("fit_view"), QJsonObject{{QStringLiteral("target"), QStringLiteral("piece")},
                                                  {QStringLiteral("piece_id"), 1}});

    const QJsonObject drawing = tool(QStringLiteral("screenshot"));
    QVERIFY(!drawing.value(QStringLiteral("isError")).toBool());
    bool has_image = false;
    const QJsonArray content = drawing.value(QStringLiteral("content")).toArray();
    for (const QJsonValue &part : content)
    {
        has_image = has_image || part.toObject().value(QStringLiteral("type")).toString() == QStringLiteral("image");
    }
    QVERIFY(has_image);
    ok(QStringLiteral("screenshot"), QJsonObject{{QStringLiteral("area"), QStringLiteral("window")},
                                                 {QStringLiteral("max_size"), 300}});
    fails(QStringLiteral("screenshot"), QJsonObject{{QStringLiteral("area"), QStringLiteral("moon")}});

    // The piece view needs a piece; the pattern of the test has one.
    ok(QStringLiteral("show_mode"), QJsonObject{{QStringLiteral("mode"), QStringLiteral("piece")}});
    ok(QStringLiteral("fit_view"));
    fails(QStringLiteral("fit_view"), QJsonObject{{QStringLiteral("target"), QStringLiteral("block")}});
    ok(QStringLiteral("screenshot"));
    ok(QStringLiteral("show_mode"), QJsonObject{{QStringLiteral("mode"), QStringLiteral("draft")}});
    fails(QStringLiteral("show_mode"), QJsonObject{{QStringLiteral("mode"), QStringLiteral("layout")}});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::exportLayoutWritesFiles()
{
    const QString folder = m_work_dir.path() + QStringLiteral("/export");
    const auto request = [&folder](const QString &format, const QString &mode)
    {
        return QJsonObject{{QStringLiteral("directory"), folder}, {QStringLiteral("name"), QStringLiteral("out")},
                           {QStringLiteral("format"), format}, {QStringLiteral("mode"), mode}};
    };

    // Pages with the pieces arranged on them, and every piece on its own.
    const QJsonObject layout = ok(QStringLiteral("export_layout"),
                                  request(QStringLiteral("svg"), QStringLiteral("layout")));
    QVERIFY(layout.value(QStringLiteral("pages")).toInt() >= 1);
    QVERIFY(!layout.value(QStringLiteral("files")).toArray().isEmpty());
    for (const QJsonValue &file : layout.value(QStringLiteral("files")).toArray())
    {
        QVERIFY(QFileInfo(file.toObject().value(QStringLiteral("path")).toString()).size() > 0);
    }
    const QJsonObject pieces = ok(QStringLiteral("export_layout"), request(QStringLiteral("pdf"),
                                                                        QStringLiteral("pieces")));
    bool has_pdf = false;
    for (const QJsonValue &file : pieces.value(QStringLiteral("files")).toArray())
    {
        has_pdf = has_pdf || file.toObject().value(QStringLiteral("path")).toString().endsWith(QStringLiteral(".pdf"));
    }
    QVERIFY(has_pdf);

    // A custom page and spacing work; wrong input is refused before anything is written.
    QJsonObject custom = request(QStringLiteral("svg"), QStringLiteral("layout"));
    custom.insert(QStringLiteral("paper_width"), 100);
    custom.insert(QStringLiteral("paper_height"), 150);
    custom.insert(QStringLiteral("paper_unit"), QStringLiteral("cm"));
    custom.insert(QStringLiteral("margin"), 1);
    custom.insert(QStringLiteral("gap"), 2);
    custom.insert(QStringLiteral("rotate"), true);
    ok(QStringLiteral("export_layout"), custom);
    QJsonObject tiny = custom;
    tiny.insert(QStringLiteral("paper_width"), 1);
    tiny.insert(QStringLiteral("paper_height"), 1);
    fails(QStringLiteral("export_layout"), tiny);
    const auto changed = [&request](const QString &key, const QJsonValue &value)
    {
        QJsonObject arguments = request(QStringLiteral("svg"), QStringLiteral("layout"));
        arguments.insert(key, value);
        return arguments;
    };
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("format"), QStringLiteral("docx")));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("mode"), QStringLiteral("sideways")));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("paper"), QStringLiteral("A9")));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("paper_width"), 100));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("margin"), -1));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("gap"), -1));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("paper_unit"), QStringLiteral("yard")));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("name"), QStringLiteral("../escape")));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("directory"), QStringLiteral("relative")));
    fails(QStringLiteral("export_layout"), changed(QStringLiteral("directory"), QString()));
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::openPatternOnlyOpensIntoAnEmptyWindow()
{
    // The window of the test already holds a pattern, so every call is refused and the pattern stays as it is.
    const QJsonObject before = ok(QStringLiteral("get_pattern_info"));
    fails(QStringLiteral("open_pattern"), QJsonObject{{QStringLiteral("path"), m_work_dir.path()
                                                                               + QStringLiteral("/saved.sm2d")}});
    fails(QStringLiteral("open_pattern"), QJsonObject{{QStringLiteral("path"), QStringLiteral("relative.sm2d")}});
    fails(QStringLiteral("open_pattern"), QJsonObject());
    QCOMPARE(ok(QStringLiteral("get_pattern_info")), before);
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::measurementsAreCreatedAttachedAndChanged()
{
    // Standard names can be searched.
    const QJsonObject found = ok(QStringLiteral("list_standard_measurements"),
                                 QJsonObject{{QStringLiteral("query"), QStringLiteral("waist_circ")}});
    QVERIFY(found.value(QStringLiteral("matches")).toInt() >= 1);
    QVERIFY(found.value(QStringLiteral("total")).toInt() > found.value(QStringLiteral("matches")).toInt());

    // A new file; wrong input is refused and an existing file is never overwritten.
    const QString file = m_work_dir.path() + QStringLiteral("/person");
    const auto create = [&file](const QJsonValue &values)
    {
        return QJsonObject{{QStringLiteral("path"), file}, {QStringLiteral("values"), values},
                           {QStringLiteral("unit"), QStringLiteral("cm")}};
    };
    fails(QStringLiteral("create_measurements"), create(QJsonObject()));
    fails(QStringLiteral("create_measurements"), create(QJsonObject{{QStringLiteral("not_a_name"), 1}}));
    fails(QStringLiteral("create_measurements"), create(QJsonObject{{QStringLiteral("waist_circ"), -1}}));
    fails(QStringLiteral("create_measurements"),
          create(QJsonObject{{QStringLiteral("waist_circ"), QStringLiteral("x")}}));
    ok(QStringLiteral("create_measurements"), create(QJsonObject{{QStringLiteral("waist_circ"), 80},
                                                                  {QStringLiteral("@ease"), 4}}));
    QVERIFY(QFileInfo::exists(file + QStringLiteral(".smis")));
    fails(QStringLiteral("create_measurements"), create(QJsonObject{{QStringLiteral("waist_circ"), 80}}));
    fails(QStringLiteral("attach_measurements"),
          QJsonObject{{QStringLiteral("path"), QStringLiteral("relative.smis")}});
    fails(QStringLiteral("attach_measurements"),
          QJsonObject{{QStringLiteral("path"), m_work_dir.path() + QStringLiteral("/saved.sm2d")}});

    // Attached, the measurement can be used and changed; undo and redo write the file again.
    const QJsonObject attached = ok(QStringLiteral("attach_measurements"),
                                    QJsonObject{{QStringLiteral("path"), file + QStringLiteral(".smis")}});
    QCOMPARE(attached.value(QStringLiteral("measurements")).toInt(), 2);
    fails(QStringLiteral("set_size"));
    fails(QStringLiteral("set_measurement"), QJsonObject{{QStringLiteral("name"), QStringLiteral("hip_circ")},
                                                         {QStringLiteral("value"), 90}});
    fails(QStringLiteral("set_measurement"), QJsonObject{{QStringLiteral("name"), QStringLiteral("waist_circ")},
                                                         {QStringLiteral("value"), -5}});
    fails(QStringLiteral("set_measurement"), QJsonObject{{QStringLiteral("name"), QStringLiteral("waist_circ")}});
    const QJsonObject changed = ok(QStringLiteral("set_measurement"),
                                   QJsonObject{{QStringLiteral("name"), QStringLiteral("waist_circ")},
                                               {QStringLiteral("value"), 85}});
    QCOMPARE(changed.value(QStringLiteral("value")).toDouble(), 85.0);
    QCOMPARE(changed.value(QStringLiteral("oldValue")).toDouble(), 80.0);
    const auto stored = [&file]()
    {
        QFile written(file + QStringLiteral(".smis"));
        written.open(QIODevice::ReadOnly);
        return written.readAll();
    };
    QVERIFY(stored().contains("value=\"85\""));
    ok(QStringLiteral("undo"));
    QVERIFY(stored().contains("value=\"80\""));
    ok(QStringLiteral("redo"));
    QVERIFY(stored().contains("value=\"85\""));
}

//---------------------------------------------------------------------------------------------------------------------
namespace
{
using Args = std::initializer_list<std::pair<const char *, QJsonValue>>;

//---------------------------------------------------------------------------------------------------------------------
/// The arguments of a tool call; numbers for formulas are given as text.
QJsonObject args(const Args &list, const QJsonObject &more = QJsonObject())
{
    QJsonObject result = more;
    for (const auto &item : list)
    {
        result.insert(QLatin1String(item.first), item.second);
    }
    return result;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::addPointsOfEveryType()
{
    // A square of 10 around A: p1 to the right, p2 below, p3 diagonal. Points are checked by their position.
    const auto id_of = [](const QJsonObject &created) { return created.value(QStringLiteral("id")).toInt(); };
    const auto add = [this](const char *type, const QJsonObject &arguments)
    {
        QJsonObject all = arguments;
        all.insert(QStringLiteral("type"), QLatin1String(type));
        return ok(QStringLiteral("add_point"), all);
    };
    const auto bad = [this](const char *type, const QJsonObject &arguments)
    {
        QJsonObject all = arguments;
        all.insert(QStringLiteral("type"), QLatin1String(type));
        return fails(QStringLiteral("add_point"), all);
    };
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const auto end_line = [&](int base, const char *angle)
    {
        return id_of(add("endLine", args({{"base_point_id", base}, {"length", "10"}, {"angle", angle}})));
    };
    const int i1 = end_line(a, "0");
    const int i2 = end_line(a, "270");
    const int i3 = end_line(i1, "270");
    const int before = ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt();
    const QJsonObject origin = point(QStringLiteral("A"));
    const auto offset = [&origin](const QJsonObject &created, const char *axis)
    {
        return created.value(QLatin1String(axis)).toDouble() - origin.value(QLatin1String(axis)).toDouble();
    };

    // Lines: normal, bisector, lineIntersect, height.
    const QJsonObject normal = add("normal", args({{"base_point_id", a}, {"second_point_id", i1}, {"length", "4"}}));
    QVERIFY(isNear(offset(normal, "x"), 0.0));
    QVERIFY(isNear(qAbs(offset(normal, "y")), 4.0));
    const QJsonObject bisector = add("bisector", args({{"first_point_id", i1}, {"vertex_point_id", a},
                                                       {"third_point_id", i2}, {"length", "5"}}));
    QVERIFY(isNear(offset(bisector, "x"), 5.0 / M_SQRT2));
    const QJsonObject crossing = add("lineIntersect", args({{"line1_point1_id", a}, {"line1_point2_id", i3},
                                                            {"line2_point1_id", i1}, {"line2_point2_id", i2}}));
    QVERIFY(isNear(offset(crossing, "x"), 5.0));
    bad("lineIntersect", args({{"line1_point1_id", a}, {"line1_point2_id", i1},
                               {"line2_point1_id", i2}, {"line2_point2_id", i3}}));
    const QJsonObject height = add("height", args({{"base_point_id", i3}, {"line_point1_id", a},
                                                   {"line_point2_id", i1}}));
    QVERIFY(isNear(offset(height, "x"), 10.0));
    QVERIFY(isNear(offset(height, "y"), 0.0));
    bad("height", args({{"base_point_id", i3}, {"line_point1_id", a}, {"line_point2_id", a}}));

    // Axes, the shoulder, the triangle and coordinates.
    const Args axis_line{{"base_point_id", a}, {"first_point_id", i1}, {"second_point_id", i3}};
    add("lineIntersectAxis", args({{"angle", "0"}}, args(axis_line)));
    bad("lineIntersectAxis", args({{"angle", "90"}}, args(axis_line)));
    const Args shoulder_line{{"line_point1_id", a}, {"line_point2_id", i1}, {"shoulder_point_id", i3}};
    QVERIFY(offset(add("shoulder", args({{"length", "12"}}, args(shoulder_line))), "x") > 10.0);
    bad("shoulder", args({{"length", "5"}}, args(shoulder_line)));
    add("triangle", args({{"axis_point1_id", a}, {"axis_point2_id", i3}, {"first_point_id", i1},
                          {"second_point_id", i2}}));
    const QJsonObject xy = add("intersectXY", args({{"x_from_point_id", i1}, {"y_from_point_id", i2}}));
    QVERIFY(isNear(offset(xy, "x"), 10.0));
    QVERIFY(isNear(offset(xy, "y"), 10.0));

    // Circles: two solutions, none when they do not meet.
    const QJsonObject circles = args({{"center1_point_id", a}, {"center2_point_id", i1}, {"radius1", "7"},
                                      {"radius2", "7"}});
    const QJsonObject first = add("intersectCircles", circles);
    const QJsonObject second = add("intersectCircles", args({{"crossing", "second"}}, circles));
    QVERIFY(isNear(offset(first, "y"), -offset(second, "y")));
    bad("intersectCircles", args({{"radius1", "1"}, {"radius2", "1"}}, circles));
    bad("intersectCircles", args({{"crossing", "third"}}, circles));
    add("intersectCircleLine", args({{"center_point_id", a}, {"radius", "5"}, {"line_point1_id", a},
                                     {"line_point2_id", i1}}));
    bad("intersectCircleLine", args({{"center_point_id", a}, {"radius", "5"}, {"line_point1_id", i1},
                                     {"line_point2_id", i3}}));
    add("tangentToCircle", args({{"center_point_id", a}, {"radius", "3"}, {"tangent_point_id", i1}}));
    bad("tangentToCircle", args({{"center_point_id", a}, {"radius", "20"}, {"tangent_point_id", i1}}));

    // Arcs and curves.
    const auto arc = [&](int center)
    {
        return id_of(ok(QStringLiteral("add_arc"), args({{"center_point_id", center}, {"radius", "7"},
                                                         {"start_angle", "0"}, {"end_angle", "180"}})));
    };
    const int arc1 = arc(a);
    const int arc2 = arc(i1);
    add("intersectArcs", args({{"first_arc_id", arc1}, {"second_arc_id", arc2}}));
    bad("intersectArcs", args({{"first_arc_id", arc1}, {"second_arc_id", arc1}}));
    bad("intersectArcs", args({{"first_arc_id", arc1}, {"second_arc_id", i1}}));
    add("tangentToArc", args({{"arc_id", arc1}, {"tangent_point_id", i1}}));
    bad("tangentToArc", args({{"arc_id", arc1}, {"tangent_point_id", a}}));
    add("intersectCurves", args({{"first_curve_id", arc1}, {"second_curve_id", arc2}, {"vertical", "lowest"},
                                 {"horizontal", "rightmost"}}));
    bad("intersectCurves", args({{"first_curve_id", arc1}, {"second_curve_id", arc1}}));
    bad("intersectCurves", args({{"first_curve_id", arc1}, {"second_curve_id", arc2}, {"vertical", "middle"}}));
    add("curveIntersectAxis", args({{"base_point_id", a}, {"curve_id", arc1}, {"angle", "45"}}));
    bad("curveIntersectAxis", args({{"base_point_id", a}, {"curve_id", i1}, {"angle", "45"}}));
    add("cutCurve", args({{"curve_id", arc1}, {"length", "3"}}));
    add("cutCurve", args({{"curve_id", arc1}, {"length", "3"}, {"from", "end"}}));
    bad("cutCurve", args({{"curve_id", arc1}, {"length", "30"}}));
    bad("cutCurve", args({{"curve_id", arc1}, {"length", "3"}, {"from", "middle"}}));
    bad("cutCurve", args({{"curve_id", i1}, {"length", "3"}}));
    bad("nonsense", args({{"base_point_id", a}}));

    // Every successful call was one undo step and nothing was left behind by the refused ones.
    const int added = ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt() - before;
    QVERIFY(added >= 20);
    ok(QStringLiteral("undo"), QJsonObject{{QStringLiteral("steps"), added}});
    QCOMPARE(ok(QStringLiteral("list_objects")).value(QStringLiteral("total")).toInt(), before);
    ok(QStringLiteral("redo"), QJsonObject{{QStringLiteral("steps"), added}});
}

//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::updateObjectChangesEveryPointType()
{
    const auto add = [this](const char *type, const QJsonObject &arguments)
    {
        QJsonObject all = arguments;
        all.insert(QStringLiteral("type"), QLatin1String(type));
        return ok(QStringLiteral("add_point"), all).value(QStringLiteral("id")).toInt();
    };
    const auto change = [this](int id, const QJsonObject &arguments)
    {
        QJsonObject all = arguments;
        all.insert(QStringLiteral("id"), id);
        return tool(QStringLiteral("update_object"), all);
    };
    const auto changed = [&](int id, const QJsonObject &arguments)
    {
        const QJsonObject result = change(id, arguments);
        QVERIFY2(!result.value(QStringLiteral("isError")).toBool(), "the change should have worked");
    };
    const auto refused = [&](int id, const QJsonObject &arguments)
    {
        QVERIFY2(change(id, arguments).value(QStringLiteral("isError")).toBool(), "the change should be refused");
    };
    const int a = point(QStringLiteral("A")).value(QStringLiteral("id")).toInt();
    const int p1 = add("endLine", args({{"base_point_id", a}, {"length", "10"}, {"angle", "0"}}));
    const int p2 = add("endLine", args({{"base_point_id", a}, {"length", "10"}, {"angle", "270"}}));
    const int p3 = add("endLine", args({{"base_point_id", p1}, {"length", "10"}, {"angle", "270"}}));

    // The objects, one of each kind that has something to change.
    const int normal = add("normal", args({{"base_point_id", a}, {"second_point_id", p1}, {"length", "4"}}));
    const int bisector = add("bisector", args({{"first_point_id", p1}, {"vertex_point_id", a},
                                               {"third_point_id", p2}, {"length", "5"}}));
    const int crossing = add("lineIntersect", args({{"line1_point1_id", a}, {"line1_point2_id", p3},
                                                    {"line2_point1_id", p1}, {"line2_point2_id", p2}}));
    const int height = add("height", args({{"base_point_id", p3}, {"line_point1_id", a}, {"line_point2_id", p1}}));
    const int axis = add("lineIntersectAxis", args({{"base_point_id", a}, {"first_point_id", p1},
                                                    {"second_point_id", p3}, {"angle", "0"}}));
    const int circles = add("intersectCircles", args({{"center1_point_id", a}, {"center2_point_id", p1},
                                                      {"radius1", "7"}, {"radius2", "7"}}));
    const int arc = ok(QStringLiteral("add_arc"), args({{"center_point_id", a}, {"radius", "7"},
                                                        {"start_angle", "0"}, {"end_angle", "180"}}))
                        .value(QStringLiteral("id")).toInt();
    const int cut = add("cutCurve", args({{"curve_id", arc}, {"length", "3"}}));

    changed(normal, args({{"length", "6"}, {"angle", "45"}}));
    changed(bisector, args({{"length", "3"}}));
    changed(crossing, args({{"line1_point2_id", p1}}));
    changed(height, args({{"base_point_id", p2}}));
    changed(cut, args({{"from", "end"}, {"length", "5"}}));
    changed(circles, args({{"radius1", "8"}}));
    changed(axis, args({{"angle", "180"}}));

    // Changes that would leave no point are refused and change nothing.
    refused(circles, args({{"radius1", "1"}, {"radius2", "1"}}));
    refused(circles, args({{"center2_point_id", a}}));
    refused(axis, args({{"angle", "90"}}));
    refused(cut, args({{"length", "30"}}));
    refused(cut, args({{"from", "middle"}}));
    refused(cut, args({{"curve_id", p1}}));
    refused(crossing, args({{"line2_point1_id", p2}, {"line2_point2_id", p2}}));
    refused(normal, args({{"radius", "3"}}));
    refused(normal, args({{"base_point_id", normal}}));
    refused(normal, args({{"length", "nonsense"}}));
}


//---------------------------------------------------------------------------------------------------------------------
void TST_McpApp::aSecondWindowIsReachedThroughTheFirst()
{
    // A second program on the same public port cannot become the hub; its own private server is found through
    // the instance directory, and the first window routes to it.
    QTemporaryDir second_data;
    QVERIFY(second_data.isValid());
    const QString pattern = m_work_dir.path() + QStringLiteral("/second.sm2d");
    QVERIFY(QFile::copy(QStringLiteral(SRCDIR) + QStringLiteral("tst_mcpapp/blank.sm2d"), pattern));
    QDir().mkpath(second_data.path() + QStringLiteral("/settings/Seamly2DTeam"));
    QDir().mkpath(second_data.path() + QStringLiteral("/logs/seamly2d"));
    QSettings settings(second_data.path() + QStringLiteral("/settings/Seamly2DTeam/qt6_seamly2d.ini"),
                       QSettings::IniFormat);
    settings.setValue(QStringLiteral("configuration/showWelcome"), true);
    settings.sync();
    QProcessEnvironment environment = m_app->processEnvironment();
    environment.insert(QStringLiteral("SEAMLY_DATA_DIR"), second_data.path());
    QProcess second;
    second.setProcessEnvironment(environment);
    second.setWorkingDirectory(m_work_dir.path());
    second.start(appBinary(), QStringList{pattern});
    QVERIFY(second.waitForStarted(20000));

    QJsonArray windows;
    bool is_listed = false;   // the record follows the loaded file within a tick
    for (int i = 0; i < startup_attempts && !is_listed; ++i)
    {
        const QJsonObject result = tool(QStringLiteral("list_patterns"), QJsonObject(), probe_timeout_ms);
        QString text;
        textOf(result, text);
        const int start = text.indexOf(QStringLiteral("[{"));   // the list is serialised into the text
        windows = start < 0 ? QJsonArray() : QJsonDocument::fromJson(text.mid(start).toUtf8()).array();
        is_listed = windows.size() == 2 && text.contains(QStringLiteral("second.sm2d"));
        QTest::qWait(500);
    }
    QCOMPARE(windows.size(), 2);
    QVERIFY(is_listed);

    const QJsonObject info = ok(QStringLiteral("get_pattern_info"),
                                QJsonObject{{QStringLiteral("pattern"), QStringLiteral("second.sm2d")}});
    QVERIFY(info.value(QStringLiteral("file")).toString().endsWith(QStringLiteral("second.sm2d")));
    // Earlier tests may have renamed the first window's file: ask for it by id.
    QJsonObject first_window;
    for (const QJsonValue &value : windows)
    {
        if (!value.toObject().value(QStringLiteral("file")).toString().endsWith(QStringLiteral("second.sm2d")))
        {
            first_window = value.toObject();
        }
    }
    const QJsonObject first_info = ok(QStringLiteral("get_pattern_info"),
                                      QJsonObject{{QStringLiteral("pattern"),
                                                   QString::number(static_cast<qint64>(
                                                       first_window.value(QStringLiteral("id")).toDouble()))}});
    QCOMPARE(first_info.value(QStringLiteral("file")).toString(),
             first_window.value(QStringLiteral("file")).toString());
    fails(QStringLiteral("get_pattern_info"), QJsonObject{{QStringLiteral("pattern"), QStringLiteral("nothing")}});

    second.terminate();
    if (!second.waitForFinished(5000))
    {
        second.kill();
        second.waitForFinished(5000);
    }
}
