import QtQuick 2.14
import QtQuick.Layouts 1.14

Item {
    id: history
    property var theme
    property var rows: []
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

    readonly property int graphWidth: Math.min(220, Math.max(34, 16 + laneCount * 14))

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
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
                Layout.maximumWidth: Math.floor(history.width * 0.63)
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
            border.color: theme.line
            clip: true

            ListView {
                id: commits
                anchors.fill: parent
                anchors.margins: 1
                clip: true
                model: history.rows
                onModelChanged: positionViewAtBeginning()

                delegate: Rectangle {
                    width: commits.width
                    height: 44
                    color: index % 2 === 0 ? theme.surface : theme.canvas

                    Canvas {
                        id: lanes
                        width: history.graphWidth
                        height: parent.height
                        property var row: modelData
                        property var palette: [theme.accent, theme.green, theme.amber, theme.muted]
                        onRowChanged: requestPaint()
                        onPaletteChanged: requestPaint()
                        onWidthChanged: requestPaint()

                        function xAt(lane) {
                            return 9 + lane * Math.min(14, (width - 18) / Math.max(1, history.laneCount - 1))
                        }

                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.lineWidth = 1.6
                            var x = xAt(row.lane)
                            var center = height / 2
                            var i
                            for (i = 0; i < row.through.length; ++i) {
                                var lane = row.through[i]
                                var steady = xAt(lane)
                                ctx.strokeStyle = palette[lane % palette.length]
                                ctx.beginPath()
                                ctx.moveTo(steady, 0)
                                ctx.lineTo(steady, height)
                                ctx.stroke()
                            }

                            var color = palette[row.lane % palette.length]
                            if (row.incoming) {
                                ctx.strokeStyle = color
                                ctx.beginPath()
                                ctx.moveTo(x, 0)
                                ctx.lineTo(x, center)
                                ctx.stroke()
                            }

                            for (i = 0; i < row.parents.length; ++i) {
                                var target = row.parents[i]
                                var targetX = xAt(target)
                                ctx.strokeStyle = palette[target % palette.length]
                                ctx.beginPath()
                                ctx.moveTo(x, center)
                                ctx.bezierCurveTo(x, center + 9, targetX, height - 8, targetX, height)
                                ctx.stroke()
                            }

                            ctx.fillStyle = color
                            ctx.beginPath()
                            ctx.arc(x, center, 4, 0, Math.PI * 2)
                            ctx.fill()
                        }
                    }

                    Column {
                        anchors.left: lanes.right
                        anchors.right: hash.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3

                        Text {
                            width: parent.width
                            text: modelData.summary || qsTr("(no commit message)")
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: theme.text
                            font.pixelSize: theme.body
                        }
                        Text {
                            width: parent.width
                            visible: modelData.refs.length > 0
                            text: {
                                var names = []
                                for (var i = 0; i < modelData.refs.length; ++i)
                                    names.push(modelData.refs[i].label)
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
                        text: modelData.id.slice(0, 8)
                        font.family: theme.mono
                        font.pixelSize: theme.small
                        color: theme.muted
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
}
