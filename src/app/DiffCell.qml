import QtQuick 2.14

Rectangle {
    id: cell
    property var theme
    property string content
    property string marker
    property string number
    property string change
    property real textOffset: 0
    color: change === "added" ? (theme.light ? "#e4f5ea" : "#182d28")
        : change === "deleted" ? (theme.light ? "#fbe8eb" : "#331f2a")
        : theme.surface
    clip: true

    Text {
        width: 64
        anchors.verticalCenter: parent.verticalCenter
        x: 7
        text: cell.number + "  " + cell.marker
        color: cell.change === "added" ? theme.green : cell.change === "deleted" ? theme.danger : theme.muted
        font.family: theme.mono
        font.pixelSize: theme.small
    }

    Item {
        x: 75
        width: Math.max(0, parent.width - x)
        height: parent.height
        clip: true

        Text {
            anchors.verticalCenter: parent.verticalCenter
            x: -cell.textOffset
            text: cell.content
            textFormat: Text.RichText
            color: theme.text
            font.family: theme.mono
            font.pixelSize: theme.small
        }
    }
}
