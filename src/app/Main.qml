import QtQuick.Window 2.14

Window {
    width: 900
    height: 600
    visible: true
    title: qsTr("GitLane")

    readonly property alias backendVersion: shell.backendVersion

    Shell {
        id: shell
        anchors.fill: parent
        backendVersion: appViewModel.backendVersion
    }
}
