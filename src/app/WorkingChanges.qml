import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: changes
    property var theme
    property var staged: []
    property var unstaged: []
    property string stateName
    color: theme.surface

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: changes.theme.gutter
        spacing: changes.theme.gap

        Text {
            text: qsTr("Working changes")
            color: changes.theme.text
            font.pixelSize: changes.theme.heading
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            objectName: "workingChangesState"
            visible: changes.stateName !== "ready" || !changes.staged.length && !changes.unstaged.length
            text: changes.stateName === "error" ? qsTr("Could not read working tree status.")
                : changes.stateName === "loading" ? qsTr("Reading working tree…")
                : changes.stateName === "bare" ? qsTr("This repository has no working tree.")
                : qsTr("No working changes.")
            wrapMode: Text.Wrap
            color: changes.stateName === "error" ? changes.theme.danger : changes.theme.muted
        }

        Repeater {
            model: [
                { label: qsTr("Unstaged"), files: changes.unstaged },
                { label: qsTr("Staged"), files: changes.staged }
            ]

            delegate: ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: modelData.files.length > 0
                visible: changes.stateName === "ready" && modelData.files.length > 0

                Text {
                    objectName: modelData.label + "StatusHeading"
                    text: qsTr("%1 · %2").arg(modelData.label).arg(modelData.files.length)
                    color: changes.theme.muted
                    font.bold: true
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: modelData.files
                    spacing: 3
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 34
                        radius: 5
                        color: changes.theme.raised

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            Text {
                                text: modelData.kind
                                color: modelData.kind === "D" || modelData.kind === "!" ? changes.theme.danger
                                    : modelData.kind === "A" ? changes.theme.green : changes.theme.amber
                                font.family: changes.theme.mono
                                font.bold: true
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.path
                                textFormat: Text.PlainText
                                elide: Text.ElideMiddle
                                color: changes.theme.text
                            }
                        }
                    }
                }
            }
        }

        Item { Layout.fillHeight: !changes.staged.length && !changes.unstaged.length }
    }
}
