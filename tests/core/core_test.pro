TEMPLATE = app
TARGET = gitlane-core-test
QT = core gui testlib
include(../../build-settings.pri)
include(../../src/core/link-core.pri)
include(../../src/services/git_services.pri)
include(../../src/services/hosting.pri)
include(../../src/app/history_models.pri)
include(../../src/app/repository_refresh.pri)
include(../../src/app/diff_model.pri)
CONFIG += testcase console
CONFIG -= app_bundle
DESTDIR = ../../bin

INCLUDEPATH += ../../src/app
HEADERS += ../../src/app/app_view_model.h ../../src/app/repo_session.h
SOURCES += tst_core.cpp ../../src/app/app_view_model.cpp

RESOURCES += fixtures/graph_fixtures.qrc
