/***************************************************************************
 **  @file   claude_shell_panel.cpp
 **
 **  @brief  Dockable terminal that runs the Claude Code CLI against this window's MCP server.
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

#include "claude_shell_panel.h"

#include <QEventLoop>
#include <QTimer>
#include <csignal>
#include <sys/types.h>

#include <QCheckBox>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QColor>
#include <QPalette>
#include <QTemporaryDir>
#include <QTextStream>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QVBoxLayout>
#include <QWidget>
#include <qtermwidget.h>

#include "../core/application_2d.h"
#include "claude_session_store.h"
#include "mcp_integration.h"

namespace
{
/// How often the transcript of the running session is looked at.
const int save_interval_ms = 1000;
} // namespace

//---------------------------------------------------------------------------------------------------------------------
ClaudeShellPanel::ClaudeShellPanel(McpIntegration *mcp, QWidget *parent)
    : QDockWidget(tr("Claude shell"), parent)
    , m_mcp(mcp)
    , m_layout(nullptr)
    , m_terminal(nullptr)
    , m_message(new QLabel(this))
    , m_restart(new QPushButton(tr("Restart session"), this))
    , m_save(new QCheckBox(tr("Save session with pattern"), this))
    , m_saveTimer(new QTimer(this))
    , m_config()
    , m_schemeDir()
    , m_hookDir()
    , m_pattern()
    , m_savedState()
    , m_detached(false)
    , m_schemeCounter(0)
    , m_started(false)
{
    setObjectName(QStringLiteral("claude_shell_DockWidget"));

    QWidget *content = new QWidget(this);
    m_layout = new QVBoxLayout(content);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(2);

    m_message->setWordWrap(true);
    m_message->setVisible(false);
    m_restart->setVisible(false);
    m_save->setToolTip(tr("Keeps the conversation next to the pattern file (<pattern>.claude.jsonl), so that it can "
                          "be resumed, also on another computer. The file is plain text and contains everything Claude "
                          "read, including measurements and file paths: anyone who can read the pattern folder can read "
                          "it."));
    QPushButton *new_session = new QPushButton(tr("New session"), this);
    QHBoxLayout *session_row = new QHBoxLayout();
    session_row->addWidget(m_save, 1);
    session_row->addWidget(new_session);
    m_layout->addLayout(session_row);
    m_layout->addWidget(m_message);
    m_layout->addWidget(m_restart);
    createTerminal();
    setWidget(content);

    connect(m_restart, &QPushButton::clicked, this, [this]() { startSession(); });
    connect(new_session, &QPushButton::clicked, this, &ClaudeShellPanel::newSession);
    connect(m_save, &QCheckBox::clicked, this, [this]() { saveSession(true); });
    m_saveTimer->setInterval(save_interval_ms);
    connect(m_saveTimer, &QTimer::timeout, this, [this]() { saveSession(); });
    if (parent != nullptr)
    {
        parent->installEventFilter(this);   // the window title changes with the pattern
    }
    // Start lazily: only when the panel is shown for the first time.
    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible)
    {
        if (visible && !m_started)
        {
            startSession();
        }
    });
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::createTerminal()
{
    m_terminal = new QTermWidget(0, this);   // 0: do not start a shell yet
    m_terminal->setScrollBarPosition(QTermWidget::ScrollBarRight);
    m_terminal->setFlowControlEnabled(false);
    applyColorScheme();

    // Seamly2D has single-letter shortcuts (tools, ...). While the terminal has the focus every key must reach the
    // shell, so the terminal and its child widgets have to accept the "shortcut override" event (see eventFilter).
    m_terminal->installEventFilter(this);
    const QList<QWidget *> children = m_terminal->findChildren<QWidget *>();
    for (QWidget *child : children)
    {
        child->installEventFilter(this);
    }
    m_layout->addWidget(m_terminal, 1);
    connect(m_terminal, &QTermWidget::finished, this, &ClaudeShellPanel::sessionFinished);
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::sessionFinished()
{
    saveSession();
    m_restart->setVisible(true);
}

//---------------------------------------------------------------------------------------------------------------------
ClaudeShellPanel::~ClaudeShellPanel()
{
    if (m_terminal != nullptr)
    {
        m_terminal->disconnect(this);
    }
    stopSession();
    saveSession();
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::stopSession()
{
    // Stop the Claude CLI before the terminal is destroyed. Otherwise QTermWidget's process class finds it still
    // running, prints "the terminal process is still running, trying to stop it by SIGHUP" and kills it itself.
    if (!m_started)
    {
        return;
    }
    const int pid = m_terminal->getShellPID();
    if (pid <= 0 || ::kill(pid, 0) != 0)
    {
        return;   // never started or already finished
    }
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    connect(m_terminal, &QTermWidget::finished, &loop, &QEventLoop::quit);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    ::kill(pid, SIGHUP);
    timeout.start(2000);
    loop.exec();
}

//---------------------------------------------------------------------------------------------------------------------
bool ClaudeShellPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget())
    {
        if (event->type() == QEvent::WindowTitleChange)
        {
            patternChanged();
        }
        return false;
    }
    if (event->type() == QEvent::ShortcutOverride)
    {
        // Accepting the override makes Qt deliver the key to the terminal instead of triggering a window shortcut.
        event->accept();
        return true;
    }
    return QDockWidget::eventFilter(watched, event);
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::changeEvent(QEvent *event)
{
    QDockWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        applyColorScheme();
    }
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::applyColorScheme()
{
    if (m_terminal == nullptr)
    {
        return;
    }
    // Background and text come from the program's palette (the canvas look), so the shell matches the window in a
    // light or dark theme. The 16 ANSI colors are fixed sets that stay readable on a light or a dark background.
    const QPalette palette = qApp->palette();
    const QColor background = palette.color(QPalette::Base);
    const QColor foreground = palette.color(QPalette::Text);
    const bool dark = background.lightness() < 128;

    static const char *const lightNormal[8] = {"0,0,0", "170,0,0", "0,128,0", "150,100,0",
                                               "0,0,170", "150,0,150", "0,130,130", "90,90,90"};
    static const char *const lightIntense[8] = {"70,70,70", "200,30,30", "20,150,20", "170,120,0",
                                                "30,30,210", "180,30,180", "0,150,150", "40,40,40"};
    static const char *const darkNormal[8] = {"0,0,0", "230,90,90", "90,200,90", "220,170,60",
                                              "110,150,255", "210,110,210", "80,200,200", "210,210,210"};
    static const char *const darkIntense[8] = {"130,130,130", "255,120,120", "120,230,120", "245,200,90",
                                               "140,175,255", "235,140,235", "110,225,225", "255,255,255"};
    const char *const *normal = dark ? darkNormal : lightNormal;
    const char *const *intense = dark ? darkIntense : lightIntense;

    auto rgb = [](const QColor &c) { return QStringLiteral("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue()); };

    QString scheme;
    QTextStream out(&scheme);
    out << "[General]\nDescription=Seamly2D\nOpacity=1\n\n";
    out << "[Background]\nColor=" << rgb(background) << "\n\n[BackgroundIntense]\nColor=" << rgb(background) << "\n\n";
    out << "[Foreground]\nColor=" << rgb(foreground) << "\n\n[ForegroundIntense]\nColor=" << rgb(foreground) << "\n\n";
    for (int i = 0; i < 8; ++i)
    {
        out << "[Color" << i << "]\nColor=" << normal[i] << "\n\n";
        out << "[Color" << i << "Intense]\nColor=" << intense[i] << "\n\n";
    }
    out.flush();

    if (m_schemeDir.isNull())
    {
        m_schemeDir.reset(new QTemporaryDir());
    }
    if (!m_schemeDir->isValid())
    {
        return;
    }
    // A new file name per change: QTermWidget caches schemes by name.
    const QString path = m_schemeDir->filePath(QStringLiteral("seamly2d-%1.colorscheme").arg(++m_schemeCounter));
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        file.write(scheme.toUtf8());
        file.close();
        m_terminal->setColorScheme(path);
    }
}

//---------------------------------------------------------------------------------------------------------------------
QString ClaudeShellPanel::findClaude()
{
    QString path = QStandardPaths::findExecutable(QStringLiteral("claude"));
    if (path.isEmpty())
    {
        // GUI programs often do not have ~/.local/bin in PATH, where the installer puts the CLI.
        path = QStandardPaths::findExecutable(QStringLiteral("claude"),
                                              {QDir::homePath() + QStringLiteral("/.local/bin")});
    }
    return path;
}

//---------------------------------------------------------------------------------------------------------------------
QString ClaudeShellPanel::transcript() const
{
    if (m_hookDir.isNull())
    {
        return QString();
    }
    QFile file(m_hookDir->filePath(QStringLiteral("hook.json")));
    return file.open(QIODevice::ReadOnly) ? claude_session::transcriptPath(file.readAll()) : QString();
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::saveSession(bool force)
{
    if (m_detached || m_pattern.isEmpty() || !m_save->isChecked())
    {
        return;
    }
    const QString source = transcript();
    const QFileInfo info(source);
    if (source.isEmpty() || !info.isFile())
    {
        return;
    }
    const QString state = QStringLiteral("%1 %2 %3").arg(source).arg(info.size())
                              .arg(info.lastModified().toMSecsSinceEpoch());
    if (!force && state == m_savedState)
    {
        return;
    }
    m_savedState = state;
    const QString target = claude_session::sessionFile(m_pattern);
    QString error;
    if (!claude_session::save(source, target, error))
    {
        showMessage(tr("The session could not be saved to %1: %2").arg(target, error));
    }
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::updateSaveBox()
{
    const QString file = claude_session::sessionFile(m_pattern);
    m_save->setChecked(!file.isEmpty() && QFileInfo::exists(file));
    m_save->setEnabled(!m_detached);
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::patternChanged()
{
    if (!m_started)
    {
        return;   // startSession() takes the pattern that is open then
    }
    const QString pattern = qApp->getFilePath();
    if (pattern == m_pattern)
    {
        if (m_detached)
        {
            m_detached = false;   // the pattern of the session is back
            m_save->setEnabled(true);
            showMessage(QString());
        }
        return;
    }
    if (m_detached)
    {
        return;
    }

    // Closing a pattern passes through "no file", "Save as" goes from one file straight to the other.
    const bool closed = pattern.isEmpty();
    const bool first_save = !closed && m_pattern.isEmpty();
    const bool has_saved = first_save && QFileInfo::exists(claude_session::sessionFile(pattern));
    if (has_saved && !claude_session::hasReply(transcript()))
    {
        // Nothing was said yet: continue the session that was saved with the pattern. Not from here: this is called
        // while the pattern is being loaded, and stopping the CLI waits for it.
        QTimer::singleShot(0, this, [this]()
        {
            stopSession();
            startSession();
        });
        return;
    }
    if (closed || has_saved)
    {
        saveSession();
        m_detached = true;
        m_save->setEnabled(false);
        showMessage(tr("This session belongs to another pattern and is not saved any more. Press \"New session\" to "
                       "start one for the current pattern."));
        return;
    }
    m_pattern = pattern;
    saveSession(true);
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::newSession()
{
    const QString file = claude_session::sessionFile(qApp->getFilePath());
    if (!file.isEmpty() && QFileInfo::exists(file)
        && QMessageBox::question(this, tr("New session"),
                                 tr("A session is saved with this pattern. The first reply of the new session replaces "
                                    "it:\n\n%1\n\nStart a new session?").arg(file)) != QMessageBox::Yes)
    {
        return;
    }
    stopSession();
    startSession(false);
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::showMessage(const QString &text)
{
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
}

//---------------------------------------------------------------------------------------------------------------------
void ClaudeShellPanel::startSession(bool resume)
{
    const QString claude = findClaude();
    if (claude.isEmpty())
    {
        showMessage(tr("The Claude Code CLI ('claude') was not found. Install it, then press \"Restart session\"."));
        m_restart->setVisible(true);
        return;
    }

    // The shell talks to this window through the MCP server; make sure it is running.
    if (!m_mcp->isRunning() && !m_mcp->start())
    {
        showMessage(tr("The Claude connection could not be started: %1").arg(m_mcp->lastError()));
        m_restart->setVisible(true);
        return;
    }

    // The configuration contains the token, so keep it out of the process arguments: owner-only temporary file.
    m_config.reset(new QTemporaryFile(QDir::tempPath() + QStringLiteral("/seamly2d-mcp-XXXXXX.json")));
    if (!m_config->open())
    {
        showMessage(tr("Could not create the temporary MCP configuration: %1").arg(m_config->errorString()));
        m_restart->setVisible(true);
        return;
    }
    m_config->setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    m_config->write(m_mcp->clientConfig().toUtf8());
    m_config->flush();

    const QString hint = tr("You are running inside the Claude shell panel of Seamly2D. The 'seamly2d' MCP server "
                            "controls the pattern that is open in this window; use its tools to read and change "
                            "the pattern instead of editing files.");

    showMessage(QString());
    m_restart->setVisible(false);
    if (m_started)
    {
        // Restart: the old session is over or was stopped. Keep its last words, then start with a fresh terminal.
        saveSession();
        m_layout->removeWidget(m_terminal);
        m_terminal->hide();
        m_terminal->disconnect(this);
        m_terminal->deleteLater();
        createTerminal();
    }
    m_started = true;

    // Run in a dedicated empty folder, not in the user's home or pattern folder: Claude Code asks once whether to
    // trust the working folder, and that should never be a folder with unrelated files.
    const QString workDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                            + QStringLiteral("/claude-shell");
    QDir().mkpath(workDir);
    m_pattern = qApp->getFilePath();
    m_detached = false;
    m_savedState.clear();
    m_hookDir.reset(new QTemporaryDir());
    updateSaveBox();

    QStringList arguments{QStringLiteral("--mcp-config"), m_config->fileName(),
                          QStringLiteral("--append-system-prompt"), hint};
    if (m_hookDir->isValid())
    {
        const QString hookFile = m_hookDir->filePath(QStringLiteral("hook.json"));
        arguments << QStringLiteral("--settings")
                  << QString::fromUtf8(claude_session::hookSettings(hookFile));
    }
    else
    {
        showMessage(tr("The session cannot be saved: %1").arg(m_hookDir->errorString()));
    }

    const QString saved = claude_session::sessionFile(m_pattern);
    if (resume && m_save->isChecked())
    {
        // One private folder per pattern: two windows must not write into the same copy.
        const QString folder = workDir + QStringLiteral("/resume/") + QString::fromLatin1(
            QCryptographicHash::hash(m_pattern.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
        QString error;
        const QString copy = claude_session::prepareResume(saved, folder, error);
        if (copy.isEmpty())
        {
            // Do not overwrite what could not be read.
            m_save->setChecked(false);
            showMessage(tr("The saved session %1 cannot be resumed: %2").arg(saved, error));
        }
        else
        {
            arguments << QStringLiteral("--resume") << copy;
        }
    }

    m_terminal->setWorkingDirectory(workDir);
    m_terminal->setShellProgram(claude);
    m_terminal->setArgs(arguments);
    m_terminal->startShellProgram();
    m_terminal->setFocus();
    m_saveTimer->start();
}
