import QtQuick 2.14

Rectangle {
    id: shell
    property string backendVersion

    color: "#171d25"

    Column {
        anchors.centerIn: parent
        spacing: 10

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("GitLane")
            color: "#f0f3f6"
            font.pixelSize: 28
            font.bold: true
        }

        Text {
            objectName: "backendLabel"
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("libgit2 %1").arg(shell.backendVersion)
            color: "#a9b5c3"
        }
    }
}
