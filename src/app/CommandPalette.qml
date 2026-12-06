import QtQuick 2.14
import QtQuick.Layouts 1.14

FocusScope {
    id: palette
    property var theme
    property var controller
    property var matches: []
    signal dismissed()
    signal chosen(string id)

    function updateMatches() {
        matches = controller ? controller.findCommands(query.text) : []
        results.currentIndex = matches.length > 0 ? 0 : -1
    }

    function choose(index) {
        if (index >= 0 && index < matches.length)
            chosen(matches[index].id)
    }

    onVisibleChanged: if (visible) {
        query.text = ""
        updateMatches()
        query.forceActiveFocus()
    }

    Connections {
        target: palette.controller || null
        function onCommandsChanged() { if (palette.visible) palette.updateMatches() }
    }

    Rectangle { anchors.fill: parent; color: "#99000000" }
    MouseArea { anchors.fill: parent; onClicked: palette.dismissed() }

    Rectangle {
        anchors.top: parent.top
        anchors.topMargin: Math.min(115, parent.height * 0.15)
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(620, parent.width - 44)
        height: layout.implicitHeight + 20
        color: theme.surface
        radius: theme.radius
        border.color: theme.line

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: layout
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 10
            spacing: 5

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                color: theme.canvas
                border.color: query.activeFocus ? theme.focus : theme.line
                border.width: query.activeFocus ? 2 : 1
                radius: theme.radius
                TextInput {
                    id: query
                    objectName: "paletteSearch"
                    anchors.fill: parent
                    anchors.margins: 8
                    color: theme.text
                    selectByMouse: true
                    Accessible.name: qsTr("Search commands")
                    onTextChanged: palette.updateMatches()
                    Keys.onEscapePressed: palette.dismissed()
                    Keys.onTabPressed: if (results.currentIndex + 1 < results.count) results.incrementCurrentIndex()
                    Keys.onBacktabPressed: if (results.currentIndex > 0) results.decrementCurrentIndex()
                    Keys.onDownPressed: if (results.currentIndex + 1 < results.count) results.incrementCurrentIndex()
                    Keys.onUpPressed: if (results.currentIndex > 0) results.decrementCurrentIndex()
                    Keys.onReturnPressed: palette.choose(results.currentIndex)
                    Keys.onEnterPressed: palette.choose(results.currentIndex)
                }
                Text {
                    anchors.fill: query
                    verticalAlignment: Text.AlignVCenter
                    visible: query.text.length === 0
                    text: qsTr("Search commands")
                    color: theme.muted
                }
            }

            ListView {
                id: results
                objectName: "paletteResults"
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Matching commands")
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(8, count) * 34
                clip: true
                model: palette.matches
                boundsBehavior: Flickable.StopAtBounds
                onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
                delegate: Rectangle {
                    width: results.width
                    height: 34
                    color: ListView.isCurrentItem ? theme.accentFill : theme.surface
                    radius: theme.radius
                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.title
                    Accessible.selectable: true
                    Accessible.selected: index === results.currentIndex
                    Accessible.onPressAction: palette.choose(index)
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        Text {
                            Layout.fillWidth: true
                            color: theme.text
                            elide: Text.ElideRight
                            text: modelData.title
                        }
                        Text { color: theme.muted; text: modelData.shortcut || ""; font.pixelSize: theme.small }
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: results.currentIndex = index
                        onClicked: palette.choose(index)
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                visible: results.count === 0
                height: 34
                color: theme.muted
                text: qsTr("No available commands match.")
            }
        }
    }
}
