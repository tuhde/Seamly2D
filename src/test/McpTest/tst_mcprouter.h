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
#ifndef TST_MCPROUTER_H
#define TST_MCPROUTER_H

#include <QObject>
#include <QTemporaryDir>

/// Tests of the multi-window routing: the instance files and the router that picks a window for each call.
class TST_McpRouter : public QObject
{
    Q_OBJECT
public:
    TST_McpRouter() = default;

private slots:
    void instancesArePublishedAndRemoved();
    void instancesOfDeadProcessesAreDropped();
    void noPatternMeansTheWindowUsedLast();
    void aPatternIsFoundByIdFileOrTitle();
    void unknownOrAmbiguousPatternsAreErrors();
    void callsRunLocallyOrInTheOtherWindow();
    void listPatternsDescribesTheWindows();
    void toolSchemasGetThePatternArgument();
};

#endif // TST_MCPROUTER_H
