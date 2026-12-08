import QtQuick 2.14
import QtQuick.Layouts 1.14

FocusScope {
    id: panel
    property var theme
    property var controller
    readonly property var workflow: controller ? controller.modelWorkflow : ({})
    readonly property var client: controller ? controller.modelConnectivity : null
    readonly property var request: client ? client.state : ({})
    readonly property bool reviewing: !!workflow.review && request.previewId === workflow.review
    readonly property bool hasAnswer: !!workflow.review && request.completedReview === workflow.review
    property string acceptanceError: ""
    signal closed()
    signal accepted(var result)

    function title() {
        switch (workflow.action) {
        case "message": return qsTr("Draft commit message")
        case "explain": return qsTr("Explain commit")
        case "pull": return qsTr("Draft pull request description")
        case "split": return qsTr("Suggest commit split")
        case "conflict": return qsTr("Get conflict guidance")
        default: return qsTr("Model suggestion")
        }
    }

    onVisibleChanged: if (visible) {
        acceptanceError = ""
        content.contentY = 0
        dismiss.forceActiveFocus()
    }
    onReviewingChanged: content.contentY = 0
    onHasAnswerChanged: content.contentY = 0
    Keys.onEscapePressed: panel.closed()

    Rectangle { anchors.fill: parent; color: "#99000000" }
    MouseArea { anchors.fill: parent; onClicked: panel.closed() }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(780, parent.width - 24)
        height: parent.height - 24
        radius: theme.radius
        color: theme.canvas
        border.color: theme.line
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: theme.gutter
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; color: theme.text; font.bold: true; text: panel.title(); wrapMode: Text.Wrap }
                ShellButton {
                    id: dismiss
                    theme: panel.theme
                    label: panel.hasAnswer ? qsTr("Close") : qsTr("Cancel")
                    onTriggered: panel.closed()
                }
            }

            Text {
                Layout.fillWidth: true
                color: theme.muted
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: panel.workflow.preparing ? qsTr("Reading local Git context…")
                    : panel.workflow.error || panel.acceptanceError ||
                      (panel.reviewing ? qsTr("Review the destination and exact payload before sending.")
                      : panel.hasAnswer ? qsTr("Model response") : panel.request.status || "")
            }
            Text {
                Layout.fillWidth: true
                visible: panel.reviewing
                color: theme.accent
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
                text: panel.reviewing ? qsTr("POST %1").arg(panel.request.destination) : ""
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: theme.surface
                border.color: theme.line
                radius: theme.radius
                visible: panel.reviewing || panel.hasAnswer

                Flickable {
                    id: content
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    contentHeight: Math.max(height, body.contentHeight)
                    contentWidth: width
                    TextEdit {
                        id: body
                        objectName: "modelWorkflowText"
                        width: content.width
                        height: content.contentHeight
                        color: theme.text
                        readOnly: true
                        activeFocusOnTab: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        textFormat: TextEdit.PlainText
                        Accessible.name: panel.reviewing ? qsTr("Exact request JSON") : qsTr("Model response")
                        text: panel.reviewing ? panel.request.payload || ""
                            : panel.hasAnswer ? panel.request.response || "" : ""
                    }
                }
            }

            Item { Layout.fillHeight: true; visible: !panel.reviewing && !panel.hasAnswer }

            Flow {
                Layout.fillWidth: true
                spacing: 6
                ShellButton {
                    objectName: "sendModelWorkflow"
                    theme: panel.theme
                    visible: panel.reviewing
                    label: qsTr("Send reviewed request")
                    onTriggered: panel.client.confirm(panel.workflow.review)
                }
                ShellButton {
                    objectName: "acceptModelWorkflow"
                    theme: panel.theme
                    visible: panel.hasAnswer && panel.workflow.action !== "explain"
                    label: panel.workflow.action === "conflict" ? qsTr("Keep guidance") : qsTr("Use suggestion")
                    onTriggered: {
                        var result = panel.controller.acceptModelWorkflow()
                        if (result.error) {
                            panel.acceptanceError = result.error
                            return
                        }
                        if (result.text || result.firstPaths) panel.accepted(result)
                    }
                }
            }
        }
    }
}
