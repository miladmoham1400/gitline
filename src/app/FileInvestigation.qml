import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: panel
    property var theme
    property var controller
    readonly property var detail: controller ? controller.fileInvestigation : ({})
    property string mode: "history"
    property string revision: ""
    signal closed()

    color: theme.canvas
    clip: true

    function start(nextMode, path, commit) {
        mode = nextMode
        pathInput.text = path
        revision = commit || ""
        if (path.length > 0)
            controller.inspectFile(mode, path, revision)
        else
            pathInput.focusInput()
    }

    function submit(selectedMode) {
        mode = selectedMode
        revision = ""
        if (pathInput.text.length > 0) controller.inspectFile(mode, pathInput.text)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: panel.mode === "blame" ? qsTr("File blame") : qsTr("File history")
                color: theme.text
                font.bold: true
                font.pixelSize: theme.body
            }
            ShellButton { theme: panel.theme; label: qsTr("Close"); onTriggered: panel.closed() }
        }

        RowLayout {
            Layout.fillWidth: true
            ToolField {
                id: pathInput
                objectName: "investigationPath"
                theme: panel.theme
                hint: qsTr("Repository-relative file path")
                Layout.fillWidth: true
                onAccepted: panel.submit(panel.mode)
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("History")
                selected: panel.mode === "history"
                enabled: !!panel.controller && !panel.controller.gitUnavailable && pathInput.text.length > 0
                onTriggered: panel.submit("history")
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Blame")
                selected: panel.mode === "blame"
                enabled: pathInput.text.length > 0
                onTriggered: panel.submit("blame")
            }
        }

        Text {
            Layout.fillWidth: true
            color: theme.muted
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: panel.detail.mode === panel.mode && panel.detail.path === pathInput.text
                ? (panel.detail.state === "loading" ? qsTr("Reading Git history…")
                : panel.detail.state === "missing" ? qsTr("This revision does not contain the file.")
                : panel.detail.state === "large" ? qsTr("The file or history exceeds the preview limit.")
                : panel.detail.state === "binary" ? qsTr("Line blame is available for regular text files.")
                : panel.detail.state === "unavailable" ? qsTr("Git could not read this file or revision.")
                : panel.detail.state === "empty" ? qsTr("No lines or file history to show.")
                : qsTr("%1 at %2").arg(panel.detail.path).arg((panel.detail.revision || "").slice(0, 10))
                    + (panel.detail.truncated ? " · " + qsTr("Preview limit reached") : ""))
                : qsTr("Enter a path or open a file from its diff.")
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 3
            boundsBehavior: Flickable.StopAtBounds
            model: panel.detail.mode === panel.mode && panel.detail.path === pathInput.text ? panel.detail.rows || [] : []
            delegate: Rectangle {
                id: row
                width: ListView.view.width
                height: panel.mode === "blame" ? 29 : 49
                color: activeFocus || pointer.containsMouse ? theme.accentFill : theme.surface
                radius: theme.radius
                activeFocusOnTab: panel.mode === "history" && !modelData.deleted
                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.subject || (qsTr("Line %1").arg(modelData.line))
                function openBlame() {
                    if (panel.mode === "history" && !modelData.deleted)
                        panel.start("blame", modelData.path, modelData.id)
                }
                Accessible.onPressAction: openBlame()
                Keys.onReturnPressed: openBlame()
                MouseArea {
                    id: pointer
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: panel.mode === "history" && !modelData.deleted
                    onClicked: row.openBlame()
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 7
                    anchors.rightMargin: 7
                    Text {
                        visible: panel.mode === "blame"
                        Layout.preferredWidth: 32
                        text: visible ? modelData.line : ""
                        horizontalAlignment: Text.AlignRight
                        color: theme.muted
                        font.family: theme.mono
                    }
                    Column {
                        Layout.preferredWidth: panel.mode === "blame" ? Math.min(155, row.width * 0.34) : 88
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            color: theme.accent
                            font.pixelSize: theme.small
                            text: modelData.id.slice(0, 10)
                        }
                        Text {
                            visible: panel.mode === "history"
                            text: modelData.date || ""
                            color: theme.muted
                            font.pixelSize: theme.small
                        }
                    }
                    Column {
                        Layout.fillWidth: true
                        Text {
                            width: parent.width
                            color: theme.text
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.family: panel.mode === "blame" ? theme.mono : ""
                            text: panel.mode === "blame" ? modelData.content : modelData.subject
                        }
                        Text {
                            width: parent.width
                            visible: panel.mode === "history"
                            color: theme.muted
                            font.pixelSize: theme.small
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: (modelData.author || "") + " · " + modelData.path
                                + (modelData.previousPath ? " ← " + modelData.previousPath : "")
                                + (modelData.deleted ? " · " + qsTr("Deleted") : "")
                        }
                    }
                    Text {
                        visible: panel.mode === "blame"
                        Layout.maximumWidth: Math.min(135, row.width * 0.24)
                        text: modelData.author || ""
                        textFormat: Text.PlainText
                        color: theme.muted
                        elide: Text.ElideRight
                        font.pixelSize: theme.small
                    }
                }
            }
        }
    }
}
