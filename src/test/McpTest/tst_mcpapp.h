/***************************************************************************
 **  @file   tst_mcpapp.h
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


#ifndef TST_MCPAPP_H
#define TST_MCPAPP_H

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <memory>

/// Starts the real program (needs a display; CI runs it under xvfb-run) with a small pattern and drives the tools
/// through JSON-RPC over HTTP. Skipped when the program is not built or there is no display.
class TST_McpApp : public QObject
{
    Q_OBJECT
public:
    TST_McpApp() = default;

private slots:
    void initTestCase();
    void cleanupTestCase();

    void patternInfoDescribesThePattern();
    void listObjectsShowsTheBasePoint();
    void listVariablesAnswers();
    void addEndLinePoint();
    void addAlongLinePoint();
    void addPointRejectsBadInput();
    void addLineDrawsOnce();
    void addCurvesOfEveryType();
    void addArcs();
    void curveToolsRejectBadInput();
    void undoAndRedoStepThroughTheStack();
    void deleteObjectRemovesUnusedObjects();
    void updateObjectChangesAndValidates();
    void variablesAreCreatedChangedAndDeleted();
    void piecesAreCreatedChangedAndDeleted();
    void pieceDetailsGrainlineAnchorAndInternalPath();
    void notchesCornersAndLabels();
    void draftBlocksAreAddedRenamedAndDeleted();
    void groupsAreCreatedChangedFilledAndDeleted();
    void savePatternWritesTheFile();
    void viewToolsZoomSwitchAndTakePictures();
    void exportLayoutWritesFiles();
    void openPatternOnlyOpensIntoAnEmptyWindow();
    void measurementsAreCreatedAttachedAndChanged();
    void addPointsOfEveryType();
    void updateObjectChangesEveryPointType();
    /// Starts a second window; keep it the last test, the new window becomes the one used last.
    void aSecondWindowIsReachedThroughTheFirst();

private:
    QString     appBinary() const;
    bool        startApp();
    QJsonObject tool(const QString &name, const QJsonObject &arguments = QJsonObject(), int timeout_ms = 120000);
    QJsonObject ok(const QString &name, const QJsonObject &arguments = QJsonObject());
    QString     fails(const QString &name, const QJsonObject &arguments = QJsonObject());
    QJsonObject point(const QString &name);

    QTemporaryDir                m_data_dir;
    QTemporaryDir                m_work_dir;
    std::unique_ptr<QProcess>    m_app;
    quint16                      m_port = 0;
    QString                      m_token = QStringLiteral("test-token-0123456789abcdef0123456789abcdef");
};

#endif // TST_MCPAPP_H
