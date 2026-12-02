import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: staging
    property var theme
    property bool showDiff: false

    color: theme.surface

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: staging.height < 520 ? 16 : theme.gutter
        spacing: staging.height < 520 ? 8 : theme.gap

        Text { text: qsTr("Working changes"); color: theme.text; font.pixelSize: theme.heading; font.bold: true }
        Text { text: qsTr("Unstaged · 2"); color: theme.muted; font.pixelSize: theme.small; font.bold: true }

        Repeater {
            model: [
                { status: "M", file: "src/workspace.cpp", tint: theme.amber },
                { status: "A", file: "tests/tst_workspace.cpp", tint: theme.green }
            ]
            delegate: Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                radius: 5
                color: theme.raised

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10
                    Text { text: modelData.status; color: modelData.tint; font.bold: true; font.family: theme.mono; font.pixelSize: theme.small }
                    Text { text: modelData.file; color: theme.text; font.pixelSize: theme.small }
                }
            }
        }

        Text { text: qsTr("Staged · 1"); color: theme.muted; font.pixelSize: theme.small; font.bold: true }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            radius: 5
            color: theme.raised
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("M   docs/workspace.md")
                color: theme.text
                font.pixelSize: theme.small
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 86
            visible: staging.showDiff
            radius: theme.radius
            color: theme.canvas
            border.color: theme.line

            Column {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 5
                Text { text: qsTr("src/workspace.cpp  ·  Preview"); color: theme.muted; font.pixelSize: theme.small }
                Text { text: "-    return defaultWorkspace();"; color: theme.danger; font.family: theme.mono; font.pixelSize: theme.small }
                Text { text: "+    return restoreWorkspace();"; color: theme.green; font.family: theme.mono; font.pixelSize: theme.small }
            }
        }

        Item { Layout.fillHeight: true }

        Text { text: qsTr("Commit message"); color: theme.text; font.pixelSize: theme.body; font.bold: true }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 46
            radius: theme.radius
            color: theme.canvas
            border.color: theme.line
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Describe the staged changes")
                color: theme.muted
                font.pixelSize: theme.small
            }
        }

        ShellButton {
            Layout.fillWidth: true
            theme: staging.theme
            label: qsTr("Commit staged files")
            enabled: false
        }
    }
}
