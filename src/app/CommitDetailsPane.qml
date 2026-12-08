import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: panel
    property var theme
    property var historyController
    property bool showingActions: false
    property var preview: ({})
    readonly property bool comparing: !!details.comparisonBase
    readonly property bool mergeCommit: (details.parents || []).length > 1
    onSelectedCommitChanged: { showingActions = false; preview = ({}) }

    function review(action, label, explanation) {
        var head = historyController.historyHead
        preview = {action: action, label: label, explanation: explanation, commit: selectedCommit,
                   head: head.id, branch: head.branch, tab: historyController.activeRepository}
        cancelAction.forceActiveFocus()
    }
    property var details: ({})
    property var changedFiles
    property string selectedCommit
    property bool pending: false
    signal explainRequested()
    signal folderRequested(int row)
    signal fileRequested(int row)
    signal splitRequested(string commit)

    color: theme.surface
    border.color: theme.line
    radius: theme.radius
    clip: true

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: panel.comparing ? qsTr("Range diff") : qsTr("Commit details")
                color: theme.text
                font.pixelSize: theme.body
                font.bold: true
                elide: Text.ElideRight
            }
            ShellButton {
                theme: panel.theme
                visible: !!panel.historyController && !!panel.details.id
                label: panel.showingActions ? qsTr("Close") : qsTr("Actions")
                selected: panel.showingActions
                onTriggered: {
                    panel.preview = ({})
                    panel.showingActions = !panel.showingActions
                }
            }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: panel.showingActions && !!panel.historyController
            clip: true
            contentWidth: width
            contentHeight: actionList.implicitHeight
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: actionList
                width: parent.width
                spacing: 4

                Repeater {
                    model: [
                        {id: "pick", label: qsTr("Cherry-pick"), description: qsTr("Apply this commit to the current HEAD.")},
                        {id: "revert", label: qsTr("Revert"), description: qsTr("Create a commit that reverses this commit.")},
                        {id: "soft", label: qsTr("Soft reset"), description: qsTr("Move HEAD. Keep the index and working files.")},
                        {id: "mixed", label: qsTr("Mixed reset"), description: qsTr("Move HEAD and replace the index. Keep working files.")},
                        {id: "hard", label: qsTr("Hard reset"), description: qsTr("Move HEAD and replace the index and affected working files.")}
                    ]
                    delegate: ShellButton {
                        theme: panel.theme
                        visible: !panel.preview.action
                        enabled: panel.historyController ? panel.historyController.historyWritable : false
                        label: modelData.label
                        onTriggered: panel.review(modelData.id, modelData.label, modelData.description
                            + (panel.mergeCommit && (modelData.id === "pick" || modelData.id === "revert")
                               ? " " + qsTr("Uses the first parent as the mainline.") : ""))
                    }
                }

                ShellButton {
                    theme: panel.theme
                    objectName: "explainCommitAction"
                    visible: !panel.preview.action && !!panel.historyController && !!panel.historyController.modelConnectivity
                    enabled: !!panel.selectedCommit
                    label: qsTr("Explain with model")
                    onTriggered: {
                        panel.showingActions = false
                        panel.explainRequested()
                    }
                }
                ShellButton {
                    theme: panel.theme
                    objectName: "splitCommitAction"
                    visible: !panel.preview.action && !panel.comparing && !panel.mergeCommit
                    enabled: !!panel.historyController && panel.historyController.historyWritable
                    label: qsTr("Split commit")
                    onTriggered: {
                        panel.showingActions = false
                        panel.splitRequested(panel.selectedCommit)
                    }
                }
                ShellButton {
                    theme: panel.theme
                    visible: !panel.preview.action
                    label: qsTr("Set as comparison base")
                    onTriggered: {
                        panel.historyController.markRangeBase()
                        panel.showingActions = false
                    }
                }
                ShellButton {
                    theme: panel.theme
                    visible: !panel.preview.action && (panel.comparing
                        || !!panel.historyController && !!panel.historyController.rangeBase
                           && panel.historyController.rangeBase !== panel.selectedCommit)
                    label: panel.comparing ? qsTr("Show single commit") : qsTr("Compare from %1")
                        .arg(panel.historyController ? panel.historyController.rangeBase.slice(0, 8) : "")
                    onTriggered: {
                        panel.historyController.compareRange(!panel.comparing)
                        panel.showingActions = false
                    }
                }
                ShellButton {
                    theme: panel.theme
                    visible: !panel.preview.action && !!panel.historyController && panel.historyController.historyCanUndo
                    enabled: panel.historyController ? panel.historyController.changesWritable : false
                    label: qsTr("Undo history")
                    onTriggered: {
                        panel.historyController.undoHistory()
                        panel.showingActions = false
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!panel.preview.action
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: theme.text
                    text: (panel.preview.explanation || "") + " "
                        + qsTr("Target commit: %1").arg((panel.preview.commit || "").slice(0, 12))
                }
                Flow {
                    Layout.fillWidth: true
                    visible: !!panel.preview.action
                    spacing: 4
                    ShellButton {
                        id: cancelAction
                        theme: panel.theme
                        label: qsTr("Cancel")
                        onTriggered: panel.preview = ({})
                    }
                    ShellButton {
                        theme: panel.theme
                        label: panel.preview.label || ""
                        enabled: !!panel.historyController && panel.historyController.historyWritable
                            && panel.historyController.historyHead.id === panel.preview.head
                            && panel.historyController.historyHead.branch === panel.preview.branch
                        onTriggered: {
                            var pending = panel.preview
                            panel.historyController.runHistory(pending.action, pending.commit, "",
                                pending.head, pending.branch, pending.tab)
                            panel.showingActions = false
                            panel.preview = ({})
                        }
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: !panel.showingActions && (panel.pending || !panel.details.id)
            text: panel.pending ? qsTr("Loading commit…") : qsTr("Commit details unavailable.")
            color: theme.muted
            font.pixelSize: theme.small
        }

        Flickable {
            id: metadata
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(metadataContent.implicitHeight, panel.height * 0.39)
            visible: !panel.showingActions && Boolean(panel.details.id)
            contentWidth: width
            contentHeight: metadataContent.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Column {
                id: metadataContent
                width: metadata.width
                spacing: 5

                Text {
                    width: parent.width
                    text: panel.details.message || qsTr("(no commit message)")
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: theme.text
                    font.pixelSize: theme.body
                }
                Text {
                    width: parent.width
                    text: panel.details.author ? panel.details.author + " <" + panel.details.email + ">" : ""
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: theme.muted
                    font.pixelSize: theme.small
                }
                Text {
                    width: parent.width
                    text: panel.details.date || ""
                    color: theme.muted
                    font.pixelSize: theme.small
                }
                Text {
                    width: parent.width
                    text: panel.selectedCommit
                    wrapMode: Text.WrapAnywhere
                    color: theme.muted
                    font.family: theme.mono
                    font.pixelSize: theme.small
                }
                Text {
                    width: parent.width
                    visible: text.length > 0
                    text: {
                        var parents = panel.details.parents || []
                        var shortIds = []
                        for (var i = 0; i < parents.length; ++i)
                            shortIds.push(parents[i].slice(0, 8))
                        return shortIds.length ? qsTr("Parents: %1").arg(shortIds.join(", ")) : ""
                    }
                    wrapMode: Text.Wrap
                    color: theme.muted
                    font.pixelSize: theme.small
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: !panel.showingActions && Boolean(panel.details.id)
            text: panel.comparing
                ? qsTr("Changed files (%1) · from %2").arg(panel.details.fileCount)
                    .arg(panel.details.comparisonBase.slice(0, 8))
                : panel.details.parents && panel.details.parents.length > 1
                ? qsTr("Changed files (%1) · first parent").arg(panel.details.fileCount)
                : qsTr("Changed files (%1)").arg(panel.details.fileCount)
            font.bold: true
            color: theme.text
            font.pixelSize: theme.small
        }

        Text {
            Layout.fillWidth: true
            visible: !panel.showingActions && Boolean(panel.details.id) && (!panel.details.filesAvailable || panel.details.fileCount === 0)
            text: panel.details.filesAvailable ? qsTr("No files changed.") : qsTr("The comparison tree is unavailable.")
            color: theme.muted
            font.pixelSize: theme.small
        }

        ListView {
            id: files
            objectName: "historyChangedFiles"
            visible: !panel.showingActions
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: panel.changedFiles
            delegate: Rectangle {
                width: files.width
                height: 26
                color: pointer.containsMouse ? theme.raised : "transparent"

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: Math.min(model.entryDepth * 13, Math.max(0, parent.width - 92))
                    verticalAlignment: Text.AlignVCenter
                    text: (model.isFolder ? (model.isExpanded ? "▾  " : "▸  ")
                                         : (["", "A", "D", "M", "R", "C", "T"][model.changeKind] || "") + "  ")
                        + model.entryName + (model.previousPath ? "  ←  " + model.previousPath : "")
                    textFormat: Text.PlainText
                    color: model.isFolder ? theme.text : theme.muted
                    font.pixelSize: theme.small
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: pointer
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: model.isFolder ? panel.folderRequested(index) : panel.fileRequested(index)
                }
            }
        }
    }
}
