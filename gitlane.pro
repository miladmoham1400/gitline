TEMPLATE = subdirs

!equals(QT_VERSION, 5.14.2): error("GitLane requires Qt 5.14.2 (found $$QT_VERSION).")

SUBDIRS = core app core_test quick_test
core.file = src/core/core.pro
app.file = src/app/app.pro
app.depends = core
core_test.file = tests/core/core_test.pro
core_test.depends = core
quick_test.file = tests/quick/quick_test.pro

quick_test.depends = core
