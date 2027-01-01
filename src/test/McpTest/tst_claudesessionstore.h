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
#ifndef TST_CLAUDESESSIONSTORE_H
#define TST_CLAUDESESSIONSTORE_H

#include <QObject>

/// Tests of the Claude shell session that is saved next to a pattern: the files and the hooks.
class TST_ClaudeSessionStore : public QObject
{
    Q_OBJECT
public:
    TST_ClaudeSessionStore() = default;

private slots:
    void theSessionFileLiesNextToThePattern();
    void theHooksRecordTheirInput();
    void onlyASessionWithAReplyIsSaved();
    void aPrivateCopyIsResumed();
    void aForeignSessionIdIsRejected();
};

#endif // TST_CLAUDESESSIONSTORE_H
