import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: panel
    property var theme
    property var controller
    readonly property var features: controller ? controller.repositoryTools : ({})
    property int page: 0
    property var selection: ({})
    property string confirm: ""
    property bool includeUntracked: false
    property bool restoreIndex: false
    readonly property bool writable: !!controller && controller.changesWritable && !features.loading
    signal closed()
    signal openRequested(string path)

    color: theme.canvas
    clip: true
    onVisibleChanged: {
        confirm = ""
        if (visible && controller)
            controller.refreshRepositoryTools()
    }
    onPageChanged: { selection = ({}); confirm = "" }
    Keys.onEscapePressed: {
        if (confirm) confirm = ""
        else closed()
    }

    function choose(row) {
        selection = row
        confirm = ""
    }

    function run(action, value, option, flag) {
        if (writable) {
            confirm = ""
            controller.runRepositoryAction(action, value || "", option || "", !!flag)
        }
    }

    function current(rows, key) {
        if (!selection[key])
            return ({})
        return (rows || []).filter(function(row) {
            return row[key] === selection[key] && (key !== "selector" || row.id === selection.id)
        })[0] || ({})
    }


    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.gutter
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: qsTr("Repository tools")
                color: theme.text
                font.pixelSize: theme.body
                font.bold: true
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Refresh")
                visible: panel.page !== 5
                enabled: !panel.features.loading
                onTriggered: panel.controller.refreshRepositoryTools()
            }
            ShellButton {
                theme: panel.theme
                label: qsTr("Close")
                onTriggered: { panel.forceActiveFocus(); panel.closed() }
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: [qsTr("Stash"), qsTr("Worktrees"), qsTr("Submodules"), qsTr("Sparse"), qsTr("LFS"), qsTr("Health")]
                ShellButton {
                    objectName: "repositoryToolPage:" + index
                    theme: panel.theme
                    label: modelData
                    selected: panel.page === index
                    onTriggered: panel.page = index
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: panel.page !== 5 && (!panel.features.git || !!panel.features.loading)
            color: theme.muted
            font.pixelSize: theme.small
            wrapMode: Text.Wrap
            text: panel.features.loading ? qsTr("Reading repository features…") : qsTr("Git 2.43 or newer is required for repository actions.")
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: panel.page

            ColumnLayout {
                readonly property var chosen: panel.current(panel.features.stashes, "selector")

                Text {
                    Layout.fillWidth: true
                    color: theme.text
                    text: qsTr("Save working changes")
                    font.bold: true
                }
                ToolField { id: stashMessage; theme: panel.theme; Layout.fillWidth: true; hint: qsTr("Stash message (optional)") }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Include untracked")
                        selected: panel.includeUntracked
                        onTriggered: panel.includeUntracked = !panel.includeUntracked
                    }
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Stash changes")
                        enabled: panel.writable
                        onTriggered: panel.run("stash-push", stashMessage.text, "", panel.includeUntracked)
                    }
                }
                ToolList {
                    id: stashList
                    theme: panel.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    rows: panel.features.stashes || []
                    key: "selector"
                    selectedKey: parent.chosen.selector || ""
                    emptyText: qsTr("No stashes in this repository.")
                    primary: function(row) { return row.message }
                    secondary: function(row) { return row.selector + " · " + row.id.slice(0, 10) }
                    onChosen: panel.choose(row)
                }
                Flow {
                    id: stashActions
                    Layout.fillWidth: true
                    spacing: 4
                    property var entry: stashList.parent.chosen
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Restore index")
                        selected: panel.restoreIndex
                        onTriggered: panel.restoreIndex = !panel.restoreIndex
                    }
                    ShellButton {
                        theme: panel.theme
                        objectName: "applyStash"
                        label: qsTr("Apply")
                        enabled: panel.writable && !!stashActions.entry.id
                        onTriggered: panel.run("stash-apply", stashActions.entry.selector, stashActions.entry.id, panel.restoreIndex)
                    }
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Pop")
                        enabled: panel.writable && !!stashActions.entry.id
                        onTriggered: panel.run("stash-pop", stashActions.entry.selector, stashActions.entry.id, panel.restoreIndex)
                    }
                    ShellButton {
                        objectName: "dropStash"
                        theme: panel.theme
                        label: panel.confirm === "drop" ? qsTr("Confirm drop") : qsTr("Drop")
                        enabled: panel.writable && !!stashActions.entry.id
                        onTriggered: {
                            if (panel.confirm === "drop") panel.run("stash-drop", stashActions.entry.selector, stashActions.entry.id)
                            else panel.confirm = "drop"
                        }
                    }
                }
            }

            ColumnLayout {
                readonly property var chosen: panel.current(panel.features.worktrees, "path")
                Text {
                    Layout.fillWidth: true
                    visible: !panel.features.worktreeCapability
                    color: theme.muted
                    text: qsTr("This Git executable does not support linked worktrees.")
                    wrapMode: Text.Wrap
                }
                ToolList {
                    id: worktreeList
                    theme: panel.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    rows: panel.features.worktrees || []
                    key: "path"
                    selectedKey: parent.chosen.path || ""
                    emptyText: qsTr("No worktree details are available.")
                    primary: function(row) { return row.path }
                    secondary: function(row) {
                        return (row.branch || (row.bare ? qsTr("Bare") : qsTr("Detached HEAD")))
                            + (row.current ? " · " + qsTr("Current") : "") + (row.locked ? " · " + qsTr("Locked") : "")
                    }
                    onChosen: panel.choose(row)
                }
                Flow {
                    id: worktreeActions
                    property var entry: worktreeList.parent.chosen
                    Layout.fillWidth: true
                    spacing: 4
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Open worktree")
                        enabled: !!worktreeActions.entry.path && !worktreeActions.entry.prunable
                        onTriggered: panel.openRequested(worktreeActions.entry.path)
                    }
                    ShellButton {
                        theme: panel.theme
                        label: worktreeActions.entry.locked ? qsTr("Unlock") : qsTr("Lock")
                        enabled: panel.writable && panel.features.worktreeCapability && !!worktreeActions.entry.path
                            && !worktreeActions.entry.primary && !worktreeActions.entry.prunable
                        onTriggered: panel.run(worktreeActions.entry.locked ? "worktree-unlock" : "worktree-lock",
                            worktreeActions.entry.path)
                    }
                }
                ToolField { id: worktreePath; theme: panel.theme; Layout.fillWidth: true; hint: qsTr("Absolute path to a new worktree folder") }
                ToolField { id: worktreeBranch; theme: panel.theme; Layout.fillWidth: true; hint: qsTr("Existing branch (optional; empty detaches HEAD)") }
                ShellButton {
                    theme: panel.theme
                    label: qsTr("Add worktree")
                    enabled: panel.writable && panel.features.worktreeCapability && worktreePath.text.trim().length > 0
                    onTriggered: panel.run("worktree-add", worktreePath.text.trim(), worktreeBranch.text.trim())
                }
            }

            ColumnLayout {
                readonly property var chosen: panel.current(panel.features.submodules, "path")
                ToolList {
                    id: moduleList
                    theme: panel.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    rows: panel.features.submodules || []
                    key: "path"
                    selectedKey: parent.chosen.path || ""
                    emptyText: qsTr("No submodules in this worktree.")
                    primary: function(row) { return row.path }
                    secondary: function(row) {
                        return row.dirty ? qsTr("Local changes") : !row.initialized ? qsTr("Uninitialized")
                            : row.head === row.recorded ? qsTr("At recorded commit") : qsTr("Checkout differs from index")
                    }
                    onChosen: panel.choose(row)
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!parent.chosen.path
                    color: theme.muted
                    font.pixelSize: theme.small
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: parent.chosen.dirty ? qsTr("Resolve local submodule changes before updating.")
                        : qsTr("Recorded commit: %1").arg(parent.chosen.recorded || "")
                }
                Flow {
                    id: moduleActions
                    property var entry: moduleList.parent.chosen
                    Layout.fillWidth: true
                    spacing: 4
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Open submodule")
                        enabled: !!moduleActions.entry.initialized
                        onTriggered: panel.openRequested(moduleActions.entry.directory)
                    }
                    ShellButton {
                        theme: panel.theme
                        label: moduleActions.entry.initialized ? qsTr("Update to recorded commit") : qsTr("Initialize")
                        enabled: panel.writable && !!moduleActions.entry.available && !moduleActions.entry.dirty
                        onTriggered: panel.run("submodule-update", moduleActions.entry.path, moduleActions.entry.recorded)
                    }
                }
            }

            ColumnLayout {
                Text {
                    Layout.fillWidth: true
                    color: theme.text
                    wrapMode: Text.Wrap
                    text: !panel.features.sparseCapability ? qsTr("This Git executable does not support sparse checkout.")
                        : panel.features.sparseActive ? qsTr("Sparse checkout is active.") : qsTr("The full working tree is active.")
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: theme.muted
                    text: qsTr("Enter tracked directories, one per line. Staged and tracked working files must be clean.")
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: theme.surface
                    border.color: sparsePaths.activeFocus ? theme.accent : theme.line
                    clip: true
                    Flickable {
                        anchors.fill: parent
                        anchors.margins: 7
                        contentHeight: sparsePaths.implicitHeight
                        clip: true
                        TextEdit {
                            id: sparsePaths
                            width: parent.width
                            color: theme.text
                            wrapMode: TextEdit.Wrap
                            textFormat: TextEdit.PlainText
                            selectByMouse: true
                            activeFocusOnTab: true
                            Accessible.name: qsTr("Sparse directories")
                            text: panel.features.sparsePaths || ""
                        }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    ShellButton {
                        theme: panel.theme
                        objectName: "setSparseDirectories"
                        label: qsTr("Set directories")
                        enabled: panel.writable && panel.features.sparseCapability && sparsePaths.text.trim().length > 0
                        onTriggered: panel.run("sparse-set", sparsePaths.text)
                    }
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Disable sparse checkout")
                        enabled: panel.writable && panel.features.sparseCapability && !!panel.features.sparseActive
                        onTriggered: panel.run("sparse-disable")
                    }
                }
            }

            ColumnLayout {
                Text {
                    Layout.fillWidth: true
                    color: theme.text
                    wrapMode: Text.Wrap
                    text: panel.features.lfsCapability ? qsTr("Git LFS is available.")
                        : qsTr("Git LFS is unavailable. Install it separately to enable LFS actions.")
                }
                ToolField { id: lfsPattern; theme: panel.theme; Layout.fillWidth: true; hint: qsTr("LFS pattern, for example *.psd") }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    ShellButton {
                        theme: panel.theme
                        objectName: "trackLfsPattern"
                        label: qsTr("Track pattern")
                        enabled: panel.writable && panel.features.lfsCapability && lfsPattern.text.trim().length > 0
                        onTriggered: panel.run("lfs-track", lfsPattern.text.trim())
                    }
                    ShellButton {
                        theme: panel.theme
                        label: qsTr("Untrack pattern")
                        enabled: panel.writable && panel.features.lfsCapability && lfsPattern.text.trim().length > 0
                        onTriggered: panel.run("lfs-untrack", lfsPattern.text.trim())
                    }
                }
                ToolField {
                    id: lfsRemote
                    theme: panel.theme
                    Layout.fillWidth: true
                    hint: qsTr("LFS remote")
                    text: (panel.features.remotes || [])[0] || ""
                }
                ShellButton {
                    theme: panel.theme
                    label: qsTr("Fetch LFS objects")
                    enabled: panel.writable && panel.features.lfsCapability && (panel.features.remotes || []).indexOf(lfsRemote.text.trim()) >= 0
                    onTriggered: panel.run("lfs-fetch", lfsRemote.text.trim())
                }
                Text {
                    Layout.fillWidth: true
                    color: theme.muted
                    font.pixelSize: theme.small
                    wrapMode: Text.Wrap
                    text: qsTr("Fetch downloads objects to the LFS cache without replacing files in the worktree.")
                }
                Item { Layout.fillHeight: true }
            }

            RepositoryHealth {
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: panel.theme
                controller: panel.controller
            }
        }

        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            text: panel.controller ? panel.controller.writeFeedback : ""
            textFormat: Text.PlainText
            color: panel.controller && panel.controller.writeError ? theme.danger : theme.muted
            font.pixelSize: theme.small
            wrapMode: Text.Wrap
        }
    }
}
