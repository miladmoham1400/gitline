TEMPLATE = app
TARGET = gitlane
QT += quick
include(../../build-settings.pri)
include(../core/link-core.pri)
include(../services/git_services.pri)
CONFIG -= app_bundle
DESTDIR = ../../bin

HEADERS += app_view_model.h repo_session.h
SOURCES += main.cpp app_view_model.cpp
RESOURCES += app.qrc
