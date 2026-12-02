import QtQuick 2.14

Rectangle {
    id: button
    property var theme
    property string label
    property bool selected: false
    signal triggered()

    implicitWidth: caption.implicitWidth + 24
    implicitHeight: 34
    radius: theme.radius
    opacity: enabled ? 1 : 0.65
    color: selected || pointer.containsMouse ? theme.accentFill : theme.raised
    border.color: activeFocus ? theme.accent : theme.line
    activeFocusOnTab: visible && enabled
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.onPressAction: button.triggered()

    Text {
        id: caption
        anchors.centerIn: parent
        text: button.label
        textFormat: Text.PlainText
        color: button.selected ? theme.accent : theme.text
        font.pixelSize: theme.small
        font.bold: button.selected
    }

    MouseArea {
        id: pointer
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            button.forceActiveFocus()
            button.triggered()
        }
    }

    Keys.onSpacePressed: triggered()
    Keys.onReturnPressed: triggered()
}
