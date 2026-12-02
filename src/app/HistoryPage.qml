import QtQuick 2.14
import QtQuick.Layouts 1.14
import GitLane 1.0

Item {
    id: history
    property var theme
    property var graphModel
    property var changedFiles
    property var diffModel
    property var details: ({})
    property string selectedCommit
    property int selectedRow: -1
    property bool detailsPending: false
    property string headSummary
    property int laneCount: 0
    property int firstRow: 0
    property bool newer: false
    property bool older: false
    property bool pending: false
    property bool failed: false
    readonly property alias displayedRows: commits.count
    signal showNewer()
    signal showOlder()
    signal selectRow(int row)
    signal toggleFolder(int row)
    signal openFile(int row)

    readonly property bool wide: width >= 820
    readonly property int graphWidth: Math.min(188, Math.max(34, 16 + laneCount * 14))

    GridLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        columns: history.wide ? 2 : 1
        columnSpacing: theme.gap
        rowSpacing: theme.gap

        ColumnLayout {
            visible: !history.diffModel || !history.diffModel.path
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Commit history")
                    color: theme.text
                    font.pixelSize: 20
                    font.bold: true
                }
                Text {
                    Layout.maximumWidth: Math.floor(history.width * (history.wide && history.selectedCommit ? 0.36 : 0.63))
                    text: history.headSummary
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    color: theme.muted
                    font.family: theme.mono
                    visible: text.length > 0
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: theme.surface
                radius: theme.radius
                border.color: commits.activeFocus ? theme.accent : theme.line
                clip: true

                ListView {
                    id: commits
                    objectName: "historyCommitList"
                    anchors.fill: parent
                    anchors.margins: 1
                    clip: true
                    cacheBuffer: 132
                    model: history.graphModel
                    currentIndex: history.selectedRow
                    activeFocusOnTab: count > 0
                    keyNavigationEnabled: false
                    onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)

                    Keys.onPressed: {
                        if (count === 0)
                            return
                        var row = history.selectedRow
                        var page = Math.max(1, Math.floor(height / 44))
                        switch (event.key) {
                        case Qt.Key_Down: row = Math.max(0, row + 1); break
                        case Qt.Key_Up: row = Math.max(0, row - 1); break
                        case Qt.Key_PageDown: row = Math.max(0, row + page); break
                        case Qt.Key_PageUp: row = Math.max(0, row - page); break
                        case Qt.Key_Home: row = 0; break
                        case Qt.Key_End: row = count - 1; break
                        case Qt.Key_Return:
                        case Qt.Key_Enter:
                        case Qt.Key_Space: row = Math.max(0, row); break
                        default: return
                        }
                        event.accepted = true
                        history.selectRow(Math.min(count - 1, row))
                    }

                    delegate: Rectangle {
                        objectName: "historyCommitRow"
                        width: commits.width
                        height: 44
                        color: index === history.selectedRow ? theme.raised : index % 2 === 0 ? theme.surface : theme.canvas
                        Accessible.role: Accessible.ListItem
                        Accessible.name: model.summary

                        GraphLanes {
                            width: history.graphWidth
                            height: parent.height
                            laneCount: history.laneCount
                            colors: [theme.accent, theme.green, theme.amber, theme.muted]
                            lanes: ({ lane: model.commitLane, incoming: model.incomingLane,
                                          through: model.throughLanes, parents: model.parentLanes })
                        }

                        Column {
                            anchors.left: parent.left
                            anchors.leftMargin: history.graphWidth
                            anchors.right: hash.left
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3

                            Text {
                                width: parent.width
                                text: model.summary || qsTr("(no commit message)")
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: theme.text
                                font.pixelSize: theme.body
                            }
                            Text {
                                width: parent.width
                                visible: text.length > 0
                                text: {
                                    var names = []
                                    var refs = model.decorations || []
                                    for (var i = 0; i < refs.length; ++i)
                                        names.push(refs[i].label)
                                    return names.join("  ·  ")
                                }
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: theme.accent
                                font.pixelSize: theme.small
                            }
                        }

                        Text {
                            id: hash
                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: model.commitId.slice(0, 8)
                            font.family: theme.mono
                            font.pixelSize: theme.small
                            color: theme.muted
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                commits.forceActiveFocus()
                                history.selectRow(index)
                            }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: commits.count === 0
                    text: history.failed ? qsTr("Commit history could not be loaded.")
                        : history.pending ? qsTr("Loading commit history…") : qsTr("No commits to display.")
                    color: history.failed ? theme.danger : theme.muted
                }
            }

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: history.failed ? qsTr("Some history could not be loaded.")
                        : history.pending ? qsTr("Loading next page…")
                        : commits.count > 0 ? qsTr("Rows %1–%2").arg(history.firstRow).arg(history.firstRow + commits.count - 1)
                        : ""
                    color: history.failed ? theme.danger : theme.muted
                    font.pixelSize: theme.small
                }

                ShellButton {
                    theme: history.theme
                    label: qsTr("Newer")
                    enabled: history.newer
                    onTriggered: history.showNewer()
                }
                ShellButton {
                    theme: history.theme
                    label: qsTr("Older")
                    enabled: history.older
                    onTriggered: history.showOlder()
                }
            }
        }

        DiffPane {
            visible: Boolean(history.diffModel && history.diffModel.path)
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: history.theme
            diff: history.diffModel
        }

        CommitDetailsPane {
            visible: history.selectedCommit.length > 0
            Layout.fillWidth: !history.wide
            Layout.fillHeight: history.wide
            Layout.preferredWidth: history.wide ? Math.min(350, history.width * 0.36) : -1
            Layout.preferredHeight: history.wide ? -1 : Math.min(244, history.height * 0.52)
            theme: history.theme
            selectedCommit: history.selectedCommit
            details: history.details
            pending: history.detailsPending
            changedFiles: history.changedFiles
            onFolderRequested: history.toggleFolder(row)
            onFileRequested: history.openFile(row)
        }
    }

    Connections {
        target: history.graphModel || null
        function onModelReset() {
            if (history.selectedRow >= 0)
                commits.positionViewAtIndex(history.selectedRow, ListView.Contain)
            else
                commits.positionViewAtBeginning()
        }
    }
}
