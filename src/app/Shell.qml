import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: shell
    property string backendVersion
    property string headSummary
    property string headName
    property bool gitUnavailable: false
    readonly property alias displayedHead: headLabel.text
    readonly property alias gitUnavailableShown: gitNotice.visible
    property bool designPreview: false
    property bool light: false
    property string viewState: designPreview ? "ready" : "empty"
    property int activeTab: 0

    readonly property bool compact: width < 1000
    color: theme.canvas

    Theme { id: theme; light: shell.light }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 66
            color: theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: theme.gutter
                anchors.rightMargin: theme.gutter
                spacing: theme.gap

                Rectangle {
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    radius: theme.radius
                    color: "#7161d7"
                    Image {
                        anchors.fill: parent
                        anchors.margins: 5
                        source: "brand-mark.png"
                    }
                }

                Text {
                    text: qsTr("GitLane")
                    color: theme.text
                    font.pixelSize: theme.heading
                    font.bold: true
                }

                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 24; color: theme.line }

                Text {
                    text: shell.designPreview ? qsTr("atlas-desktop") : qsTr("Workspace")
                    color: theme.muted
                    font.pixelSize: theme.body
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("Design preview")
                    visible: shell.designPreview
                    color: theme.muted
                    font.pixelSize: theme.small
                }

                ShellButton {
                    theme: theme
                    label: shell.light ? qsTr("Dark theme") : qsTr("Light theme")
                    onTriggered: shell.light = !shell.light
                }
            }

            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.line }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 1
            visible: shell.viewState === "ready"

            Rectangle {
                Layout.fillHeight: true
                objectName: "repositorySidebar"
                Layout.preferredWidth: 206
                visible: !shell.compact
                color: theme.surface

                Column {
                    anchors.fill: parent
                    anchors.margins: theme.gutter
                    spacing: 16

                    Text { text: qsTr("Repository"); color: theme.text; font.bold: true; font.pixelSize: theme.body }

                    Repeater {
                        model: [
                            { label: qsTr("LOCAL"), items: [ "main", "feature/navigation", "fix/theme-toggle" ] },
                            { label: qsTr("REMOTES"), items: [ "origin/main" ] },
                            { label: qsTr("TAGS"), items: [ "v0.1.0" ] }
                        ]
                        delegate: Column {
                            width: parent.width
                            spacing: 5

                            Text { text: modelData.label; color: theme.muted; font.pixelSize: theme.small; font.bold: true }
                            Repeater {
                                model: modelData.items
                                delegate: Rectangle {
                                    width: parent.width
                                    height: 30
                                    radius: 5
                                    color: modelData === "main" ? theme.accentFill : "transparent"
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        x: 8
                                        text: modelData
                                        color: modelData === "main" ? theme.accent : theme.text
                                        font.pixelSize: theme.body
                                    }
                                }
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 1

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 52
                    color: theme.surface

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: theme.gutter
                        anchors.rightMargin: theme.gutter
                        spacing: 8

                        ShellButton {
                            theme: theme
                            label: qsTr("History")
                            selected: shell.activeTab === 0
                            onTriggered: shell.activeTab = 0
                        }
                        ShellButton {
                            theme: theme
                            label: qsTr("Changes · 3")
                            selected: shell.activeTab === 1
                            onTriggered: shell.activeTab = 1
                        }
                        Item { Layout.fillWidth: true }
                        Text { text: qsTr("Current branch  /  main"); color: theme.muted; font.pixelSize: theme.small }
                    }
                }

                GraphPreview {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    visible: shell.activeTab === 0
                    theme: theme
                }

                StagingPreview {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    visible: shell.activeTab === 1
                    theme: theme
                    showDiff: true
                }
            }

            StagingPreview {
                Layout.fillHeight: true
                Layout.preferredWidth: 314
                visible: !shell.compact && shell.activeTab === 0
                theme: theme
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: shell.viewState !== "ready"

            Column {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 440)
                spacing: theme.gap

                Text {
                    objectName: "workspaceStateHeading"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: shell.viewState === "loading" ? qsTr("Opening repository…")
                        : shell.viewState === "error" ? qsTr("Repository unavailable")
                        : shell.viewState === "repository" ? qsTr("Repository HEAD")
                        : shell.viewState === "unborn" ? qsTr("No commits yet")
                        : qsTr("No repository open")
                    color: shell.viewState === "error" ? theme.danger : theme.text
                    font.pixelSize: 28
                    font.bold: true
                }

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: shell.viewState === "loading" ? qsTr("Reading repository metadata.")
                        : shell.viewState === "error" ? qsTr("Check the repository location and access permissions.")
                        : shell.viewState === "repository" || shell.viewState === "unborn" ? shell.headName
                        : qsTr("Start GitLane with --repository followed by a repository path.")
                    color: theme.muted
                    font.pixelSize: theme.body
                }

                Text {
                    id: headLabel
                    visible: text.length > 0
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WrapAnywhere
                    text: shell.headSummary
                    color: theme.accent
                    font.family: theme.mono
                    font.pixelSize: theme.body
                }

                Text {
                    id: gitNotice
                    visible: shell.gitUnavailable
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: qsTr("Git 2.43 or later is required for Git commands. Repository reading remains available.")
                    color: theme.muted
                    font.pixelSize: theme.small
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            color: theme.surface

            Rectangle { width: parent.width; height: 1; color: theme.line }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: theme.gutter
                anchors.verticalCenter: parent.verticalCenter
                text: shell.designPreview ? qsTr("Sample repository") : qsTr("Local workspace")
                color: theme.muted
                font.pixelSize: theme.small
            }

            Text {
                objectName: "backendLabel"
                anchors.right: parent.right
                anchors.rightMargin: theme.gutter
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("libgit2 %1").arg(shell.backendVersion)
                color: theme.muted
                font.pixelSize: theme.small
            }
        }
    }
}
