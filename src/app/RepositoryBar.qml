import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: bar
    function focusPath() { pathInput.forceActiveFocus() }
    property var theme
    property var tabs: []
    property int activeId: 0
    property bool remoteOpen: false
    signal remoteRequested()

    signal browseRequested()
    signal openRequested(string path)
    signal activateRequested(int tabId)
    signal closeRequested(int tabId)

    color: theme.surface
    implicitHeight: tabs.length ? 90 : 50

    function submit() {
        if (pathInput.text.trim() !== "") {
            openRequested(pathInput.text)
            pathInput.clear()
        } else {
            browseRequested()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: theme.gutter
        anchors.rightMargin: theme.gutter
        spacing: 6

        RowLayout {
            id: paths
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            spacing: theme.gap

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                radius: theme.radius
                color: theme.canvas
                border.color: pathInput.activeFocus ? theme.focus : theme.line
                border.width: pathInput.activeFocus ? 2 : 1

                TextInput {
                    id: pathInput
                    objectName: "repositoryPathInput"
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    color: theme.text
                    selectionColor: theme.accentFill
                    selectedTextColor: theme.text
                    font.pixelSize: theme.body
                    activeFocusOnTab: true
                    selectByMouse: true
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Repository path")
                    Accessible.description: qsTr("Enter the folder path, then press Enter.")
                    onAccepted: bar.submit()
                }

                Text {
                    Accessible.ignored: true
                    anchors.fill: pathInput
                    verticalAlignment: Text.AlignVCenter
                    visible: pathInput.length === 0
                    text: qsTr("Repository folder path")
                    color: theme.muted
                    font.pixelSize: theme.small
                }
            }

            ShellButton {
                theme: bar.theme
                label: qsTr("Remote")
                objectName: "showRemoteButton"
                selected: bar.remoteOpen
                onTriggered: bar.remoteRequested()
            }

            ShellButton {
                theme: bar.theme
                objectName: "openRepositoryButton"
                label: qsTr("Open repository")
                onTriggered: bar.submit()
            }
        }

        ListView {
            id: tabsView
            objectName: "repositoryTabsView"
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            visible: bar.tabs.length > 0
            orientation: ListView.Horizontal
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Accessible.role: Accessible.PageTabList
            Accessible.name: qsTr("Open repositories")
            keyNavigationEnabled: false
            model: bar.tabs
            currentIndex: {
                for (var i = 0; i < bar.tabs.length; ++i) {
                    if (bar.tabs[i].id === bar.activeId)
                        return i
                }
                return -1
            }
            onCurrentIndexChanged: {
                if (currentIndex >= 0)
                    positionViewAtIndex(currentIndex, ListView.Contain)
            }

            delegate: Row {
                spacing: 2

                ShellButton {
                    theme: bar.theme
                    label: modelData.title.length > 26 ? modelData.title.slice(0, 25) + "…" : modelData.title
                    Accessible.role: Accessible.PageTab
                    Accessible.name: modelData.path
                    selected: modelData.id === bar.activeId
                    onActiveFocusChanged: if (activeFocus) tabsView.positionViewAtIndex(index, ListView.Contain)
                    onTriggered: bar.activateRequested(modelData.id)
                }

                ShellButton {
                    theme: bar.theme
                    label: "×"
                    Accessible.name: qsTr("Close %1").arg(modelData.path)
                    onActiveFocusChanged: if (activeFocus) tabsView.positionViewAtIndex(index, ListView.Contain)
                    onTriggered: bar.closeRequested(modelData.id)
                }
            }
        }

        Item { Layout.fillHeight: true }
    }
}
