import QtQuick 2.14

Rectangle {
    id: field
    property var theme
    property string hint
    property alias text: input.text
    property alias echoMode: input.echoMode
    property alias maximumLength: input.maximumLength
    readonly property bool hasInputFocus: input.activeFocus
    signal accepted()
    function focusInput() { input.forceActiveFocus() }
    color: theme.surface
    border.color: input.activeFocus ? theme.focus : theme.line
    border.width: input.activeFocus ? 2 : 1
    implicitHeight: 33
    clip: true
    TextInput {
        id: input
        anchors.fill: parent
        anchors.margins: 6
        color: field.theme.text
        activeFocusOnTab: true
        selectByMouse: true
        Accessible.role: Accessible.EditableText
        Accessible.name: field.hint
        Accessible.passwordEdit: input.echoMode !== TextInput.Normal
        onAccepted: field.accepted()
    }
    Text {
        Accessible.ignored: true
        anchors.fill: input
        visible: input.text.length === 0
        text: field.hint
        color: field.theme.muted
        elide: Text.ElideRight
    }
}
