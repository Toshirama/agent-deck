QT = core
CONFIG += c++20 release console
CONFIG -= app_bundle
TARGET = agent-deck-mcp
TEMPLATE = app
HEADERS += ../taskstore.h
SOURCES += main.cpp ../taskstore.cpp
