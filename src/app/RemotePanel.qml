import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: panel
    property var theme
    property var info: ({})
    property var lookupLease
    property int repositoryId
    property bool cloning: repositoryId === 0
    property int remoteIndex: 0
    property string lease: ""
    readonly property var names: info.names || []
    readonly property string remoteName: names.length ? names[remoteIndex % names.length] : ""
    readonly property string defaultBranch: info.upstreamRemote === remoteName && info.upstreamBranch
        ? info.upstreamBranch : (info.branch || "")
    readonly property string localHead: info.head || ""
    onDefaultBranchChanged: lease = ""
    onLocalHeadChanged: lease = ""
    signal cloneRequested(string source, string destination)
    signal operationRequested(string action, string remote, string branch, string lease)
    implicitHeight: body.implicitHeight + 20
    color: theme.surface

    onRepositoryIdChanged: {
        remoteIndex = 0
        branchInput.text = ""
        lease = ""
        if (!repositoryId)
            cloning = true
    }
    onRemoteNameChanged: lease = ""

    ColumnLayout {
        id: body
        width: parent.width - 2 * theme.gutter
        x: theme.gutter
        y: 10
        spacing: 6

        RowLayout {
            ShellButton {
                theme: panel.theme
                selected: panel.cloning
                label: qsTr("Clone")
                objectName: "remoteCloneTab"
                onTriggered: { panel.cloning = true; panel.lease = "" }
            }
            ShellButton {
                theme: panel.theme
                selected: !panel.cloning
                enabled: panel.repositoryId !== 0
                label: qsTr("Synchronize")
                onTriggered: panel.cloning = false
            }
        }

        RowLayout {
            visible: panel.cloning
            Layout.fillWidth: true
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: theme.canvas
                border.color: sourceInput.activeFocus ? theme.accent : theme.line
                TextInput {
                    id: sourceInput
                    anchors.fill: parent
                    anchors.margins: 7
                    objectName: "cloneSource"
                    color: theme.text
                    clip: true
                    selectByMouse: true
                    activeFocusOnTab: visible
                    Accessible.name: qsTr("Repository URL")
                }
                Text {
                    anchors.fill: sourceInput
                    text: qsTr("Repository URL or path")
                    visible: sourceInput.text.length === 0
                    color: theme.muted
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: theme.canvas
                border.color: destinationInput.activeFocus ? theme.accent : theme.line
                TextInput {
                    id: destinationInput
                    anchors.fill: parent
                    anchors.margins: 7
                    objectName: "cloneDestination"
                    color: theme.text
                    clip: true
                    selectByMouse: true
                    activeFocusOnTab: visible
                    Accessible.name: qsTr("New destination folder")
                }
                Text {
                    anchors.fill: destinationInput
                    text: qsTr("New destination folder")
                    visible: destinationInput.text.length === 0
                    color: theme.muted
                }
            }
            ShellButton {
                theme: panel.theme
                objectName: "cloneRepositoryButton"
                label: qsTr("Clone repository")
                enabled: !!panel.info.git && !panel.info.busy
                    && sourceInput.text.trim().length > 0 && destinationInput.text.trim().length > 0
                onTriggered: {
                    panel.forceActiveFocus()
                    panel.cloneRequested(sourceInput.text, destinationInput.text)
                }
            }
        }

        RowLayout {
            visible: !panel.cloning && panel.names.length > 0
            Layout.fillWidth: true
            ShellButton {
                theme: panel.theme
                label: panel.remoteName.length > 24 ? panel.remoteName.slice(0, 23) + "…" : panel.remoteName
                Accessible.name: qsTr("Selected remote %1").arg(panel.remoteName)
                enabled: panel.names.length > 1 && !panel.info.busy
                onTriggered: panel.remoteIndex++
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: theme.canvas
                border.color: branchInput.activeFocus ? theme.accent : theme.line
                TextInput {
                    id: branchInput
                    anchors.fill: parent
                    anchors.margins: 7
                    objectName: "remoteBranchInput"
                    color: theme.text
                    clip: true
                    selectByMouse: true
                    activeFocusOnTab: visible
                    Accessible.name: qsTr("Remote branch (defaults to current branch)")
                    onTextChanged: panel.lease = ""
                }
                Text {
                    anchors.fill: branchInput
                    text: panel.defaultBranch || qsTr("Remote branch")
                    elide: Text.ElideRight
                    visible: branchInput.text.length === 0
                    color: theme.muted
                }
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Fetch")
                objectName: "fetchRemoteButton"
                enabled: !!panel.info.writable && !panel.info.busy
                onTriggered: panel.submit("fetch")
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Pull")
                enabled: !!panel.info.writable && !panel.info.busy && !!panel.info.branch
                onTriggered: panel.submit("pull")
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Push")
                enabled: !!panel.info.writable && !panel.info.busy && !!panel.info.branch
                onTriggered: panel.submit("push")
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Review force push")
                enabled: !!panel.info.writable && !panel.info.busy && !!panel.info.branch
                onTriggered: panel.lease = panel.lookupLease ? (panel.lookupLease(panel.remoteName, panel.branchName()) || "-") : "-"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !panel.cloning && panel.lease.length > 0
            Text {
                Layout.fillWidth: true
                color: theme.amber
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
                text: panel.lease === "-" ? qsTr("Fetch this remote branch before forcing a push.")
                    : qsTr("Replace %1/%2 only if it still points at %3.").arg(panel.remoteName).arg(panel.branchName()).arg(panel.lease)
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Confirm force push")
                visible: panel.lease.length > 1
                enabled: !!panel.info.writable && !panel.info.busy
                onTriggered: panel.submit("force")
            }
        }

        Text {
            Layout.fillWidth: true
            visible: !panel.cloning
            wrapMode: Text.Wrap
            color: theme.muted
            font.pixelSize: theme.small
            text: panel.names.length ? qsTr("Pull only fast-forwards. The local undo journal cannot reverse remote pushes.")
                                     : qsTr("No remote is configured for this repository.")
        }

        Text {
            Layout.fillWidth: true
            visible: !!panel.info.feedback || !panel.info.git
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: panel.info.error ? theme.danger : theme.muted
            text: panel.info.feedback
                  ? panel.info.feedback + (panel.info.busy && panel.info.progress > 0 ? " " + panel.info.progress + "%" : "")
                  : qsTr("Git 2.43 or later is required.")
        }
    }

    function branchName() { return branchInput.text.trim() || defaultBranch }
    function submit(action) {
        forceActiveFocus()
        operationRequested(action, remoteName, branchName(), lease)
        lease = ""
    }
}
