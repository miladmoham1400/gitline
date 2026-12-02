import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: panel
    property var theme
    property var details: ({})
    property var changedFiles
    property string selectedCommit
    property bool pending: false
    signal folderRequested(int row)
    signal fileRequested(int row)

    color: theme.surface
    border.color: theme.line
    radius: theme.radius
    clip: true

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6

        Text {
            text: qsTr("Commit details")
            color: theme.text
            font.pixelSize: theme.body
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            visible: panel.pending || !panel.details.id
            text: panel.pending ? qsTr("Loading commit…") : qsTr("Commit details unavailable.")
            color: theme.muted
            font.pixelSize: theme.small
        }

        Flickable {
            id: metadata
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(metadataContent.implicitHeight, panel.height * 0.39)
            visible: Boolean(panel.details.id)
            contentWidth: width
            contentHeight: metadataContent.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Column {
                id: metadataContent
                width: metadata.width
                spacing: 5

                Text {
                    width: parent.width
                    text: panel.details.message || qsTr("(no commit message)")
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: theme.text
                    font.pixelSize: theme.body
                }
                Text {
                    width: parent.width
                    text: panel.details.author ? panel.details.author + " <" + panel.details.email + ">" : ""
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: theme.muted
                    font.pixelSize: theme.small
                }
                Text {
                    width: parent.width
                    text: panel.details.date || ""
                    color: theme.muted
                    font.pixelSize: theme.small
                }
                Text {
                    width: parent.width
                    text: panel.selectedCommit
                    wrapMode: Text.WrapAnywhere
                    color: theme.muted
                    font.family: theme.mono
                    font.pixelSize: theme.small
                }
                Text {
                    width: parent.width
                    visible: text.length > 0
                    text: {
                        var parents = panel.details.parents || []
                        var shortIds = []
                        for (var i = 0; i < parents.length; ++i)
                            shortIds.push(parents[i].slice(0, 8))
                        return shortIds.length ? qsTr("Parents: %1").arg(shortIds.join(", ")) : ""
                    }
                    wrapMode: Text.Wrap
                    color: theme.muted
                    font.pixelSize: theme.small
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: Boolean(panel.details.id)
            text: panel.details.parents && panel.details.parents.length > 1
                ? qsTr("Changed files (%1) · first parent").arg(panel.details.fileCount)
                : qsTr("Changed files (%1)").arg(panel.details.fileCount)
            font.bold: true
            color: theme.text
            font.pixelSize: theme.small
        }

        Text {
            Layout.fillWidth: true
            visible: Boolean(panel.details.id) && (!panel.details.filesAvailable || panel.details.fileCount === 0)
            text: panel.details.filesAvailable ? qsTr("No files changed.") : qsTr("The comparison tree is unavailable.")
            color: theme.muted
            font.pixelSize: theme.small
        }

        ListView {
            id: files
            objectName: "historyChangedFiles"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: panel.changedFiles
            delegate: Rectangle {
                width: files.width
                height: 26
                color: pointer.containsMouse ? theme.raised : "transparent"

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: Math.min(model.entryDepth * 13, Math.max(0, parent.width - 92))
                    verticalAlignment: Text.AlignVCenter
                    text: (model.isFolder ? (model.isExpanded ? "▾  " : "▸  ")
                                         : (["", "A", "D", "M", "R", "C", "T"][model.changeKind] || "") + "  ")
                        + model.entryName + (model.previousPath ? "  ←  " + model.previousPath : "")
                    textFormat: Text.PlainText
                    color: model.isFolder ? theme.text : theme.muted
                    font.pixelSize: theme.small
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: pointer
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: model.isFolder ? panel.folderRequested(index) : panel.fileRequested(index)
                }
            }
        }
    }
}
