import QtQuick 2.14

Rectangle {
    id: cell
    property var theme
    property string content
    property string marker
    property string number
    property string change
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

    Text {
        anchors.verticalCenter: parent.verticalCenter
        x: 75
        text: cell.content
        textFormat: Text.RichText
        color: theme.text
        font.family: theme.mono
        font.pixelSize: theme.small
    }
}
