QT += network
qtkeychain_prefix = $$(GITLANE_QTKEYCHAIN_PREFIX)
isEmpty(qtkeychain_prefix): error("Set GITLANE_QTKEYCHAIN_PREFIX and build the pinned QtKeychain SDK. See AGENTS.md.")
INCLUDEPATH += "$$qtkeychain_prefix/include"
win32 {
    LIBS += "$$qtkeychain_prefix/lib/qt5keychain.lib" -lAdvapi32 -lCrypt32
} else {
    LIBS += "$$qtkeychain_prefix/lib/libqt5keychain.a"
    macx: LIBS += -framework Foundation -framework Security
    unix:!macx {
        QT += dbus
        CONFIG += link_pkgconfig
        PKGCONFIG += glib-2.0
    }
}
HEADERS += $$PWD/hosting_provider.h $$PWD/hosting_transport.h $$PWD/hosting_view_model.h
SOURCES += $$PWD/hosting_provider.cpp $$PWD/hosting_transport.cpp $$PWD/hosting_view_model.cpp
HEADERS += $$PWD/gitlab_provider.h
SOURCES += $$PWD/gitlab_provider.cpp
HEADERS += $$PWD/credential_store.h $$PWD/model_connectivity.h
SOURCES += $$PWD/model_connectivity.cpp
HEADERS += $$PWD/model_workflows.h
SOURCES += $$PWD/model_workflows.cpp
