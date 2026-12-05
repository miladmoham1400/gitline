import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: panel
    property var theme
    property var controller
    property var preview: ({})
    property string mode: "start"
    property string type: "feature"
    signal closed()

    color: theme.canvas
    onVisibleChanged: if (!visible) preview = ({})
    onModeChanged: preview = ({})
    onTypeChanged: preview = ({})
    Keys.onEscapePressed: closed()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: 9

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                color: theme.text
                font.bold: true
                font.pixelSize: theme.body
                text: qsTr("Git Flow")
            }
            ShellButton { theme: panel.theme; label: qsTr("Close"); onTriggered: panel.closed() }
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.muted
            text: panel.mode === "start" ? qsTr("Create a flow branch from its configured base.")
                : qsTr("Merge a flow branch into the checked-out target. For a release or hotfix, finish on each target separately.")
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            ShellButton { theme: panel.theme; label: qsTr("Start"); selected: panel.mode === "start"; onTriggered: panel.mode = "start" }
            ShellButton { theme: panel.theme; label: qsTr("Finish"); selected: panel.mode === "finish"; onTriggered: panel.mode = "finish" }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: [{id:"feature", name:qsTr("Feature")}, {id:"release", name:qsTr("Release")}, {id:"hotfix", name:qsTr("Hotfix")}]
                ShellButton {
                    theme: panel.theme
                    label: modelData.name
                    selected: panel.type === modelData.id
                    onTriggered: panel.type = modelData.id
                }
            }
        }
        ToolField {
            id: name
            objectName: "flowBranchName"
            Layout.fillWidth: true
            theme: panel.theme
            hint: qsTr("Branch suffix")
            onTextChanged: panel.preview = ({})
        }
        ShellButton {
            objectName: "reviewFlow"
            theme: panel.theme
            label: qsTr("Review")
            enabled: !!panel.controller && panel.controller.changesWritable && name.text.trim().length > 0
            onTriggered: panel.preview = panel.controller.previewFlow(panel.mode, panel.type, name.text.trim())
        }
        Text {
            objectName: "flowPreview"
            Layout.fillWidth: true
            visible: text.length > 0
            color: panel.preview.error ? theme.danger : theme.text
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            text: panel.preview.error || (!panel.preview.commit ? "" : panel.mode === "start"
                ? qsTr("Create %1 from %2 (%3).").arg(panel.preview.branch).arg(panel.preview.source).arg(panel.preview.commit.slice(0, 10))
                : qsTr("Merge %1 (%2) into %3.").arg(panel.preview.source).arg(panel.preview.commit.slice(0, 10)).arg(panel.preview.branch))
        }
        ShellButton {
            objectName: "confirmFlow"
            theme: panel.theme
            visible: !!panel.preview.commit && !panel.preview.error
            enabled: !!panel.controller && panel.controller.changesWritable
            label: panel.mode === "start" ? qsTr("Create branch") : qsTr("Merge branch")
            onTriggered: {
                var reviewed = panel.preview
                panel.forceActiveFocus()
                panel.preview = ({})
                panel.controller.executeFlow(reviewed)
            }
        }
        Item { Layout.fillHeight: true }
        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            color: panel.controller && panel.controller.writeError ? theme.danger : theme.muted
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            text: panel.controller ? panel.controller.writeFeedback : ""
        }
    }
}
