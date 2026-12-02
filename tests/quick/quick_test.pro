TEMPLATE = app
TARGET = gitlane-quick-test
QT += quick qmltest
include(../../build-settings.pri)
CONFIG += testcase console
CONFIG -= app_bundle
DESTDIR = ../../bin

SOURCES += tst_quick.cpp
