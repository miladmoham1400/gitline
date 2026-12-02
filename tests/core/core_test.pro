TEMPLATE = app
TARGET = gitlane-core-test
QT = core testlib
include(../../build-settings.pri)
include(../../src/core/link-core.pri)
include(../../src/services/git_services.pri)
CONFIG += testcase console
CONFIG -= app_bundle
DESTDIR = ../../bin

SOURCES += tst_core.cpp
