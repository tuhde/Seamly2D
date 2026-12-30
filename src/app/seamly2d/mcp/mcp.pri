# ADD TO EACH PATH $$PWD VARIABLE!!!!!!
# This need for correct working file translations.pro
# Optional MCP (Model Context Protocol) server, included only with: qmake CONFIG+=with_mcp

HEADERS += \
    $$PWD/mcp_dialog.h \
    $$PWD/mcp_integration.h \
    $$PWD/pattern_editor.h \
    $$PWD/pattern_editor_files.h

SOURCES += \
    $$PWD/mcp_dialog.cpp \
    $$PWD/mcp_integration.cpp \
    $$PWD/pattern_editor.cpp \
    $$PWD/pattern_editor_groups.cpp \
    $$PWD/pattern_editor_measurements.cpp \
    $$PWD/pattern_editor_window.cpp
