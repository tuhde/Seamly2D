/***************************************************************************
 **  @file   claude_session_store.h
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

#ifndef CLAUDE_SESSION_STORE_H
#define CLAUDE_SESSION_STORE_H

#include <QByteArray>
#include <QString>

/**
 * File handling for the Claude shell session that is saved next to a pattern (`<pattern>.claude.jsonl`).
 *
 * Claude Code writes the transcript of a session into its own folder and reports the path to hooks. The shell copies it
 * next to the pattern, and resumes from a private copy of that file: Claude Code writes `<session id>.jsonl` into the
 * folder of the file it resumes, which must not be the pattern folder.
 */
namespace claude_session
{
/// `shirt.claude.jsonl` for `shirt.sm2d`; empty for an unsaved pattern.
QString sessionFile(const QString &pattern_file);

/// The `--settings` for Claude Code: hooks that write their input to `hook_file` when a session starts and after each
/// reply, and that tell a resumed session to read the pattern again.
QByteArray hookSettings(const QString &hook_file);

/// The `transcript_path` of a hook input, or an empty string.
QString transcriptPath(const QByteArray &hook_input);

/// True when the transcript contains a reply, that is when there is a conversation worth keeping.
bool hasReply(const QString &transcript);

/// Replaces `target` with the content of `source`, readable by the owner only. A transcript without a reply is not
/// copied (returns true), so that a session that has just started does not replace a saved one.
bool save(const QString &source, const QString &target, QString &error);

/// Copies the saved session into `folder` under the name Claude Code uses for it and returns the path of the copy, or
/// an empty string (see `error`).
QString prepareResume(const QString &session_file, const QString &folder, QString &error);
} // namespace claude_session

#endif // CLAUDE_SESSION_STORE_H
