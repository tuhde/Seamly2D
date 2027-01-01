# ADD TO EACH PATH $$PWD VARIABLE!!!!!!
# This need for correct working file translations.pro
# Optional MCP (Model Context Protocol) server, included only with: qmake CONFIG+=with_mcp

HEADERS += \
    $$PWD/agent.h \
    $$PWD/agent_terminal.h \
    $$PWD/agent_work.h \
    $$PWD/claude_extras.h \
    $$PWD/mcp_dialog.h \
    $$PWD/mcp_integration.h \
    $$PWD/mcp_panel.h \
    $$PWD/pattern_editor.h \
    $$PWD/pattern_editor_files.h

SOURCES += \
    $$PWD/agent.cpp \
    $$PWD/agent_terminal.cpp \
    $$PWD/agent_work.cpp \
    $$PWD/claude_extras.cpp \
    $$PWD/mcp_dialog.cpp \
    $$PWD/mcp_integration.cpp \
    $$PWD/mcp_panel.cpp \
    $$PWD/pattern_editor.cpp \
    $$PWD/pattern_editor_groups.cpp \
    $$PWD/pattern_editor_measurements.cpp \
    $$PWD/pattern_editor_window.cpp

# The embedded agent shell panel needs QTermWidget (Qt 6). It is optional: without it the panel is
# simply not built. Install e.g. libqtermwidget-dev (Debian/Ubuntu) and re-run qmake.
unix:!macx {
    CONFIG += link_pkgconfig
    packagesExist(qtermwidget6) {
        PKGCONFIG += qtermwidget6
        DEFINES += SEAMLY_HAVE_QTERMWIDGET
        HEADERS += $$PWD/claude_session_store.h $$PWD/agent_shell_panel.h
        SOURCES += $$PWD/claude_session_store.cpp $$PWD/agent_shell_panel.cpp
        message("Agent shell panel: enabled (QTermWidget found)")
    } else {
        message("Agent shell panel: disabled (QTermWidget not found, install libqtermwidget-dev)")
    }
}
