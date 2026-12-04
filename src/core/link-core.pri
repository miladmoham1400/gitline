CORE_DIR = $$clean_path($$OUT_PWD/../../src/core)
INCLUDEPATH += $$PWD
LIBS += -L$$shell_quote($$CORE_DIR) -lgitlane_core
win32: PRE_TARGETDEPS += $$CORE_DIR/gitlane_core.lib
else: PRE_TARGETDEPS += $$CORE_DIR/libgitlane_core.a

LIBGIT2_PREFIX = $$(GITLANE_LIBGIT2_PREFIX)
isEmpty(LIBGIT2_PREFIX): error("Set GITLANE_LIBGIT2_PREFIX to the installed libgit2 1.9.7 prefix.")
INCLUDEPATH += $$quote($$LIBGIT2_PREFIX/include)
LIBS += -L$$shell_quote($$LIBGIT2_PREFIX/lib) -lgit2
unix: QMAKE_RPATHDIR += $$quote($$LIBGIT2_PREFIX/lib)
