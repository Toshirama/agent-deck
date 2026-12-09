QT += core gui qml quick quickcontrols2 concurrent gui-private

CONFIG += c++20 release
# bin/build adds devhooks; the package build leaves them out (see docs/ARCHITECTURE.md).
devhooks: DEFINES += AGENT_DECK_DEVHOOKS
TARGET = agent-deck
TEMPLATE = app

HEADERS += \
    src/dictation.h \
    src/settingsstore.h \
    src/inputhelpers.h \
    src/modekeys.h \
    src/notemodel.h \
    src/taskmodel.h \
    src/taskstore.h \
    src/projectbinding.h \
    src/changedfiles.h \
    src/agentgraph.h \
    src/chatmodel.h \
    src/claudesession.h \
    src/sessionmanager.h \
    src/sessionindex.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/dictation.cpp \
    src/main.cpp \
    src/settingsstore.cpp \
    src/inputhelpers.cpp \
    src/modekeys.cpp \
    src/notemodel.cpp \
    src/taskmodel.cpp \
    src/taskstore.cpp \
    src/projectbinding.cpp \
    src/changedfiles.cpp \
    src/agentgraph.cpp \
    src/chatmodel.cpp \
    src/claudesession.cpp \
    src/sessionmanager.cpp \
    src/sessionindex.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
