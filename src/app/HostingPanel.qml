import QtQuick 2.14
import QtQuick.Layouts 1.14

FocusScope {
    id: panel
    property var theme
    property var controller
    property var remote: ({})
    property bool gitLab: false
    readonly property string providerName: gitLab ? "GitLab" : "GitHub"
    readonly property string marker: gitLab ? "!" : "#"
    readonly property bool instanceApplied: !gitLab || instance.text.trim().length === 0
    property bool composing: false
    property bool confirming: false
    property bool awaitingCreation: false
    readonly property var state: controller ? controller.state : ({})
    readonly property var repository: state.repository || ({})
    readonly property var pull: state.pull || ({})
    readonly property bool ready: !state.busy
    signal closed()
    property bool modelSuggestions: false
    signal modelPullRequested(string base, string head, var acceptDraft)
    onVisibleChanged: if (!visible) {
        token.text = ""
        instance.text = ""
        repositoryName.text = ""
        destination.text = ""
        confirming = false
        composing = false
        awaitingCreation = false
        prTitle.text = ""
        prHead.text = ""
        prBody.text = ""
        prIssues.text = ""
    }

    function focusPanel() {
        forceActiveFocus()
        closeButton.forceActiveFocus()
        if (controller) controller.restore()
    }

    Keys.onEscapePressed: {
        if (confirming) confirming = false
        else if (composing) composing = false
        else closed()
    }

    Connections {
        target: panel.controller || null
        function onChanged() {
            if (panel.awaitingCreation && panel.ready) {
                panel.awaitingCreation = false
                if (panel.pull.number && panel.pull.number !== panel.previousNumber) {
                    panel.composing = false
                    prTitle.text = ""
                    prHead.text = ""
                    prBody.text = ""
                    prIssues.text = ""
                }
            }
        }
    }
    property int previousNumber: 0

    Rectangle {
        anchors.fill: parent
        color: theme.canvas
        MouseArea { anchors.fill: parent }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Text { text: panel.providerName; color: theme.text; font.pixelSize: theme.heading; font.bold: true }
            Item { Layout.fillWidth: true }
            Text {
                visible: !!panel.state.account
                text: panel.state.account || ""
                textFormat: Text.PlainText
                color: theme.muted
                elide: Text.ElideRight
                Layout.maximumWidth: 150
            }
            ShellButton {
                theme: panel.theme
                visible: !!panel.state.saved
                enabled: panel.ready
                label: qsTr("Remove saved token")
                onTriggered: controller.disconnectAccount()
            }
            ShellButton { id: closeButton; theme: panel.theme; label: qsTr("Close"); onTriggered: panel.closed() }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: panel.gitLab && !panel.composing
            ToolField {
                id: instance
                objectName: "hostingInstance"
                Layout.fillWidth: true
                theme: panel.theme
                hint: panel.state.instance || "https://gitlab.com"
                maximumLength: 600
                onAccepted: if (setInstance.enabled) setInstance.triggered()
            }
            ShellButton {
                id: setInstance
                theme: panel.theme
                enabled: panel.ready && !panel.instanceApplied
                label: qsTr("Use instance")
                onTriggered: {
                    token.text = ""
                    if (controller.configureInstance(instance.text)) {
                        instance.text = ""
                        repositoryName.text = ""
                        destination.text = ""
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !panel.state.account && !panel.composing
            ToolField {
                id: token
                Layout.fillWidth: true
                theme: panel.theme
                hint: qsTr("Personal access token")
                echoMode: TextInput.Password
                maximumLength: 512
                function submit() {
                    if (!panel.ready || !panel.instanceApplied || text.length === 0) return
                    var candidate = text
                    text = ""
                    controller.connectToken(candidate)
                }
                onAccepted: submit()
            }
            ShellButton {
                theme: panel.theme
                enabled: panel.ready && panel.instanceApplied && token.text.length > 0
                label: qsTr("Connect")
                onTriggered: token.submit()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !panel.composing
            ToolField {
                id: repositoryName
                Layout.fillWidth: true
                theme: panel.theme
                hint: panel.gitLab ? qsTr("namespace/project or GitLab URL") : qsTr("owner/repository or GitHub URL")
                maximumLength: panel.gitLab ? 1200 : 240
                onAccepted: if (panel.ready && panel.instanceApplied) controller.selectRepository(text)
            }
            ShellButton {
                theme: panel.theme
                enabled: panel.ready && panel.instanceApplied && repositoryName.text.length > 0
                label: qsTr("Open repository")
                onTriggered: controller.selectRepository(repositoryName.text)
            }
        }

        Text {
            Layout.fillWidth: true
            visible: !!text
            text: panel.state.busy ? qsTr("Working…") : panel.state.message || ""
            color: theme.muted
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !!panel.repository.cloneUrl && !panel.composing
            ToolField {
                id: destination
                objectName: "gitHubCloneDestination"
                Layout.fillWidth: true
                theme: panel.theme
                hint: qsTr("New local clone folder")
            }
            ShellButton {
                theme: panel.theme
                objectName: "gitHubClone"
                enabled: panel.ready && panel.instanceApplied && !!panel.remote.git && !panel.remote.busy && destination.text.trim().length > 0
                label: qsTr("Clone")
                onTriggered: controller.clone(destination.text)
            }
        }

        Text {
            Layout.fillWidth: true
            visible: !!panel.repository.cloneUrl && !!text && !panel.composing
            text: panel.remote.feedback || ""
            color: theme.muted
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !!panel.repository.cloneUrl && !panel.composing
            spacing: 12

            ColumnLayout {
                Layout.fillHeight: true
                Layout.preferredWidth: 255
                spacing: 6
                RowLayout {
                    ShellButton {
                        theme: panel.theme; enabled: panel.ready
                        label: panel.state.filter === "open" ? qsTr("Open •") : qsTr("Open")
                        onTriggered: controller.listPulls("open", 1)
                    }
                    ShellButton {
                        theme: panel.theme; enabled: panel.ready
                        label: panel.state.filter === "closed" ? qsTr("Closed •") : qsTr("Closed")
                        onTriggered: controller.listPulls("closed", 1)
                    }
                    ShellButton {
                        theme: panel.theme; enabled: panel.ready
                        visible: panel.gitLab
                        label: panel.state.filter === "merged" ? qsTr("Merged •") : qsTr("Merged")
                        onTriggered: controller.listPulls("merged", 1)
                    }
                }
                RowLayout {
                    ShellButton {
                        theme: panel.theme; enabled: panel.ready && panel.instanceApplied && !!panel.state.account
                        objectName: "newGitHubPull"
                        label: panel.gitLab ? qsTr("New MR") : qsTr("New PR")
                        onTriggered: { closeButton.forceActiveFocus(); prBase.text = panel.repository.base || ""; panel.composing = true; prTitle.focusInput() }
                    }
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    model: panel.state.pulls || []
                    delegate: ShellButton {
                        theme: panel.theme
                        width: ListView.view.width
                        elideLabel: true
                        enabled: panel.ready
                        label: panel.marker + modelData.number + "  " + modelData.title
                        onTriggered: controller.openPull(modelData.number)
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: parent.count === 0
                        text: panel.gitLab ? qsTr("No merge requests on this page.") : qsTr("No pull requests on this page.")
                        color: theme.muted
                    }
                }
                RowLayout {
                    ShellButton {
                        theme: panel.theme; label: qsTr("Previous")
                        enabled: panel.ready && panel.state.page > 1
                        onTriggered: controller.listPulls(panel.state.filter, panel.state.page - 1)
                    }
                    ShellButton {
                        theme: panel.theme; label: qsTr("Next")
                        enabled: panel.ready && panel.state.next > 0
                        onTriggered: controller.listPulls(panel.state.filter, panel.state.next)
                    }
                }
            }

            Rectangle { Layout.fillHeight: true; width: 1; color: theme.line }

            Flickable {
                id: details
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentHeight: detailContents.height
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: detailContents
                    width: details.width
                    spacing: 8

                    Text {
                        width: parent.width
                        text: panel.pull.number ? panel.marker + panel.pull.number + " " + panel.pull.title
                                                : panel.gitLab ? qsTr("Select a merge request") : qsTr("Select a pull request")
                        color: theme.text
                        font.bold: true
                        font.pixelSize: theme.body
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }
                    Text {
                        width: parent.width
                        visible: !!panel.pull.number
                        text: panel.pull.number ? panel.pull.state + " · " + panel.pull.author + "\n" + panel.pull.head + " → " + panel.pull.base : ""
                        textFormat: Text.PlainText
                        color: theme.muted
                        wrapMode: Text.Wrap
                    }
                    Text {
                        width: parent.width
                        visible: panel.gitLab && (!!panel.pull.pipeline || !!panel.pull.mergeStatus)
                        color: theme.muted
                        text: [panel.pull.pipeline, panel.pull.mergeStatus].filter(function(value) { return !!value }).join(" · ")
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }
                    Text {
                        width: parent.width
                        visible: !!text
                        text: panel.pull.body || ""
                        textFormat: Text.PlainText
                        color: theme.text
                        wrapMode: Text.Wrap
                    }
                    Flow {
                        width: parent.width
                        spacing: 4
                        Repeater {
                            model: panel.pull.issues || []
                            ShellButton {
                                theme: panel.theme
                                label: qsTr("Issue #%1").arg(modelData)
                                onTriggered: controller.openIssue(modelData)
                            }
                        }
                    }
                    Flow {
                        width: parent.width
                        visible: !!panel.pull.number
                        spacing: 5
                        ShellButton { theme: panel.theme; enabled: panel.ready; label: panel.gitLab ? qsTr("Commit status") : qsTr("Checks"); onTriggered: controller.loadRelated("checks", 1) }
                        ShellButton { theme: panel.theme; enabled: panel.ready; visible: !panel.gitLab; label: qsTr("Statuses"); onTriggered: controller.loadRelated("statuses", 1) }
                        ShellButton { theme: panel.theme; enabled: panel.ready; label: qsTr("Review comments"); onTriggered: controller.loadRelated("comments", 1) }
                    }
                    Text {
                        visible: !!panel.state.relatedKind && (panel.state.related || []).length === 0
                        text: qsTr("No results on this page.")
                        color: theme.muted
                    }
                    Repeater {
                        model: panel.state.related || []
                        Text {
                            width: detailContents.width
                            text: modelData.name ? modelData.name + " · " + modelData.status :
                                                     modelData.author + (modelData.path ? " · " + modelData.path : "") + (modelData.line ? ":" + modelData.line : "") + "\n" + modelData.body
                            textFormat: Text.PlainText
                            color: theme.text
                            wrapMode: Text.Wrap
                        }
                    }
                    Row {
                        spacing: 4
                        visible: !!panel.state.relatedKind
                        ShellButton {
                            theme: panel.theme; label: qsTr("Previous")
                            enabled: panel.ready && panel.state.relatedPage > 1
                            onTriggered: controller.loadRelated(panel.state.relatedKind, panel.state.relatedPage - 1)
                        }
                        ShellButton {
                            theme: panel.theme; label: qsTr("Next")
                            enabled: panel.ready && panel.state.relatedNext > 0
                            onTriggered: controller.loadRelated(panel.state.relatedKind, panel.state.relatedNext)
                        }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: panel.composing

            Text {
                Layout.fillWidth: true
                text: (panel.gitLab ? qsTr("New merge request in %1") : qsTr("New pull request in %1")).arg(panel.repository.name || "")
                color: theme.text
                font.bold: true
                textFormat: Text.PlainText
            }
            ToolField { id: prTitle; objectName: "gitHubPullTitle"; Layout.fillWidth: true; theme: panel.theme; hint: qsTr("Title"); maximumLength: 256 }
            RowLayout {
                ToolField { id: prHead; objectName: "gitHubPullHead"; Layout.fillWidth: true; theme: panel.theme; hint: qsTr("Head branch"); maximumLength: 255 }
                ToolField { id: prBase; Layout.fillWidth: true; theme: panel.theme; hint: qsTr("Base branch"); maximumLength: 255 }
            }
            ToolField { id: prIssues; Layout.fillWidth: true; theme: panel.theme; hint: qsTr("Related issue numbers, e.g. 12, 34"); maximumLength: 320 }
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: true
                color: theme.surface
                border.color: prBody.activeFocus ? theme.accent : theme.line
                Flickable {
                    anchors.fill: parent; anchors.margins: 7
                    contentHeight: prBody.contentHeight
                    clip: true
                    TextEdit {
                        id: prBody
                        objectName: "hostingPullDescription"
                        width: parent.width
                        color: theme.text
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Description")
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                    }
                    Text { text: qsTr("Description"); color: theme.muted; visible: prBody.text.length === 0 }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: panel.confirming
                text: (panel.gitLab ? qsTr("Publish this merge request to %1?") : qsTr("Publish this pull request to %1?")).arg(panel.repository.name || "")
                textFormat: Text.PlainText
                color: theme.text
            }
            RowLayout {
                ShellButton {
                    theme: panel.theme; label: qsTr("Cancel"); enabled: panel.ready
                    onTriggered: { if (panel.confirming) panel.confirming = false; else panel.composing = false }
                }
                ShellButton {
                    theme: panel.theme
                    objectName: "modelPullDescription"
                    visible: panel.modelSuggestions && !panel.confirming
                    enabled: panel.ready && prHead.text.trim() !== "" && prBase.text.trim() !== ""
                    label: qsTr("Draft with model")
                    onTriggered: {
                        var base = prBase.text.trim()
                        var head = prHead.text.trim()
                        var body = prBody.text
                        var repository = panel.repository.name
                        panel.modelPullRequested(base, head, function(result) {
                            if (panel.visible && panel.composing && !panel.confirming && prBase.text.trim() === base &&
                                prHead.text.trim() === head && prBody.text === body && panel.repository.name === repository)
                                prBody.text = result.text
                        })
                    }
                }
                ShellButton {
                    theme: panel.theme
                    objectName: "publishGitHubPull"
                    enabled: panel.ready && prTitle.text.trim() !== "" && prHead.text.trim() !== "" && prBase.text.trim() !== ""
                    label: panel.confirming ? (panel.gitLab ? qsTr("Publish merge request") : qsTr("Publish pull request"))
                                             : qsTr("Review publication")
                    onTriggered: {
                        if (!panel.confirming) { panel.confirming = true; return }
                        panel.confirming = false
                        panel.previousNumber = panel.pull.number || 0
                        panel.awaitingCreation = true
                        controller.createPull(prTitle.text, prHead.text, prBase.text, prBody.text, prIssues.text)
                    }
                }
            }
        }
        Item { Layout.fillHeight: true; visible: !panel.repository.cloneUrl && !panel.composing }
    }
}
