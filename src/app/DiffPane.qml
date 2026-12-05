import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: pane
    signal investigateRequested(string mode, string path)
    property var theme
    property var diff
    property bool split: false
    color: theme.surface
    border.color: theme.line
    radius: theme.radius
    clip: true

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: !pane.diff ? "" : pane.diff.previousPath
                    ? pane.diff.previousPath + " → " + pane.diff.path : pane.diff.path
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: theme.text
                font.bold: true
                font.pixelSize: theme.body
            }
            ShellButton {
                theme: pane.theme
                visible: !!pane.diff && !!pane.diff.path
                label: qsTr("File history")
                onTriggered: pane.investigateRequested("history", pane.diff.path)
            }
            ShellButton {
                theme: pane.theme
                visible: !!pane.diff && !!pane.diff.path
                label: qsTr("Blame")
                onTriggered: pane.investigateRequested("blame", pane.diff.path)
            }
            ShellButton { theme: pane.theme; label: qsTr("Close diff"); onTriggered: if (pane.diff) pane.diff.clear() }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: Boolean(pane.diff) && (pane.diff.state === "text" || pane.diff.state === "loading")
            ShellButton { theme: pane.theme; label: qsTr("Inline"); selected: !pane.split; onTriggered: pane.split = false }
            ShellButton { theme: pane.theme; label: qsTr("Side by side"); selected: pane.split; onTriggered: pane.split = true }
            Item { Layout.fillWidth: true }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: Boolean(pane.diff) && (pane.diff.state === "text" || pane.diff.state === "loading")
            Repeater {
                model: [qsTr("Exact whitespace"), qsTr("Ignore amount"), qsTr("Ignore all")]
                delegate: ShellButton {
                    theme: pane.theme
                    label: modelData
                    selected: Boolean(pane.diff) && pane.diff.whitespace === index
                    onTriggered: if (pane.diff) pane.diff.whitespace = index
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: Boolean(pane.diff) && (pane.diff.state !== "text" || lines.count === 0 || pane.diff.truncated)
            text: !pane.diff ? "" : pane.diff.state === "loading" ? qsTr("Loading comparison…")
                : pane.diff.state === "large" ? qsTr("File exceeds the preview limit.")
                : pane.diff.state === "binary" ? qsTr("Binary comparison")
                : pane.diff.state === "unavailable" ? qsTr("Comparison unavailable.")
                : pane.diff.truncated ? qsTr("Preview limited to the first 6,000 changed and context lines.")
                : qsTr("No text changes with the current settings.")
            color: theme.muted
            font.pixelSize: theme.small
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Boolean(pane.diff) && (pane.diff.state === "binary" || pane.diff.state === "large")
            spacing: 8
            Repeater {
                model: pane.diff ? [pane.diff.before, pane.diff.after] : []
                delegate: Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: theme.canvas
                    radius: theme.radius
                    clip: true

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 6
                        Text {
                            Layout.fillWidth: true
                            text: index === 0 ? qsTr("Before") : qsTr("After")
                            color: theme.text
                            font.bold: true
                            font.pixelSize: theme.small
                        }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.id ? qsTr("%1 bytes · %2").arg(modelData.size).arg(modelData.id.slice(0, 12))
                                : qsTr("File does not exist")
                            elide: Text.ElideRight
                            color: theme.muted
                            font.family: theme.mono
                            font.pixelSize: theme.small
                        }
                        Image {
                            objectName: "diffPreviewImage"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            fillMode: Image.PreserveAspectFit
                            source: modelData.image || ""
                        }
                    }
                }
            }
        }

        RowLayout {
            visible: pane.split && horizontal.visible
            Layout.fillWidth: true
            spacing: 0

            Text {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: qsTr("Before")
                color: theme.muted
                font.pixelSize: theme.small
            }

            Text {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: qsTr("After")
                color: theme.muted
                font.pixelSize: theme.small
            }
        }

        Flickable {
            id: horizontal
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Boolean(pane.diff) && pane.diff.state === "text" && lines.count > 0
            clip: true
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: Math.max(width, Math.min(16384, (pane.diff ? pane.diff.columns * 8 + 82 : 82) * (pane.split ? 2 : 1)))
            contentHeight: height
            onContentWidthChanged: contentX = 0

            ListView {
                id: lines
                objectName: "diffLines"
                // Keep both line-number gutters and both columns on screen while the code pans.
                x: horizontal.contentX
                width: horizontal.width
                height: horizontal.height
                clip: true
                model: pane.diff || null
                boundsBehavior: Flickable.StopAtBounds
                cacheBuffer: 72
                delegate: Item {
                    width: lines.width
                    height: model.diffRow.header || pane.split || model.diffRow.context
                        || model.diffRow.old < 0 || model.diffRow.next < 0 ? 23 : 46
                    visible: true

                    Text {
                        visible: Boolean(model.diffRow.header)
                        x: 7
                        anchors.verticalCenter: parent.verticalCenter
                        text: model.diffRow.header || ""
                        textFormat: Text.PlainText
                        color: theme.accent
                        font.family: theme.mono
                        font.pixelSize: theme.small
                    }

                    DiffCell {
                        visible: !model.diffRow.header && (pane.split || model.diffRow.context || model.diffRow.old >= 0)
                        width: pane.split ? parent.width / 2 : parent.width
                        height: 23
                        theme: pane.theme
                        textOffset: horizontal.contentX / (pane.split ? 2 : 1)
                        content: model.diffRow.left || ""
                        number: model.diffRow.old >= 0 ? String(model.diffRow.old) : ""
                        change: !model.diffRow.context && model.diffRow.old >= 0 ? "deleted" : ""
                        marker: change === "deleted" ? "−" : ""
                    }

                    DiffCell {
                        visible: !model.diffRow.header && (pane.split || !model.diffRow.context && model.diffRow.next >= 0)
                        width: pane.split ? parent.width / 2 : parent.width
                        x: pane.split ? width : 0
                        y: !pane.split && model.diffRow.old >= 0 ? 23 : 0
                        height: 23
                        theme: pane.theme
                        textOffset: horizontal.contentX / (pane.split ? 2 : 1)
                        content: model.diffRow.right || ""
                        number: model.diffRow.next >= 0 ? String(model.diffRow.next) : ""
                        change: !model.diffRow.context && model.diffRow.next >= 0 ? "added" : ""
                        marker: change === "added" ? "+" : ""
                    }

                    Rectangle {
                        visible: pane.split && !model.diffRow.header
                        x: parent.width / 2
                        width: 1
                        height: parent.height
                        color: theme.line
                    }
                }
            }
        }

        Item { Layout.fillHeight: true; visible: !horizontal.visible && !(pane.diff && (pane.diff.state === "binary" || pane.diff.state === "large")) }
    }
}
