QT += core gui testlib concurrent
CONFIG += c++20 testcase
TARGET = agent-deck_tests
INCLUDEPATH += ../src
HEADERS += ../src/dictation.h ../src/sessionindex.h ../src/chatmodel.h ../src/claudesession.h ../src/agentgraph.h ../src/sessionmanager.h ../src/changedfiles.h ../src/taskstore.h ../src/projectbinding.h ../src/notemodel.h ../src/taskmodel.h ../src/modekeys.h ../src/inputhelpers.h ../src/settingsstore.h
SOURCES += agent-deck_tests.cpp ../src/dictation.cpp ../src/sessionindex.cpp ../src/chatmodel.cpp ../src/claudesession.cpp ../src/agentgraph.cpp ../src/sessionmanager.cpp ../src/changedfiles.cpp ../src/taskstore.cpp ../src/projectbinding.cpp ../src/notemodel.cpp ../src/taskmodel.cpp ../src/modekeys.cpp ../src/inputhelpers.cpp ../src/settingsstore.cpp
QMAKE_CXXFLAGS += -Wno-missing-field-initializers
DEFINES += SRC_DIR=\\\"$$PWD/../src\\\"
DEFINES += AGENT_DECK_DEVHOOKS
