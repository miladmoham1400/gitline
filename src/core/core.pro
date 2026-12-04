TEMPLATE = lib
TARGET = gitlane_core
QT -= core gui
CONFIG -= qt
include(../../build-settings.pri)
CONFIG += staticlib

LIBGIT2_PREFIX = $$(GITLANE_LIBGIT2_PREFIX)
isEmpty(LIBGIT2_PREFIX): error("Set GITLANE_LIBGIT2_PREFIX to the installed libgit2 1.9.7 prefix.")
INCLUDEPATH += $$quote($$LIBGIT2_PREFIX/include)
HEADERS += repository_scope.h git_backend_version.h git_reader.h git_reader_private.h commit_graph.h commit_details.h file_diff.h working_status.h
SOURCES += git_backend_version.cpp git_reader.cpp commit_graph.cpp commit_details.cpp file_diff.cpp working_status.cpp
