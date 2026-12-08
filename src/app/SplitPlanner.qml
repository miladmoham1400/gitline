import QtQuick 2.14
import QtQuick.Layouts 1.14

FocusScope {
    id: planner
    property var theme
    property var controller
    readonly property var preview: controller && controller.splitPreview ? controller.splitPreview : ({})
    readonly property var paths: preview.paths || []
    readonly property var descendants: preview.descendants || []
    readonly property bool stale: !!preview.head && (controller.historyHead.id !== preview.head ||
                                                      controller.historyHead.branch !== preview.branch)
    property var firstPaths: []
    signal closed()
    signal modelSplitRequested()

    function applyModelSplit(suggestion) {
        firstPaths = suggestion.firstPaths
        firstMessage.text = suggestion.firstMessage
        secondMessage.text = suggestion.secondMessage
    }

    function openPlanner() {
        closeButton.forceActiveFocus()
    }

    function togglePath(path) {
        var selection = firstPaths.slice()
        var position = selection.indexOf(path)
        if (position === -1)
            selection.push(path)
        else
            selection.splice(position, 1)
        firstPaths = selection
    }

    onPreviewChanged: {
        firstPaths = []
        firstMessage.text = preview.subject || ""
        secondMessage.text = ""
    }
    Keys.onEscapePressed: closed()

    Rectangle {
        anchors.fill: parent
        color: theme.canvas
        MouseArea { anchors.fill: parent }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: qsTr("Split commit")
                color: theme.text
                font.pixelSize: theme.heading
                font.bold: true
            }
            ShellButton {
                id: closeButton
                theme: planner.theme
                label: qsTr("Cancel")
                onTriggered: planner.closed()
            }
        }

        Text {
            Layout.fillWidth: true
            text: planner.preview.pending ? qsTr("Reading commit changes…")
                : planner.preview.error || (planner.stale ? qsTr("The checked-out branch changed. Open a new preview.")
                : planner.preview.subject || "")
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: planner.preview.error || planner.stale ? theme.danger : theme.muted
        }

        Text {
            Layout.fillWidth: true
            visible: planner.paths.length > 0
            text: qsTr("Select files for the first commit. Remaining files go in the second.")
            color: theme.muted
            wrapMode: Text.Wrap
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 55
            visible: planner.paths.length > 0
            clip: true
            spacing: 3
            model: planner.paths
            delegate: ShellButton {
                objectName: "splitPath:" + modelData
                theme: planner.theme
                width: ListView.view.width
                elideLabel: true
                selected: planner.firstPaths.indexOf(modelData) !== -1
                label: (selected ? qsTr("First · ") : qsTr("Second · ")) + modelData
                onTriggered: planner.togglePath(modelData)
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: planner.paths.length > 0
            Text {
                text: qsTr("First commit · %1 file(s)").arg(planner.firstPaths.length)
                color: theme.text
            }
            ToolField {
                id: firstMessage
                objectName: "splitFirstMessage"
                Layout.fillWidth: true
                maximumLength: 500
                theme: planner.theme
                hint: qsTr("First commit message")
            }
            Text {
                text: qsTr("Second commit · %1 file(s)").arg(planner.paths.length - planner.firstPaths.length)
                color: theme.text
            }
            ToolField {
                id: secondMessage
                objectName: "splitSecondMessage"
                Layout.fillWidth: true
                maximumLength: 500
                theme: planner.theme
                hint: qsTr("Second commit message")
            }
            Text {
                Layout.fillWidth: true
                visible: planner.descendants.length > 0
                text: qsTr("Followed by %1 existing commit(s), in the order shown.").arg(planner.descendants.length)
                color: theme.muted
                wrapMode: Text.Wrap
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 58)
                visible: planner.descendants.length > 0
                clip: true
                model: planner.descendants
                delegate: Text {
                    width: ListView.view.width
                    color: theme.muted
                    text: modelData.id.slice(0, 8) + "  " + modelData.subject
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }
            }
            ShellButton {
                objectName: "modelSplitSuggestion"
                theme: planner.theme
                visible: !!planner.controller && !!planner.controller.modelConnectivity
                enabled: !planner.stale && planner.paths.length > 1
                label: qsTr("Suggest split with model")
                onTriggered: planner.modelSplitRequested()
            }
            ShellButton {
                objectName: "confirmSplit"
                theme: planner.theme
                label: qsTr("Confirm split")
                enabled: !planner.stale && !!planner.controller && planner.controller.historyWritable
                      && planner.firstPaths.length > 0 && planner.firstPaths.length < planner.paths.length
                      && !!firstMessage.text.trim() && !!secondMessage.text.trim()
                onTriggered: {
                    planner.controller.runSplit(planner.firstPaths, firstMessage.text, secondMessage.text)
                    planner.closed()
                }
            }
        }

        Item { Layout.fillHeight: true; visible: planner.paths.length === 0 }
    }
}
