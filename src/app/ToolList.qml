import QtQuick 2.14

ListView {
    id: list
    property var theme
    property var rows: []
    property string key
    property string selectedKey
    property string emptyText
    property var primary
    property var secondary
    signal chosen(var row)

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    spacing: 3
    model: rows
    delegate: Rectangle {
        objectName: "toolRow:" + modelData[list.key]
        width: list.width
        height: 45
        radius: list.theme.radius
        color: modelData[list.key] === list.selectedKey ? list.theme.accentFill : list.theme.surface
        border.color: activeFocus ? list.theme.accent : list.theme.line
        activeFocusOnTab: true
        Accessible.role: Accessible.ListItem
        Accessible.name: list.primary(modelData)
        Accessible.onPressAction: list.chosen(modelData)
        Keys.onReturnPressed: list.chosen(modelData)
        MouseArea {
            anchors.fill: parent
            onClicked: { parent.forceActiveFocus(); list.chosen(modelData) }
        }
        Column {
            anchors.fill: parent
            anchors.margins: 6
            Text {
                width: parent.width
                text: list.primary(modelData)
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: list.theme.text
            }
            Text {
                width: parent.width
                text: list.secondary(modelData)
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: list.theme.muted
                font.pixelSize: list.theme.small
            }
        }
    }
    Text {
        visible: list.count === 0
        width: parent.width
        wrapMode: Text.Wrap
        text: list.emptyText
        color: list.theme.muted
    }
}
