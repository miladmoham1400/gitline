import QtQuick 2.14
import QtQuick.Layouts 1.14

FocusScope {
    id: panel
    property var theme
    property var github
    property var gitlab
    readonly property var githubState: github ? github.state : ({})
    readonly property var gitlabState: gitlab ? gitlab.state : ({})
    property string category: "review"
    property string githubAccount: ""
    property string gitlabAccount: ""
    signal closed()
    signal itemRequested(bool gitLab, string repository, int number)

    function refresh() {
        refreshProvider(github, githubState)
        refreshProvider(gitlab, gitlabState)
    }

    function refreshProvider(controller, state) {
        if (controller && state.account && !state.busy)
            controller.loadAttention(category, 1)
    }

    function rows() {
        var merged = []
        addRows(merged, githubState, false)
        addRows(merged, gitlabState, true)
        merged.sort(function(a, b) { return (Date.parse(b.updated) || 0) - (Date.parse(a.updated) || 0) })
        return merged
    }

    function addRows(merged, state, isGitLab) {
        if (state.attentionKind !== category)
            return
        var entries = state.attention || []
        for (var i = 0; i < entries.length; ++i) {
            var entry = entries[i]
            merged.push({gitLab: isGitLab, number: entry.number, title: entry.title,
                         repository: entry.repository, updated: entry.updated})
        }
    }

    function focusPanel() {
        closeButton.forceActiveFocus()
        githubAccount = githubState.account || ""
        gitlabAccount = gitlabState.account || ""
        if (github) github.restore()
        if (gitlab) gitlab.restore()
        refresh()
    }

    Connections {
        target: panel.github || null
        function onChanged() {
            var account = panel.githubState.account || ""
            if (!panel.visible || account === panel.githubAccount)
                return
            panel.githubAccount = account
            panel.refreshProvider(panel.github, panel.githubState)
        }
    }

    Connections {
        target: panel.gitlab || null
        function onChanged() {
            var account = panel.gitlabState.account || ""
            if (!panel.visible || account === panel.gitlabAccount)
                return
            panel.gitlabAccount = account
            panel.refreshProvider(panel.gitlab, panel.gitlabState)
        }
    }

    Keys.onEscapePressed: closed()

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
            Text { text: qsTr("Needs attention"); color: theme.text; font.pixelSize: theme.heading; font.bold: true }
            Item { Layout.fillWidth: true }
            ShellButton {
                theme: panel.theme
                label: qsTr("Refresh")
                enabled: (!!panel.githubState.account && !panel.githubState.busy) ||
                         (!!panel.gitlabState.account && !panel.gitlabState.busy)
                onTriggered: panel.refresh()
            }
            ShellButton { id: closeButton; theme: panel.theme; label: qsTr("Close"); onTriggered: panel.closed() }
        }

        RowLayout {
            Repeater {
                model: [{key: "review", title: qsTr("Review requested")}, {key: "assigned", title: qsTr("Assigned to me")},
                        {key: "authored", title: qsTr("Opened by me")}]
                ShellButton {
                    theme: panel.theme
                    label: modelData.title
                    selected: panel.category === modelData.key
                    enabled: !panel.githubState.busy && !panel.gitlabState.busy
                    onTriggered: { panel.category = modelData.key; panel.refresh() }
                }
            }
        }

        Repeater {
            model: [{name: "GitHub", controller: panel.github, info: panel.githubState},
                    {name: "GitLab", controller: panel.gitlab, info: panel.gitlabState}]
            RowLayout {
                Layout.fillWidth: true
                readonly property var info: modelData.info
                readonly property bool matching: info.attentionKind === panel.category
                Text {
                    Layout.fillWidth: true
                    color: theme.muted
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    text: modelData.name + " · " +
                          (info.busy ? qsTr("Loading…") : info.message ? info.message :
                           !info.account ? qsTr("Connect in the hosting panel") :
                           matching ? qsTr("Page %1").arg(info.attentionPage) : qsTr("Choose Refresh to load items"))
                }
                ShellButton {
                    theme: panel.theme; label: qsTr("Previous")
                    enabled: matching && !!info.account && !info.busy && info.attentionPage > 1
                    onTriggered: modelData.controller.loadAttention(panel.category, info.attentionPage - 1)
                }
                ShellButton {
                    theme: panel.theme; label: qsTr("Next")
                    enabled: matching && !!info.account && !info.busy && info.attentionNext > 0
                    onTriggered: modelData.controller.loadAttention(panel.category, info.attentionNext)
                }
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            objectName: "attentionItems"
            model: panel.rows()
            spacing: 5
            clip: true
            delegate: ShellButton {
                theme: panel.theme
                width: ListView.view.width
                elideLabel: true
                enabled: modelData.gitLab ? !panel.gitlabState.busy : !panel.githubState.busy
                label: (modelData.gitLab ? "GitLab  " : "GitHub  ") + modelData.repository +
                       (modelData.gitLab ? " !" : " #") + modelData.number + "  " + modelData.title
                onTriggered: panel.itemRequested(modelData.gitLab, modelData.repository, modelData.number)
            }
            Text {
                anchors.centerIn: parent
                visible: parent.count === 0 && !panel.githubState.busy && !panel.gitlabState.busy
                text: qsTr("No items on the selected pages.")
                color: theme.muted
            }
        }
    }
}
