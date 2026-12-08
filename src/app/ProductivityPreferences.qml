import QtQuick 2.14
import QtQuick.Layouts 1.14

FocusScope {
    id: panel
    property var theme
    property var controller
    readonly property var preferences: controller ? controller.productivityPreferences : ({})
    property bool repositoryScope: false
    readonly property string scope: repositoryScope ? "repository" : "global"
    readonly property var effective: repositoryScope ? preferences : preferences.global || ({})
    property string selectedCommand: ""
    signal closed()
    signal modelRequested()

    function updateBinding() {
        shortcut.text = effective.shortcuts && selectedCommand ? effective.shortcuts[selectedCommand] || "" : ""
    }
    onSelectedCommandChanged: updateBinding()
    onRepositoryScopeChanged: updateBinding()
    onPreferencesChanged: {
        if (!preferences.repositoryAvailable && repositoryScope) repositoryScope = false
        if (!shortcut.hasInputFocus) updateBinding()
    }
    onVisibleChanged: if (visible) closeButton.forceActiveFocus()
    Keys.onEscapePressed: panel.closed()

    Rectangle { anchors.fill: parent; color: "#99000000" }
    MouseArea { anchors.fill: parent; onClicked: panel.closed() }

    Rectangle {
        width: Math.min(780, parent.width - 30)
        height: parent.height - 30
        anchors.centerIn: parent
        color: theme.canvas
        border.color: theme.line
        radius: theme.radius
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: theme.gutter
            spacing: 7

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    color: theme.text
                    font.pixelSize: theme.body
                    font.bold: true
                    text: qsTr("Preferences")
                }
                ShellButton {
                    id: closeButton
                    theme: panel.theme
                    label: qsTr("Close")
                    onTriggered: panel.closed()
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4
                ShellButton {
                    theme: panel.theme
                    label: qsTr("Application")
                    selected: !panel.repositoryScope
                    onTriggered: panel.repositoryScope = false
                }
                ShellButton {
                    objectName: "modelPreferencesButton"
                    theme: panel.theme
                    visible: !!panel.controller && !!panel.controller.modelConnectivity
                    label: qsTr("Model connectivity")
                    onTriggered: panel.modelRequested()
                }
                ShellButton {
                    objectName: "repositoryPreferences"
                    theme: panel.theme
                    label: qsTr("This worktree")
                    enabled: !!panel.preferences.repositoryAvailable
                    selected: panel.repositoryScope
                    onTriggered: panel.repositoryScope = true
                }
                ShellButton {
                    theme: panel.theme
                    label: qsTr("Reset worktree overrides")
                    visible: panel.repositoryScope
                    enabled: !panel.preferences.busy
                    onTriggered: panel.controller.editProductivity(panel.scope, "reset", "")
                }
            }

            Text {
                Layout.fillWidth: true
                color: theme.muted
                font.pixelSize: theme.small
                textFormat: Text.PlainText
                elide: Text.ElideRight
                text: qsTr("Profile: %1").arg(panel.effective.profile || "Default")
            }

            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                orientation: ListView.Horizontal
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                spacing: 4
                model: (panel.repositoryScope ? [""] : []).concat(panel.effective.profiles || [])
                delegate: ShellButton {
                    theme: panel.theme
                    width: implicitWidth
                    height: implicitHeight
                    label: modelData || qsTr("Inherit profile")
                    selected: panel.repositoryScope ? modelData === (panel.preferences.repositoryProfile || "")
                        : modelData === panel.effective.profile
                    enabled: !panel.preferences.busy
                    onTriggered: panel.controller.editProductivity(panel.scope, "profile", modelData)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: !panel.repositoryScope
                ToolField {
                    id: newProfile
                    objectName: "newProfileName"
                    theme: panel.theme
                    hint: qsTr("New profile name")
                    Layout.fillWidth: true
                }
                ShellButton {
                    theme: panel.theme
                    label: qsTr("Create profile")
                    enabled: newProfile.text.trim().length > 0 && !panel.preferences.busy
                    onTriggered: {
                        if (panel.controller.editProductivity("global", "createProfile", newProfile.text.trim()))
                            newProfile.text = ""
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: [{id:"dark", title:qsTr("Dark")}, {id:"light", title:qsTr("Light")},
                            {id:"high-contrast", title:qsTr("High contrast")}]
                    ShellButton {
                        objectName: "setTheme:" + modelData.id
                        theme: panel.theme
                        label: modelData.title
                        selected: modelData.id === panel.effective.theme
                        enabled: !panel.preferences.busy
                        onTriggered: panel.controller.editProductivity(panel.scope, "theme", modelData.id)
                    }
                }
                ShellButton {
                    theme: panel.theme
                    visible: panel.repositoryScope
                    label: qsTr("Inherit theme")
                    enabled: !!panel.preferences.repositoryTheme && !panel.preferences.busy
                    onTriggered: panel.controller.editProductivity(panel.scope, "theme", "")
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 4
                rowSpacing: 4
                ToolField {
                    id: primary
                    theme: panel.theme
                    hint: qsTr("Git Flow primary branch")
                    Layout.fillWidth: true
                    text: panel.repositoryScope ? panel.preferences.repositoryPrimary || "" : panel.effective.primaryBranch || ""
                }
                ShellButton {
                    theme: panel.theme
                    label: qsTr("Set primary")
                    enabled: !panel.preferences.busy
                    onTriggered: panel.controller.editProductivity(panel.scope, "primaryBranch", primary.text.trim())
                }
                ToolField {
                    id: development
                    theme: panel.theme
                    hint: qsTr("Git Flow development branch")
                    Layout.fillWidth: true
                    text: panel.repositoryScope ? panel.preferences.repositoryDevelopment || "" : panel.effective.developmentBranch || ""
                }
                ShellButton {
                    theme: panel.theme
                    label: qsTr("Set development")
                    enabled: !panel.preferences.busy
                    onTriggered: panel.controller.editProductivity(panel.scope, "developmentBranch", development.text.trim())
                }
            }

            Text {
                text: qsTr("Keyboard shortcuts")
                font.bold: true
                color: theme.text
            }
            ListView {
                id: commands
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 58
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: panel.controller ? panel.controller.availableCommands : []
                delegate: Rectangle {
                    id: commandRow
                    width: commands.width
                    height: 29
                    color: panel.selectedCommand === modelData.id ? theme.accentFill : theme.surface
                    border.color: activeFocus ? theme.accent : theme.line
                    activeFocusOnTab: true
                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.title
                    Accessible.onPressAction: panel.selectedCommand = modelData.id
                    Keys.onReturnPressed: panel.selectedCommand = modelData.id
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 7
                        anchors.rightMargin: 7
                        Text { Layout.fillWidth: true; color: theme.text; elide: Text.ElideRight; text: modelData.title }
                        Text { color: theme.muted; text: panel.effective.shortcuts ? panel.effective.shortcuts[modelData.id] || "" : "" }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { commandRow.forceActiveFocus(); panel.selectedCommand = modelData.id }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ToolField {
                    id: shortcut
                    objectName: "shortcutInput"
                    theme: panel.theme
                    hint: qsTr("Shortcut, for example Ctrl+Shift+P")
                    Layout.fillWidth: true
                    onAccepted: if (panel.selectedCommand) panel.controller.editProductivity(panel.scope, "shortcut", text, panel.selectedCommand)
                }
                ShellButton {
                    objectName: "saveShortcut"
                    theme: panel.theme
                    label: qsTr("Save shortcut")
                    enabled: !!panel.selectedCommand && !panel.preferences.busy
                    onTriggered: panel.controller.editProductivity(panel.scope, "shortcut", shortcut.text, panel.selectedCommand)
                }
                ShellButton {
                    theme: panel.theme
                    label: panel.repositoryScope ? qsTr("Inherit shortcut") : qsTr("Reset shortcut")
                    enabled: !!panel.selectedCommand && !panel.preferences.busy
                    onTriggered: panel.controller.editProductivity(panel.scope, "inheritShortcut", "", panel.selectedCommand)
                }
            }

            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                color: theme.danger
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: panel.preferences.feedback || ((panel.effective.shortcutConflicts || []).length
                    ? qsTr("A profile shortcut conflicts with a worktree override. Review the listed shortcuts.") : "")
            }
        }
    }
}
