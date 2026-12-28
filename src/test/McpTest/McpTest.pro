#-------------------------------------------------
# Tests of the MCP server library (vmcp), no GUI.
#-------------------------------------------------

message("Entering McpTest.pro")
include(../../../common.pri)

QT       += core network testlib
QT       -= gui

TARGET = McpTests

# CONFIG += testcase adds 'make check'. 'no_testcase_installs' keeps it from installing the tests.
CONFIG += testcase no_testcase_installs
CONFIG -= app_bundle

# No precompiled header for this small project (common.pri would look for a stable.h here).
CONFIG -= precompile_header
PRECOMPILED_HEADER =

DESTDIR = bin

# Test files of the other test projects (the trousers pattern with its measurement file)
DEFINES += SRCDIR=\\\"$$PWD/\\\"
MOC_DIR = moc
OBJECTS_DIR = obj

SOURCES += \
    main.cpp \
    tst_mcpserver.cpp

HEADERS += \
    mcptestclient.h \
    tst_mcpserver.h

include(warnings.pri)

# VMcp static library (protocol library, Qt core + network only)
unix|win32: LIBS += -L$$OUT_PWD/../../libs/vmcp/$${DESTDIR}/ -lvmcp

INCLUDEPATH += $$PWD/../../libs/vmcp
DEPENDPATH += $$PWD/../../libs/vmcp

win32:!win32-g++: PRE_TARGETDEPS += $$OUT_PWD/../../libs/vmcp/$${DESTDIR}/vmcp.lib
else:unix|win32-g++: PRE_TARGETDEPS += $$OUT_PWD/../../libs/vmcp/$${DESTDIR}/libvmcp.a
