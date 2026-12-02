import QtQuick 2.14

Rectangle {
    id: sidebar
    property var theme
    property var rows: []
    color: theme.surface

    Text {
        id: title
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: theme.gutter
        color: theme.text
        font.pixelSize: theme.body
        font.bold: true
        text: qsTr("Repository refs")
    }

    ListView {
        anchors.top: title.bottom
        anchors.topMargin: 12
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: theme.gutter
        anchors.rightMargin: theme.gutter
        clip: true
        model: sidebar.rows

        delegate: Rectangle {
            width: ListView.view.width
            height: modelData.heading ? 34 : 29
            radius: 5
            color: modelData.head ? theme.accentFill : "transparent"

            Text {
                anchors.fill: parent
                anchors.leftMargin: modelData.heading ? 0 : 7
                anchors.rightMargin: 5
                verticalAlignment: Text.AlignVCenter
                text: modelData.label
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: modelData.head ? theme.accent : modelData.heading ? theme.muted : theme.text
                font.pixelSize: theme.small
                font.bold: modelData.heading || modelData.head
            }
        }
    }
}
