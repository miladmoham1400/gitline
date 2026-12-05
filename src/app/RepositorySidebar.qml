import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: sidebar
    property var theme
    property var rows: []
    property bool writable
    property bool historyWritable
    property bool rebaseWritable
    signal rebaseRequested(string upstream)
    property bool historyCanUndo
    property var historyHead: ({})
    property var mergePreview: ({})
    signal historyRequested(string action, string commit, string source, string expectedCommit, string expectedBranch, int tabId)
    signal historyUndoRequested()
    property bool canUndo
    property int repositoryId
    property string feedback
    property bool failed
    property string mode: ""
    property var target: ({})
    property bool confirmDelete: false
    property bool annotated: false
    signal actionRequested(string action, string name, string value, string message)
    signal locationRequested(string directory, bool available, bool submodule)
    signal hiddenRequested()
    signal undoRequested()
    onRepositoryIdChanged: { mode = ""; target = ({}); confirmDelete = false; mergePreview = ({}) }
    color: theme.surface

    Text {
        id: title
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: theme.gutter
        color: theme.text
        font.pixelSize: theme.body
        font.bold: true
        text: qsTr("Repository refs")
    }

    RowLayout {
        id: actions
        anchors.top: title.bottom
        anchors.topMargin: 8
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: theme.gutter
        ShellButton {
            theme: sidebar.theme
            label: qsTr("Branch +")
            objectName: "newBranchButton"
            enabled: sidebar.writable
            onTriggered: sidebar.openEditor("branch", ({}))
        }
        ShellButton {
            theme: sidebar.theme
            label: qsTr("Tag +")
            enabled: sidebar.writable
            onTriggered: sidebar.openEditor("tag", ({}))
        }
    }

    function openEditor(nextMode, row) {
        target = row
        confirmDelete = false
        annotated = false
        refName.text = nextMode === "edit" ? row.name : ""
        tagMessage.text = ""
        mode = nextMode
        if (nextMode !== "edit")
            refName.forceActiveFocus()
    }

    function previewMerge(row) {
        if (!historyWritable || !historyHead.branch || !row.local || row.head || !row.commit)
            return
        mergePreview = {name: row.name, commit: row.commit, head: historyHead.id,
                        branch: historyHead.branch, tab: repositoryId}
        mode = "merge"
        cancelMerge.forceActiveFocus()
    }

    function previewRebase(row) {
        if (!rebaseWritable || row.head || (!row.local && !row.remote))
            return
        forceActiveFocus()
        mode = ""
        rebaseRequested((row.local ? "refs/heads/" : "refs/remotes/") + row.name)
    }

    Text {
        id: result
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: theme.gutter
        text: sidebar.feedback
        textFormat: Text.PlainText
        color: sidebar.failed ? theme.danger : theme.muted
        wrapMode: Text.Wrap
        font.pixelSize: theme.small
    }

    Flow {
        id: options
        anchors.left: parent.left
        anchors.bottom: result.top
        anchors.right: parent.right
        spacing: 4
        anchors.leftMargin: theme.gutter
        ShellButton {
            theme: sidebar.theme
            label: qsTr("Hidden")
            onTriggered: sidebar.hiddenRequested()
        }
        ShellButton {
            theme: sidebar.theme
            label: qsTr("Undo ref")
            visible: sidebar.canUndo
            enabled: sidebar.writable
            onTriggered: sidebar.undoRequested()
        }

        ShellButton {
            theme: sidebar.theme
            label: qsTr("Undo history")
            visible: sidebar.historyCanUndo
            enabled: sidebar.writable
            onTriggered: sidebar.historyUndoRequested()
        }
    }

    ListView {
        anchors.top: actions.bottom
        anchors.topMargin: 8
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: options.top
        anchors.leftMargin: theme.gutter
        anchors.rightMargin: theme.gutter
        clip: true
        model: sidebar.rows
        visible: sidebar.mode === ""

        delegate: Rectangle {
            id: refRow
            readonly property var refData: modelData
            objectName: modelData.local || modelData.remote ? "historyBranch:" + modelData.name : ""
            width: ListView.view.width
            height: modelData.heading ? 34 : 29
            radius: 5
            activeFocusOnTab: !!modelData.location || !!modelData.local || !!modelData.tag || (!!modelData.remote && sidebar.rebaseWritable)
            Accessible.role: Accessible.Button
            Accessible.name: modelData.label
            Accessible.onPressAction: if (activeFocusOnTab) {
                if (modelData.location) sidebar.locationRequested(modelData.directory, !!modelData.available, !!modelData.submodule)
                else if (modelData.remote) sidebar.previewRebase(modelData)
                else sidebar.openEditor("edit", modelData)
            }
            Keys.onReturnPressed: if (activeFocusOnTab) {
                if (modelData.location) sidebar.locationRequested(modelData.directory, !!modelData.available, !!modelData.submodule)
                else if (modelData.remote) sidebar.previewRebase(modelData)
                else sidebar.openEditor("edit", modelData)
            }
            border.color: activeFocus || mergeDrop.containsDrag ? theme.accent : "transparent"
            Item {
                id: dragPoint
                width: 1
                height: 1
                Drag.active: refPointer.dragging
                Drag.source: refRow
                Drag.keys: ["gitlane-local-branch"]
                Drag.supportedActions: Qt.MoveAction
            }

            DropArea {
                id: mergeDrop
                anchors.fill: parent
                keys: ["gitlane-local-branch"]
                enabled: (!!modelData.head && !!modelData.local && sidebar.historyWritable)
                    || (!modelData.head && (!!modelData.local || !!modelData.remote) && sidebar.rebaseWritable)
                onEntered: {
                    var source = drag.source ? drag.source.refData : null
                    drag.accepted = !!source && !!source.local && (modelData.head ? !source.head : !!source.head)
                }
                onDropped: {
                    if (drop.source && drop.source.refData) {
                        drop.acceptProposedAction()
                        if (modelData.head) sidebar.previewMerge(drop.source.refData)
                        else sidebar.previewRebase(modelData)
                    }
                }
            }

            MouseArea {
                id: refPointer
                anchors.fill: parent
                enabled: !!modelData.location || !!modelData.local || !!modelData.tag || (!!modelData.remote && sidebar.rebaseWritable)
                readonly property bool canDrag: !!modelData.local
                    && (modelData.head ? sidebar.rebaseWritable : sidebar.historyWritable)
                property bool dragging: false
                property bool suppressClick: false
                property point origin
                preventStealing: canDrag
                onPressed: {
                    origin = Qt.point(mouse.x, mouse.y)
                    suppressClick = false
                }
                onPositionChanged: {
                    if (!pressed || !canDrag)
                        return
                    if (!dragging && Math.abs(mouse.x - origin.x) + Math.abs(mouse.y - origin.y)
                        < Qt.styleHints.startDragDistance)
                        return
                    dragPoint.x = mouse.x
                    dragPoint.y = mouse.y
                    suppressClick = true
                    dragging = true
                }
                onReleased: {
                    if (dragging)
                        dragPoint.Drag.drop()
                    dragging = false
                }
                onCanceled: dragging = false
                onClicked: if (!suppressClick && sidebar.mode === "") {
                    if (modelData.location) sidebar.locationRequested(modelData.directory, !!modelData.available, !!modelData.submodule)
                    else if (modelData.remote) sidebar.previewRebase(modelData)
                    else sidebar.openEditor("edit", modelData)
                }
            }
            color: modelData.head ? theme.accentFill : "transparent"

            Text {
                anchors.fill: parent
                anchors.leftMargin: modelData.heading ? 0 : 7
                anchors.rightMargin: 5
                verticalAlignment: Text.AlignVCenter
                text: modelData.label
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: modelData.head ? theme.accent : modelData.heading ? theme.muted : theme.text
                font.pixelSize: theme.small
                font.bold: !!modelData.heading || !!modelData.head
            }
        }
    }

    ColumnLayout {
        anchors.top: actions.bottom
        anchors.bottom: options.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: theme.gutter
        visible: sidebar.mode !== "" && sidebar.mode !== "merge"
        spacing: 5

        Text {
            Layout.fillWidth: true
            color: theme.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            text: sidebar.mode === "edit" ? (sidebar.target.name || "")
                : sidebar.mode === "tag" ? qsTr("New tag") : qsTr("New branch")
        }

        Rectangle {
            visible: sidebar.mode !== "edit" || !!sidebar.target.local
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            color: theme.canvas
            border.color: refName.activeFocus ? theme.accent : theme.line
            TextInput {
                id: refName
                anchors.fill: parent
                anchors.margins: 5
                color: theme.text
                clip: true
                selectByMouse: true
                activeFocusOnTab: visible && enabled
                Accessible.name: qsTr("Ref name")
                objectName: "refNameInput"
            }
        }

        ShellButton {
            theme: sidebar.theme
            visible: sidebar.mode === "tag"
            label: qsTr("Annotated tag")
            selected: sidebar.annotated
            onTriggered: sidebar.annotated = !sidebar.annotated
        }

        Rectangle {
            visible: sidebar.mode === "tag" && sidebar.annotated
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            color: theme.canvas
            border.color: tagMessage.activeFocus ? theme.accent : theme.line
            TextInput {
                id: tagMessage
                anchors.fill: parent
                anchors.margins: 5
                color: theme.text
                clip: true
                activeFocusOnTab: visible && enabled
                Accessible.name: qsTr("Tag message")
            }
        }

        ShellButton {
            theme: sidebar.theme
            visible: sidebar.mode !== "edit" || !!sidebar.target.local
            enabled: sidebar.writable && refName.text.trim().length > 0
                && (!sidebar.annotated || tagMessage.text.trim().length > 0)
                && (sidebar.mode !== "edit" || refName.text !== sidebar.target.name)
            objectName: "saveRefButton"
            label: sidebar.mode === "edit" ? qsTr("Rename") : qsTr("Create")
            onTriggered: {
                sidebar.forceActiveFocus()
                if (sidebar.mode === "edit")
                    sidebar.actionRequested("rename", sidebar.target.name, refName.text, "")
                else
                    sidebar.actionRequested(sidebar.mode, refName.text, sidebar.annotated ? "annotated" : "", tagMessage.text)
                sidebar.mode = ""
            }
        }

        ShellButton {
            theme: sidebar.theme
            visible: sidebar.mode === "edit" && !!sidebar.target.local && !sidebar.target.head
            enabled: sidebar.writable
            label: qsTr("Switch")
            onTriggered: {
                sidebar.forceActiveFocus()
                sidebar.actionRequested("checkout", sidebar.target.name, "", "")
                sidebar.mode = ""
            }
        }

        ShellButton {
            theme: sidebar.theme
            visible: sidebar.mode === "edit" && !!sidebar.target.local && !sidebar.target.head
            enabled: sidebar.historyWritable && !!sidebar.historyHead.branch
            label: qsTr("Preview merge")
            onTriggered: sidebar.previewMerge(sidebar.target)
        }

        ShellButton {
            theme: sidebar.theme
            visible: sidebar.mode === "edit" && !!sidebar.target.local && !sidebar.target.head
            enabled: sidebar.rebaseWritable
            label: qsTr("Preview rebase")
            onTriggered: sidebar.previewRebase(sidebar.target)
        }

        RowLayout {
            visible: sidebar.mode === "edit" && !!sidebar.target.local
            ShellButton {
                theme: sidebar.theme
                label: sidebar.target.pinned ? qsTr("Unpin") : qsTr("Pin")
                onTriggered: {
                    sidebar.actionRequested("pin", sidebar.target.name, "", "")
                    sidebar.mode = ""
                }
            }
            ShellButton {
                theme: sidebar.theme
                label: sidebar.target.hidden ? qsTr("Unhide") : qsTr("Hide")
                enabled: !sidebar.target.head
                onTriggered: {
                    sidebar.actionRequested("hide", sidebar.target.name, "", "")
                    sidebar.mode = ""
                }
            }
        }

        ShellButton {
            theme: sidebar.theme
            visible: sidebar.mode === "edit" && !sidebar.target.head
            enabled: sidebar.writable
            label: sidebar.confirmDelete ? qsTr("Confirm delete") : qsTr("Delete")
            onTriggered: {
                if (!sidebar.confirmDelete) {
                    sidebar.confirmDelete = true
                    return
                }
                sidebar.forceActiveFocus()
                sidebar.actionRequested(sidebar.target.tag ? "deleteTag" : "deleteBranch", sidebar.target.name, "", "")
                sidebar.mode = ""
            }
        }

        ShellButton {
            theme: sidebar.theme
            label: qsTr("Close")
            onTriggered: sidebar.mode = ""
        }

        Item { Layout.fillHeight: true }
    }

    ColumnLayout {
        anchors.top: actions.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: theme.gutter
        visible: sidebar.mode === "merge"
        spacing: 8

        Text {
            objectName: "mergePreview"
            Layout.fillWidth: true
            color: theme.text
            font.pixelSize: theme.body
            font.bold: true
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            text: qsTr("Merge %1 into %2").arg(sidebar.mergePreview.name || "").arg(sidebar.mergePreview.branch || "")
        }

        Text {
            Layout.fillWidth: true
            color: theme.muted
            font.pixelSize: theme.small
            wrapMode: Text.Wrap
            text: qsTr("Updates the checked-out branch. A clean tracked working tree is required.")
        }

        RowLayout {
            ShellButton {
                id: cancelMerge
                theme: sidebar.theme
                label: qsTr("Cancel")
                onTriggered: { sidebar.forceActiveFocus(); sidebar.mode = "" }
            }
            ShellButton {
                objectName: "confirmMerge"
                theme: sidebar.theme
                label: qsTr("Merge")
                enabled: sidebar.historyWritable && sidebar.mergePreview.head === sidebar.historyHead.id
                    && sidebar.mergePreview.branch === sidebar.historyHead.branch
                onTriggered: {
                    var preview = sidebar.mergePreview
                    sidebar.forceActiveFocus()
                    sidebar.mode = ""
                    sidebar.historyRequested("merge", preview.commit, preview.name, preview.head, preview.branch, preview.tab)
                }
            }
        }
    }

}
