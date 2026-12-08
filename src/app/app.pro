TEMPLATE = app
TARGET = gitlane
version_label = $$cat($$PWD/../../packaging/version.txt, lines)
numeric_label = $$section(version_label, ~, 0, 0)
VERSION = $$section(numeric_label, -, 0, 0)
DEFINES += GITLANE_VERSION=\\\"$$version_label\\\"
QT += quick
include(../../build-settings.pri)
include(../core/link-core.pri)
include(../services/git_services.pri)
include(../services/hosting.pri)
include(history_models.pri)
include(repository_refresh.pri)
include(diff_model.pri)
include(graph_lane_item.pri)
CONFIG -= app_bundle
DESTDIR = ../../bin

HEADERS += app_view_model.h repo_session.h history_benchmark.h
SOURCES += main.cpp app_view_model.cpp history_benchmark.cpp
RESOURCES += app.qrc history_benchmark.cpp
