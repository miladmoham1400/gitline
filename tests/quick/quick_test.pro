TEMPLATE = app
TARGET = gitlane-quick-test
QT += quick qmltest
include(../../build-settings.pri)
include(../../src/core/link-core.pri)
include(../../src/services/git_services.pri)
include(../../src/services/hosting.pri)
include(../../src/app/repository_refresh.pri)
include(../../src/app/diff_model.pri)
include(../../src/app/graph_lane_item.pri)
include(../../src/app/history_models.pri)
INCLUDEPATH += ../../src/core ../../src/app
CONFIG += testcase console
CONFIG -= app_bundle
DESTDIR = ../../bin

HEADERS += ../../src/app/app_view_model.h ../../src/app/repo_session.h
SOURCES += tst_quick.cpp ../../src/app/app_view_model.cpp
