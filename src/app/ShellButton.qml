import QtQuick 2.14

Rectangle {
    id: button
    property var theme
    property string label
    property bool selected: false
    property bool elideLabel: false
    signal triggered()

    implicitWidth: caption.implicitWidth + 24
    implicitHeight: 34
    radius: theme.radius
    opacity: enabled ? 1 : 0.65
    color: selected || pointer.containsMouse ? theme.accentFill : theme.raised
    border.color: activeFocus ? theme.focus : theme.line
    border.width: activeFocus ? 2 : 1
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.selected: selected
    Accessible.onPressAction: if (button.enabled) button.triggered()

    Text {
        id: caption
        Accessible.ignored: true
        anchors.centerIn: parent
        width: button.elideLabel ? Math.max(0, button.width - 16) : implicitWidth
        elide: button.elideLabel ? Text.ElideRight : Text.ElideNone
        horizontalAlignment: button.elideLabel ? Text.AlignLeft : Text.AlignHCenter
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
    Keys.onEnterPressed: triggered()
}
