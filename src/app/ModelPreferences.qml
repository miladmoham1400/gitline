import QtQuick 2.14
import QtQuick.Layouts 1.14
import QtQuick.Window 2.14

FocusScope {
    id: panel
    property var theme
    property var controller
    readonly property var modelState: controller ? controller.state : ({})
    property bool optIn: false
    property bool useKey: false
    readonly property bool dirty: endpoint.text !== (modelState.baseUrl || "") ||
        model.text !== (modelState.model || "") || optIn !== !!modelState.enabled ||
        useKey !== !!modelState.useKey
    signal closed()

    function loadFields() {
        endpoint.text = modelState.baseUrl || ""
        model.text = modelState.model || ""
        key.text = ""
        optIn = !!modelState.enabled
        useKey = !!modelState.useKey
    }

    onVisibleChanged: {
        if (visible) {
            loadFields()
            form.contentY = 0
            dismiss.forceActiveFocus()
        }
        else {
            key.text = ""
            if (controller) controller.cancel()
        }
    }
    Component.onCompleted: if (visible) loadFields()
    Keys.onEscapePressed: panel.closed()

    Connections {
        target: panel.Window.window
        function onActiveFocusItemChanged() {
            if (!panel.visible) return
            var item = panel.Window.window.activeFocusItem
            var owner = item
            while (owner && owner !== fields) owner = owner.parent
            if (!owner || item === fields) return
            var top = item.mapToItem(fields, 0, 0).y
            if (top < form.contentY)
                form.contentY = top
            else if (top + item.height > form.contentY + form.height)
                form.contentY = Math.min(form.contentHeight - form.height, top + item.height - form.height)
        }
    }

    Rectangle { anchors.fill: parent; color: "#99000000" }
    MouseArea { anchors.fill: parent; onClicked: panel.closed() }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(700, parent.width - 24)
        height: parent.height - 24
        radius: theme.radius
        color: theme.canvas
        border.color: theme.line
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: theme.gutter
            RowLayout {
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; color: theme.text; font.bold: true; text: qsTr("Model connectivity") }
                ShellButton {
                    id: dismiss
                    theme: panel.theme
                    label: qsTr("Close")
                    onTriggered: panel.closed()
                }
            }

            Flickable {
                id: form
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: fields.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: fields
                    width: form.width
                    spacing: 8

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        ShellButton {
                            theme: panel.theme
                            label: panel.optIn ? qsTr("Model access: on") : qsTr("Model access: off")
                            selected: panel.optIn
                            onTriggered: panel.optIn = !panel.optIn
                        }
                        ShellButton {
                            objectName: "modelNeverSend"
                            theme: panel.theme
                            label: panel.modelState.neverSend ? qsTr("Never Send: on") : qsTr("Never Send: off")
                            selected: !!panel.modelState.neverSend
                            enabled: !!panel.modelState.repository
                            onTriggered: panel.controller.setNeverSend(!panel.modelState.neverSend)
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        color: theme.muted
                        wrapMode: Text.Wrap
                        text: panel.modelState.repository
                            ? qsTr("Never Send applies to this repository and its linked worktrees.")
                            : qsTr("Open a repository to review a model request.")
                    }

                    Text { color: theme.text; text: qsTr("API base URL") }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 34
                        color: theme.raised
                        border.color: endpoint.activeFocus ? theme.focus : theme.line
                        radius: theme.radius
                        TextInput {
                            id: endpoint
                            objectName: "modelEndpoint"
                            anchors.fill: parent
                            anchors.margins: 7
                            color: theme.text
                            selectByMouse: true
                            activeFocusOnTab: true
                            maximumLength: 1024
                            Accessible.name: qsTr("API base URL")
                        }
                    }

                    Text { color: theme.text; text: qsTr("Model name from your runtime or gateway") }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 34
                        color: theme.raised
                        border.color: model.activeFocus ? theme.focus : theme.line
                        radius: theme.radius
                        TextInput {
                            id: model
                            objectName: "modelName"
                            anchors.fill: parent
                            anchors.margins: 7
                            color: theme.text
                            selectByMouse: true
                            activeFocusOnTab: true
                            maximumLength: 160
                            Accessible.name: qsTr("Model name")
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        ShellButton {
                            theme: panel.theme
                            label: panel.useKey ? qsTr("Use saved API key: on") : qsTr("Use saved API key: off")
                            selected: panel.useKey
                            onTriggered: panel.useKey = !panel.useKey
                        }
                        ShellButton {
                            objectName: "saveModelSettings"
                            theme: panel.theme
                            label: qsTr("Save model settings")
                            enabled: !!panel.controller && !panel.modelState.editingKey
                            onTriggered: {
                                if (panel.controller.save(panel.optIn, endpoint.text, model.text, panel.useKey))
                                    panel.loadFields()
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 34
                        visible: !!panel.modelState.useKey
                        color: theme.raised
                        border.color: key.activeFocus ? theme.focus : theme.line
                        radius: theme.radius
                        TextInput {
                            id: key
                            anchors.fill: parent
                            anchors.margins: 7
                            color: theme.text
                            activeFocusOnTab: true
                            echoMode: TextInput.Password
                            maximumLength: 512
                            Accessible.name: qsTr("API key for the saved endpoint")
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: !!panel.modelState.useKey
                        spacing: 6
                        ShellButton {
                            theme: panel.theme
                            label: qsTr("Save key for saved endpoint")
                            enabled: !panel.dirty && !panel.modelState.editingKey && key.text.length > 0
                            onTriggered: {
                                panel.controller.saveKey(key.text)
                                key.text = ""
                            }
                        }
                        ShellButton {
                            theme: panel.theme
                            label: qsTr("Remove saved key")
                            enabled: !panel.dirty && !panel.modelState.editingKey
                            onTriggered: panel.controller.deleteKey()
                        }
                    }

                    ShellButton {
                        objectName: "previewModelRequest"
                        theme: panel.theme
                        label: qsTr("Preview test request")
                        enabled: !panel.dirty && !!panel.modelState.enabled && !panel.modelState.neverSend && !panel.modelState.busy && !panel.modelState.editingKey
                        onTriggered: panel.controller.previewConnection()
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!panel.modelState.previewId
                        color: theme.text
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                        text: panel.modelState.previewId ? qsTr("POST %1\n%2").arg(panel.modelState.destination).arg(panel.modelState.payload) : ""
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: !!panel.modelState.previewId || !!panel.modelState.busy
                        spacing: 6
                        ShellButton {
                            objectName: "confirmModelRequest"
                            visible: !!panel.modelState.previewId
                            theme: panel.theme
                            label: qsTr("Send reviewed request")
                            enabled: !panel.dirty
                            onTriggered: panel.controller.confirm(panel.modelState.previewId)
                        }
                        ShellButton {
                            theme: panel.theme
                            label: qsTr("Cancel")
                            onTriggered: panel.controller.cancel()
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        color: theme.muted
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: panel.modelState.status || ""
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: !!panel.modelState.response
                        color: theme.text
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                        text: panel.modelState.response || ""
                    }
                }
            }
        }
    }
}
