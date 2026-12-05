import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: panel
    property var theme
    property var controller
    readonly property var review: controller ? controller.recoveryReview : ({})
    readonly property bool busy: !!controller && (controller.recoveryBusy || controller.changesBusy)
    property string confirmation: ""
    readonly property bool hasJournal: !!controller && controller.recoveryRows.some(function(row) {
        return row.phase !== "reflog"
    })
    signal closed()

    color: theme.canvas
    clip: true
    onVisibleChanged: {
        confirmation = ""
        if (visible && controller)
            controller.refreshRecovery()
    }
    onReviewChanged: confirmation = ""
    Keys.onEscapePressed: {
        if (confirmation) confirmation = ""
        else closed()
    }

    function phaseLabel(phase) {
        switch (phase) {
        case "reflog": return qsTr("Reflog")
        case "prepared": return qsTr("Interrupted")
        case "restoring": return qsTr("Restore interrupted")
        case "completed": return qsTr("Completed")
        case "undone": return qsTr("Restored")
        case "unused":
        case "preparing": return qsTr("Stopped before execution")
        case "pruning": return qsTr("Cleanup pending")
        default: return qsTr("Unavailable")
        }
    }

    function entries() {
        var result = []
        function add(label, values) {
            if (!values || values.length === 0)
                return
            result.push({label: label, heading: true})
            for (var i = 0; i < values.length; i++)
                result.push({label: values[i], heading: false})
        }
        if (review.phase === "reflog") {
            add(qsTr("Reference"), [review.ref])
            add(qsTr("Before"), [review.before])
            add(qsTr("After"), [review.after])
            return result
        }
        if (review.phase === "undone" && review.originalUtc)
            add(qsTr("Original snapshot"), [review.originalUtc])
        add(qsTr("Changed since the journal snapshot"), review.differences)
        add(qsTr("References"), review.refs)
        add(qsTr("Working files"), review.paths)
        return result
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: qsTr("Recovery timeline")
                color: theme.text
                font.pixelSize: theme.body
                font.bold: true
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Refresh")
                enabled: !panel.busy
                onTriggered: { panel.confirmation = ""; panel.controller.refreshRecovery() }
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Close")
                onTriggered: { panel.forceActiveFocus(); panel.closed() }
            }
        }

        Text {
            Layout.fillWidth: true
            color: theme.muted
            font.pixelSize: theme.small
            wrapMode: Text.Wrap
            text: qsTr("Review reference changes and local undo snapshots for this worktree.")
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: panel.width >= 700 ? 2 : 1
            columnSpacing: 8
            rowSpacing: 7

            ListView {
                id: history
                objectName: "recoveryHistory"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 55
                Layout.preferredHeight: panel.width < 700 ? 125 : -1
                Layout.preferredWidth: panel.width >= 700 ? 280 : -1
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                spacing: 3
                model: panel.controller ? panel.controller.recoveryRows : []
                delegate: Rectangle {
                    objectName: "recoveryEntry:" + modelData.id
                    width: history.width
                    height: 45
                    color: panel.review.id === modelData.id ? theme.accentFill : theme.surface
                    border.color: activeFocus ? theme.accent : theme.line
                    radius: theme.radius
                    activeFocusOnTab: true
                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.summary + " · " + panel.phaseLabel(modelData.phase)
                    Accessible.onPressAction: panel.controller.reviewRecovery(modelData.id)
                    Keys.onReturnPressed: panel.controller.reviewRecovery(modelData.id)
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            parent.forceActiveFocus()
                            panel.confirmation = ""
                            panel.controller.reviewRecovery(modelData.id)
                        }
                    }
                    Column {
                        anchors.fill: parent
                        anchors.margins: 6
                        Text {
                            width: parent.width
                            text: modelData.summary
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: theme.text
                        }
                        Text {
                            width: parent.width
                            text: panel.phaseLabel(modelData.phase) + " · " + modelData.utc
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: theme.muted
                            font.pixelSize: theme.small
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 5

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    font.bold: true
                    color: theme.text
                    wrapMode: Text.Wrap
                    text: panel.review.summary || (history.count ? qsTr("Select an entry to review.")
                        : panel.busy ? qsTr("Reading the journal…") : qsTr("No recovery entries."))
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!panel.review.id && panel.review.phase !== "reflog"
                    text: qsTr("%1 · %2").arg(panel.phaseLabel(panel.review.phase)).arg(panel.review.scopes || "")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: theme.muted
                    font.pixelSize: theme.small
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!panel.review.id
                    wrapMode: Text.Wrap
                    color: panel.review.state === "changed" || panel.review.state === "unavailable" ? theme.danger : theme.muted
                    text: panel.review.phase === "reflog" ? qsTr("Read-only reference event. Restore requires a journal snapshot.")
                        : panel.review.state === "changed" ? qsTr("The repository changed after this entry. Restore is blocked.")
                        : panel.review.state === "unavailable" ? qsTr("The snapshot or its backup refs could not be verified.")
                        : panel.review.phase === "prepared" ? qsTr("The operation was interrupted. Confirm only after reviewing the differences.")
                        : panel.review.phase === "restoring" ? qsTr("A previous restore was interrupted. Review the current state before resuming.")
                        : panel.review.state === "ready" ? qsTr("The snapshot is ready to restore.")
                        : ""
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 40
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: panel.entries()
                    delegate: Text {
                        width: ListView.view.width
                        height: implicitHeight + 4
                        text: modelData.label
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        color: modelData.heading ? theme.text : theme.muted
                        font.bold: modelData.heading
                        font.pixelSize: theme.small
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: theme.muted
            text: panel.confirmation === "prune"
                ? qsTr("Remove eligible entries older than 30 days, keeping the 20 newest finished entries and all interrupted operations?")
                : panel.confirmation === "restore"
                ? qsTr("Replace the listed local state with the journal snapshot?")
                : panel.controller ? panel.controller.recoveryFeedback : ""
        }

        Flow {
            Layout.fillWidth: true
            spacing: 6
            ShellButton {
                objectName: "restoreRecovery"
                theme: panel.theme
                visible: !!panel.review.id && panel.review.phase !== "reflog" && panel.confirmation !== "prune"
                enabled: !panel.busy && panel.review.state === "ready"
                label: panel.confirmation === "restore" ? qsTr("Confirm restore")
                    : panel.review.phase === "restoring" ? qsTr("Resume restore") : qsTr("Restore")
                onTriggered: {
                    if (panel.confirmation === "restore") {
                        panel.confirmation = ""
                        panel.controller.restoreReviewedRecovery(panel.review.id)
                    } else panel.confirmation = "restore"
                }
            }
            ShellButton {
                objectName: "pruneRecovery"
                theme: panel.theme
                visible: panel.confirmation !== "restore"
                enabled: !panel.busy && panel.hasJournal
                label: panel.confirmation === "prune" ? qsTr("Confirm cleanup") : qsTr("Clean up expired entries")
                onTriggered: {
                    if (panel.confirmation === "prune") {
                        panel.confirmation = ""
                        panel.controller.pruneRecovery()
                    } else panel.confirmation = "prune"
                }
            }
            ShellButton {
                theme: panel.theme
                visible: panel.confirmation !== ""
                label: qsTr("Cancel")
                onTriggered: { panel.forceActiveFocus(); panel.confirmation = "" }
            }
        }
    }
}
