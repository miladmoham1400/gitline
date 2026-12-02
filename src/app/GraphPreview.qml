import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: graph
    property var theme
    property int selectedRow: 0

    color: theme.canvas

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: theme.gap

        Text { text: qsTr("Commit history"); color: theme.text; font.pixelSize: theme.heading; font.bold: true }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: theme.surface
            border.color: theme.line
            radius: theme.radius
            clip: true

            ListView {
                id: history
                anchors.fill: parent
                anchors.margins: 1
                clip: true
                model: [
                    { message: "Merge feature/navigation", author: "Nora Kim", sha: "4f20bc1", date: "Today", lane: 0, ref: "main" },
                    { message: "Restore the last active workspace", author: "Alex Reed", sha: "83e5b29", date: "Today", lane: 1, ref: "" },
                    { message: "Add keyboard navigation to tabs", author: "Nora Kim", sha: "d9c582e", date: "Yesterday", lane: 1, ref: "" },
                    { message: "Keep detached HEAD visible in sidebar", author: "Priya Shah", sha: "e09a503", date: "Yesterday", lane: 0, ref: "" },
                    { message: "Extract workspace layout tokens", author: "Alex Reed", sha: "19d7fa6", date: "Nov 29", lane: 0, ref: "" },
                    { message: "Add a repository fixture for smoke tests", author: "Priya Shah", sha: "324cbd0", date: "Nov 27", lane: 0, ref: "" },
                    { message: "Create app shell", author: "Alex Reed", sha: "f4e9782", date: "Nov 26", lane: 0, ref: "v0.1.0" }
                ]

                header: Rectangle {
                    width: history.width
                    height: 34
                    color: theme.raised
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 10
                        Text { Layout.preferredWidth: 42; text: qsTr("GRAPH"); color: theme.muted; font.pixelSize: 10; font.bold: true }
                        Text { Layout.fillWidth: true; text: qsTr("MESSAGE"); color: theme.muted; font.pixelSize: 10; font.bold: true }
                        Text { Layout.preferredWidth: 90; visible: history.width >= 470; text: qsTr("AUTHOR"); color: theme.muted; font.pixelSize: 10; font.bold: true }
                        Text { Layout.preferredWidth: 63; text: qsTr("SHA"); color: theme.muted; font.pixelSize: 10; font.bold: true }
                    }
                }

                delegate: Rectangle {
                    width: history.width
                    height: 47
                    color: graph.selectedRow === index ? theme.accentFill : theme.surface

                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.line }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 10

                        Item {
                            Layout.preferredWidth: 42
                            Layout.fillHeight: true

                            Rectangle {
                                x: 10
                                y: index === 0 ? parent.height / 2 : 0
                                width: 2
                                height: index === 0 || index === 6 ? parent.height / 2 : parent.height
                                color: theme.accent
                            }
                            Rectangle {
                                x: 27
                                y: 0
                                width: 2
                                height: parent.height
                                color: theme.green
                                visible: index === 1 || index === 2
                            }
                            Canvas {
                                anchors.fill: parent
                                visible: index === 0 || index === 3
                                property color branchColor: theme.green
                                onBranchColorChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    ctx.strokeStyle = branchColor
                                    ctx.lineWidth = 2
                                    ctx.beginPath()
                                    if (index === 0) {
                                        ctx.moveTo(11, height / 2)
                                        ctx.bezierCurveTo(13, height - 8, 28, height - 12, 28, height)
                                    } else {
                                        ctx.moveTo(28, 0)
                                        ctx.bezierCurveTo(28, 14, 14, height / 2 - 7, 11, height / 2)
                                    }
                                    ctx.stroke()
                                }
                            }
                            Rectangle {
                                width: 11; height: 11; radius: 5.5
                                x: (modelData.lane === 0 ? 11 : 28) - width / 2
                                anchors.verticalCenter: parent.verticalCenter
                                color: modelData.lane === 0 ? theme.accent : theme.green
                                border.width: 2
                                border.color: graph.selectedRow === index ? theme.accentFill : theme.surface
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: modelData.message
                                color: theme.text
                                font.pixelSize: theme.body
                                font.bold: graph.selectedRow === index
                                elide: Text.ElideRight
                            }
                            Text {
                                visible: modelData.ref !== ""
                                text: modelData.ref
                                color: theme.accent
                                font.pixelSize: 10
                                font.bold: true
                            }
                        }

                        Column {
                            Layout.preferredWidth: 90
                            visible: history.width >= 470
                            Text { text: modelData.author; color: theme.text; font.pixelSize: theme.small }
                            Text { text: modelData.date; color: theme.muted; font.pixelSize: 10 }
                        }

                        Text {
                            Layout.preferredWidth: 63
                            text: modelData.sha
                            color: theme.muted
                            font.family: theme.mono
                            font.pixelSize: theme.small
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: graph.selectedRow = index
                    }
                }
            }
        }
    }
}
