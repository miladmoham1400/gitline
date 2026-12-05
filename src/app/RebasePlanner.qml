import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: planner
    property var theme
    property var upstreams: []
    property var controller
    property var preview: controller ? controller.rebasePreview : ({})
    property bool interactive: false
    property string selectedId: ""
    readonly property int selectedRow: rowFor(selectedId)
    readonly property var selected: selectedRow >= 0 ? commits.get(selectedRow) : ({})
    readonly property bool stale: !!preview.head && (!controller
        || controller.historyHead.id !== preview.head || controller.historyHead.branch !== preview.branch
        || upstreamMoved())
    property bool validPlan: true
    property var orderedIds: []
    property string originalOrder: ""
    readonly property string currentOrder: orderedIds.join(" ")
    readonly property bool reordered: interactive && currentOrder !== originalOrder
    readonly property var orderPrediction: controller && controller.rebasePrediction ? controller.rebasePrediction : ({})
    readonly property var prediction: !reordered ? (preview.prediction || ({}))
        : orderPrediction.order === currentOrder ? orderPrediction : ({state: "outdated"})
    signal closed()

    color: theme.canvas
    clip: true
    Keys.onEscapePressed: closed()

    ListModel { id: commits }

    onPreviewChanged: {
        commits.clear()
        var source = preview.commits || []
        for (var i = 0; i < source.length; ++i)
            commits.append({oid: source[i].id, subject: source[i].subject,
                            message: source[i].message || "", action: "pick"})
        orderedIds = source.map(function(commit) { return commit.id })
        originalOrder = currentOrder
        selectedId = source.length > 0 ? source[0].id : ""
        updateValidity()
    }

    onVisibleChanged: if (!visible) interactive = false

    function upstreamMoved() {
        for (var i = 0; i < upstreams.length; ++i) {
            var row = upstreams[i]
            var ref = (row.local ? "refs/heads/" : "refs/remotes/") + row.name
            if (ref === preview.upstreamRef)
                return !!row.commit && row.commit !== preview.onto
        }
        return false
    }

    function rowFor(id) {
        for (var i = 0; i < commits.count; ++i)
            if (commits.get(i).oid === id) return i
        return -1
    }

    function updateValidity() {
        validPlan = true
        for (var i = 0; i < commits.count; ++i) {
            var item = commits.get(i)
            if ((i === 0 && (item.action === "squash" || item.action === "fixup"))
                    || (item.action === "reword" && item.message.trim().length === 0)) {
                validPlan = false
                return
            }
        }
    }

    function move(oid, destination) {
        var from = rowFor(oid)
        var to = rowFor(destination)
        if (from < 0 || to < 0 || from === to)
            return
        selectedId = ""
        commits.move(from, to, 1)
        var ids = []
        for (var i = 0; i < commits.count; ++i)
            ids.push(commits.get(i).oid)
        orderedIds = ids
        selectedId = oid
        updateValidity()
    }

    function useAutosquash() {
        var items = preview.autosquash || []
        var ids = []
        for (var i = 0; i < items.length; ++i) {
            var row = rowFor(items[i].id)
            if (row !== i)
                commits.move(row, i, 1)
            commits.setProperty(i, "action", items[i].action)
            ids.push(items[i].id)
        }
        orderedIds = ids
        selectedId = ids.length ? ids[0] : ""
        interactive = true
        updateValidity()
    }

    function run() {
        var order = []
        if (interactive) {
            for (var i = 0; i < commits.count; ++i) {
                var item = commits.get(i)
                order.push({id: item.oid, action: item.action, message: item.message})
            }
        }
        forceActiveFocus()
        controller.runRebase(interactive, order)
        closed()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: qsTr("Rebase preview")
                color: theme.text
                font.pixelSize: theme.body
                font.bold: true
            }
            ShellButton {
                theme: planner.theme
                label: qsTr("Cancel")
                onTriggered: { planner.forceActiveFocus(); planner.closed() }
            }
        }

        Text {
            objectName: "rebaseRefPreview"
            Layout.fillWidth: true
            visible: text.length > 0
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: planner.preview.error || planner.stale ? theme.danger : theme.text
            text: planner.preview.pending ? qsTr("Preparing isolated rebase preview…")
                : planner.preview.error || (planner.stale ? qsTr("The checked-out branch or upstream changed. Open a new preview.")
                : planner.preview.head ? qsTr("%1 will move from %2 onto %3 (%4).")
                    .arg(planner.preview.branch).arg(planner.preview.head.slice(0, 10))
                    .arg(planner.preview.upstream).arg(planner.preview.onto.slice(0, 10)) : "")
        }

        Text {
            Layout.fillWidth: true
            visible: !!planner.preview.head && !planner.preview.error && !planner.stale
            text: qsTr("Commits to replay: %1. The upstream ref stays unchanged.").arg(commits.count)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: theme.muted
            font.pixelSize: theme.small
        }

        Flow {
            Layout.fillWidth: true
            visible: !planner.preview.pending && (!planner.preview.head || !!planner.preview.error || planner.stale)
            spacing: 4
            Repeater {
                model: planner.upstreams
                ShellButton {
                    theme: planner.theme
                    label: modelData.name
                    onTriggered: planner.controller.previewRebase((modelData.local ? "refs/heads/" : "refs/remotes/") + modelData.name)
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 5
            ShellButton {
                objectName: "toggleInteractiveRebase"
                theme: planner.theme
                label: qsTr("Interactive")
                selected: planner.interactive
                enabled: commits.count > 0 && !planner.stale
                onTriggered: planner.interactive = !planner.interactive
            }
            ShellButton {
                objectName: "suggestAutosquash"
                theme: planner.theme
                label: qsTr("Use autosquash order")
                visible: (planner.preview.autosquash || []).length > 0
                enabled: !planner.stale
                onTriggered: planner.useAutosquash()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !!planner.preview.head && !planner.preview.error && !planner.stale && !!planner.prediction.state

            Text {
                objectName: "rebaseConflictPrediction"
                Layout.fillWidth: true
                color: planner.prediction.state === "conflict" ? theme.amber : theme.muted
                font.pixelSize: theme.small
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: planner.prediction.state === "conflict"
                    ? qsTr("First predicted conflict at %1 · %2 file(s)").arg(planner.prediction.commit.slice(0, 10))
                        .arg((planner.prediction.paths || []).length)
                    : planner.prediction.state === "clean" ? qsTr("No conflicts detected in the isolated preview.")
                    : planner.prediction.state === "pending" ? qsTr("Simulating rebase…")
                    : planner.prediction.state === "outdated" ? qsTr("The replay order changed.")
                    : qsTr("Conflict prediction unavailable.")
            }

            ShellButton {
                objectName: "recheckRebaseConflicts"
                theme: planner.theme
                visible: planner.reordered
                enabled: planner.prediction.state !== "pending" && !!planner.controller
                label: qsTr("Check this order")
                onTriggered: planner.controller.previewRebaseOrder(planner.orderedIds)
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 52)
            visible: !planner.stale && planner.prediction.state === "conflict"
            model: planner.prediction.paths || []
            clip: true
            delegate: Text {
                width: ListView.view.width
                color: theme.text
                font.pixelSize: theme.small
                text: modelData
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
            }
        }

        ListView {
            id: list
            objectName: "rebaseCommitList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 55
            clip: true
            spacing: 3
            boundsBehavior: Flickable.StopAtBounds
            model: commits
            delegate: Rectangle {
                id: row
                readonly property string rowOid: oid
                width: list.width
                height: 32
                objectName: "rebaseRow:" + oid
                radius: theme.radius
                color: planner.selectedId === rowOid ? theme.accentFill : theme.surface
                border.color: activeFocus || landing.containsDrag ? theme.accent : theme.line
                activeFocusOnTab: true
                Accessible.role: Accessible.ListItem
                Accessible.name: subject
                Keys.onReturnPressed: planner.selectedId = rowOid

                Item {
                    id: dragPoint
                    width: 1
                    height: 1
                    Drag.active: handle.dragging
                    Drag.source: row
                    Drag.keys: ["gitlane-rebase-commit"]
                    Drag.supportedActions: Qt.MoveAction
                }

                DropArea {
                    id: landing
                    anchors.fill: parent
                    enabled: planner.interactive
                    keys: ["gitlane-rebase-commit"]
                    onDropped: {
                        if (drop.source && drop.source.rowOid && drop.source.rowOid !== row.rowOid) {
                            drop.acceptProposedAction()
                            var from = drop.source.rowOid
                            var to = row.rowOid
                            Qt.callLater(function() { planner.move(from, to) })
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: { row.forceActiveFocus(); planner.selectedId = row.rowOid }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 7
                    spacing: 8
                    Item {
                        implicitWidth: 22
                        Layout.fillHeight: true
                        visible: planner.interactive
                        Text { anchors.centerIn: parent; text: "⠿"; color: theme.muted; font.pixelSize: 17 }
                        MouseArea {
                            id: handle
                            objectName: "rebaseDrag:" + row.rowOid
                            anchors.fill: parent
                            preventStealing: true
                            property bool dragging: false
                            property point origin
                            cursorShape: dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                            onPressed: origin = Qt.point(mouse.x, mouse.y)
                            onPositionChanged: {
                                if (!pressed || (!dragging && Math.abs(mouse.y - origin.y)
                                    + Math.abs(mouse.x - origin.x) < Qt.styleHints.startDragDistance))
                                    return
                                var point = handle.mapToItem(row, mouse.x, mouse.y)
                                dragPoint.x = point.x
                                dragPoint.y = point.y
                                dragging = true
                            }
                            onReleased: {
                                if (dragging) dragPoint.Drag.drop()
                                dragging = false
                            }
                            onCanceled: dragging = false
                        }
                    }
                    Text { text: row.rowOid.slice(0, 8); color: theme.muted; font.family: theme.mono }
                    Text {
                        Layout.fillWidth: true
                        text: subject
                        textFormat: Text.PlainText
                        color: theme.text
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: planner.interactive
                        text: ({pick: qsTr("Pick"), reword: qsTr("Reword"), squash: qsTr("Squash"), fixup: qsTr("Fixup")})[action]
                        color: theme.muted
                        font.pixelSize: theme.small
                    }
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: planner.interactive && planner.selectedRow >= 0
            spacing: 4
            Repeater {
                model: [
                    {id: "pick", label: qsTr("Pick")}, {id: "reword", label: qsTr("Reword")},
                    {id: "squash", label: qsTr("Squash")}, {id: "fixup", label: qsTr("Fixup")}
                ]
                ShellButton {
                    objectName: "rebaseAction:" + modelData.id
                    theme: planner.theme
                    label: modelData.label
                    selected: planner.selected.action === modelData.id
                    enabled: planner.selectedRow >= 0 && (planner.selectedRow > 0
                        || modelData.id === "pick" || modelData.id === "reword")
                    onTriggered: {
                        commits.setProperty(planner.selectedRow, "action", modelData.id)
                        planner.updateValidity()
                        if (modelData.id === "reword") messageInput.forceActiveFocus()
                    }
                }
            }
            ShellButton {
                theme: planner.theme
                label: qsTr("Move up")
                enabled: planner.selectedRow > 0
                onTriggered: planner.move(planner.selectedId, commits.get(planner.selectedRow - 1).oid)
            }
            ShellButton {
                theme: planner.theme
                label: qsTr("Move down")
                enabled: planner.selectedRow >= 0 && planner.selectedRow + 1 < commits.count
                onTriggered: planner.move(planner.selectedId, commits.get(planner.selectedRow + 1).oid)
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 66
            visible: planner.interactive && planner.selected.action === "reword"
            clip: true
            color: theme.surface
            border.color: messageInput.activeFocus ? theme.accent : theme.line
            Flickable {
                anchors.fill: parent
                anchors.margins: 5
                contentHeight: messageInput.implicitHeight
                clip: true
                TextEdit {
                    id: messageInput
                    objectName: "rebaseMessage"
                    width: parent.width
                    color: theme.text
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    activeFocusOnTab: true
                    selectByMouse: true
                    Accessible.name: qsTr("Replacement commit message")
                    text: planner.selected.message || ""
                    onTextChanged: {
                        if (activeFocus && planner.selectedRow >= 0 && text !== planner.selected.message) {
                            commits.setProperty(planner.selectedRow, "message", text)
                            planner.updateValidity()
                        }
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: planner.interactive && !planner.validPlan
            text: qsTr("The first commit must be Pick or Reword. Reword requires a message.")
            color: theme.danger
            font.pixelSize: theme.small
            wrapMode: Text.Wrap
        }

        ShellButton {
            objectName: "confirmRebase"
            theme: planner.theme
            label: planner.interactive ? qsTr("Run interactive rebase") : qsTr("Rebase")
            enabled: !!planner.preview.head && !planner.preview.error && !planner.stale
                && !!planner.controller && planner.controller.historyWritable && (!planner.interactive || planner.validPlan)
            onTriggered: planner.run()
        }
    }
}
