TEMPLATE = app
TARGET = gitlane-quick-test
QT += quick qmltest
include(../../build-settings.pri)
include(../../src/app/graph_lane_item.pri)
include(../../src/app/history_models.pri)
INCLUDEPATH += ../../src/core
CONFIG += testcase console
CONFIG -= app_bundle
DESTDIR = ../../bin

SOURCES += tst_quick.cpp
