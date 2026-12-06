import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: review
    property var theme
    property var details: ({})
    property bool writable: false
    property int hunk: -1
    property var lines: []
    readonly property bool partial: details.state === "text"
    readonly property bool applicable: partial || details.state === "whole"
    readonly property string action: details.action === 2 ? qsTr("Discard")
        : details.action === 1 ? qsTr("Unstage") : qsTr("Stage")
    signal closed()
    signal directionRequested(bool discard)
    signal applied(int level, int hunk, var lines)
    onDetailsChanged: { hunk = -1; lines = [] }
    color: theme.surface

    function applySelection(level, chosenHunk, chosenLines) {
        forceActiveFocus()
        applied(level, chosenHunk, chosenLines)
    }

    function select(row) {
        if (!partial)
            return
        if (row.hunk >= 0) {
            hunk = hunk === row.hunk ? -1 : row.hunk
            lines = []
        } else if (row.line >= 0) {
            var next = lines.slice()
            var index = next.indexOf(row.line)
            if (index < 0)
                next.push(row.line)
            else
                next.splice(index, 1)
            lines = next
            hunk = -1
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: review.details.path || ""
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: theme.text
                font.bold: true
                font.pixelSize: theme.heading
            }
            ShellButton {
                theme: review.theme
                visible: !review.details.staged
                enabled: review.writable
                label: review.details.action === 2 ? qsTr("Review stage") : qsTr("Review discard")
                onTriggered: { review.forceActiveFocus(); review.directionRequested(review.details.action !== 2) }
                objectName: "switchPatchDirection"
            }
            ShellButton { theme: review.theme; label: qsTr("Close"); onTriggered: { review.forceActiveFocus(); review.closed() } }
        }

        Text {
            Layout.fillWidth: true
            visible: !!review.details.error || !review.partial || review.details.action === 2
            color: review.details.error ? theme.danger : theme.muted
            wrapMode: Text.Wrap
            text: review.details.error || (review.details.state === "loading" ? qsTr("Reading diff…")
                : review.details.state === "large" ? qsTr("This diff exceeds the patch preview limit.")
                : review.details.state === "binary" ? qsTr("Binary files cannot be edited as patches.")
                : review.details.state === "whole" ? qsTr("Apply this change as a whole file.")
                : review.details.state === "unavailable" ? qsTr("No supported patch is available.")
                : qsTr("Review what will change in the working tree before discarding."))
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: review.details.lines || []
            delegate: Rectangle {
                width: ListView.view.width
                height: rowText.implicitHeight + 8
                property bool selectable: review.partial && (modelData.hunk >= 0 || modelData.line >= 0)
                property bool selected: modelData.hunk >= 0 ? review.hunk === modelData.hunk
                    : review.lines.indexOf(modelData.line) >= 0
                color: selected ? review.theme.accentFill : review.theme.canvas
                border.width: activeFocus ? 2 : 0
                border.color: review.theme.focus
                objectName: modelData.hunk >= 0 ? "patchHunkRow" : modelData.line >= 0 ? "patchLineRow" : ""
                activeFocusOnTab: selectable
                Accessible.role: selectable ? Accessible.CheckBox : Accessible.StaticText
                Accessible.checkable: selectable
                Accessible.checked: selected
                Accessible.name: modelData.hunk >= 0 ? qsTr("Hunk %1: %2").arg(modelData.hunk + 1).arg(modelData.text)
                    : modelData.text
                Accessible.onPressAction: if (selectable) review.select(modelData)
                Accessible.onToggleAction: if (selectable) review.select(modelData)
                Keys.onSpacePressed: review.select(modelData)
                Keys.onReturnPressed: review.select(modelData)
                Keys.onEnterPressed: review.select(modelData)

                Text {
                    id: rowText
                    Accessible.ignored: true
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: 7
                    text: modelData.text
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.family: review.theme.mono
                    font.pixelSize: review.theme.small
                    color: modelData.text.charAt(0) === "+" ? review.theme.green
                        : modelData.text.charAt(0) === "-" ? review.theme.danger : review.theme.text
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: parent.selectable
                    onClicked: { parent.forceActiveFocus(); review.select(modelData) }
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            Layout.preferredHeight: childrenRect.height
            spacing: 6
            ShellButton {
                objectName: "applyPatchFile"
                theme: review.theme
                label: qsTr("%1 file").arg(review.action)
                enabled: review.writable && review.applicable
                onTriggered: review.applySelection(0, -1, [])
            }
            ShellButton {
                objectName: "applyPatchHunk"
                theme: review.theme
                label: qsTr("%1 hunk").arg(review.action)
                visible: review.partial
                enabled: review.writable && review.hunk >= 0
                onTriggered: review.applySelection(1, review.hunk, [])
            }
            ShellButton {
                objectName: "applyPatchLines"
                theme: review.theme
                label: qsTr("%1 selected lines").arg(review.action)
                visible: review.partial
                enabled: review.writable && review.lines.length > 0
                onTriggered: review.applySelection(2, -1, review.lines)
            }
        }
    }
}
