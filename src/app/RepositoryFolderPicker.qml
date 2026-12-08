import QtQuick 2.14
import QtQuick.Layouts 1.14

FocusScope {
    id: picker
    property var theme
    property var controller
    readonly property var folders: controller ? controller.repositoryFolders : ({})
    signal chosen(string folder)
    signal dismissed()

    property string requestedLocation: ""

    function browse(folder) {
        requestedLocation = folder
        location.text = folder
        if (controller)
            controller.browseRepositoryFolders(folder)
        Qt.callLater(function() { if (picker.visible) location.focusInput() })
    }

    function start() { browse("") }

    function choose() {
        if (location.text.trim() !== "")
            picker.chosen(location.text)
    }

    onFoldersChanged: {
        if (visible && folders.path && location.text === requestedLocation) {
            requestedLocation = folders.path
            location.text = folders.path
        }
    }
    Keys.onEscapePressed: dismissed()

    Rectangle { anchors.fill: parent; color: "#99000000" }
    MouseArea { anchors.fill: parent; onClicked: picker.dismissed() }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(640, parent.width - 32)
        height: Math.min(460, parent.height - 32)
        radius: theme.radius
        color: theme.canvas
        border.color: theme.line
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: theme.gutter
            spacing: 9

            Text {
                Layout.fillWidth: true
                color: theme.text
                font.bold: true
                font.pixelSize: theme.heading
                text: qsTr("Open a repository")
                Accessible.role: Accessible.Heading
            }

            RowLayout {
                Layout.fillWidth: true
                ShellButton {
                    theme: picker.theme
                    label: qsTr("Up")
                    enabled: !!picker.folders.parent && !picker.folders.loading
                    onTriggered: picker.browse(picker.folders.parent)
                }
                ToolField {
                    id: location
                    objectName: "repositoryFolderLocation"
                    Layout.fillWidth: true
                    theme: picker.theme
                    hint: qsTr("Repository folder path")
                    onAccepted: picker.choose()
                }
                ShellButton {
                    theme: picker.theme
                    label: qsTr("Browse")
                    enabled: !!picker.controller && location.text.trim() !== ""
                    onTriggered: picker.browse(location.text)
                }
            }

            ListView {
                id: list
                objectName: "repositoryFolderList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 3
                model: picker.folders.entries || []
                delegate: ShellButton {
                    objectName: "repositoryFolder:" + modelData.name
                    theme: picker.theme
                    width: list.width
                    elideLabel: true
                    label: modelData.name || modelData.path
                    Accessible.description: qsTr("Browse this folder")
                    onActiveFocusChanged: if (activeFocus) list.positionViewAtIndex(index, ListView.Contain)
                    onTriggered: picker.browse(modelData.path)
                }
                Text {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    color: theme.muted
                    text: picker.folders.loading ? qsTr("Loading folders…")
                        : picker.folders.error || qsTr("No subfolders")
                    textFormat: Text.PlainText
                    width: Math.min(implicitWidth, list.width)
                    wrapMode: Text.Wrap
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                ShellButton {
                    theme: picker.theme
                    label: qsTr("Cancel")
                    onTriggered: picker.dismissed()
                }
                ShellButton {
                    objectName: "openChosenRepositoryFolder"
                    theme: picker.theme
                    label: qsTr("Open folder")
                    enabled: location.text.trim() !== ""
                    onTriggered: picker.choose()
                }
            }
        }
    }
}
