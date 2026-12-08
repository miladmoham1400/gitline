import QtQuick 2.14
import QtQuick.Layouts 1.14
import QtQuick.Window 2.14

Rectangle {
    id: shell
    property string backendVersion
    property string headSummary
    property string headName
    property string repositoryPath
    property string operationName
    property var repositoryTabs: []
    property var sidebarRows: []
    property var historyController
    property var folderBrowserController
    property bool repositoryPickerOpen: false

    function openRepositoryPicker() {
        repositoryPickerOpen = true
        repositoryPicker.start()
    }
    property bool showingConflicts: false
    property bool showingRebase: false
    property bool showingRecovery: false
    property bool showingTools: false
    onActiveRepositoryChanged: {
        if (modelSuggestionOpen) closeModelSuggestion()
        selectMainView(false)
    }
    property bool showingInvestigation: false
    property bool showingFlow: false
    property bool paletteOpen: false
    property bool preferencesOpen: false
    property bool modelPreferencesOpen: false
    property bool modelSuggestionOpen: false
    property var modelSuggestionApply: null
    readonly property bool modelSuggestions: !!historyController && !!historyController.modelConnectivity

    function startModelSuggestion(action, data, apply) {
        if (!modelSuggestions) return
        modelSuggestionApply = apply || null
        historyController.beginModelWorkflow(action, data)
        modelSuggestionOpen = true
    }

    function closeModelSuggestion() {
        modelSuggestionOpen = false
        modelSuggestionApply = null
        if (modelSuggestions) historyController.cancelModelWorkflow()
        shell.forceActiveFocus()
    }
    property bool hostingOpen: false
    property bool splitOpen: false
    property bool usingGitLab: false
    property bool attentionOpen: false
    readonly property var githubController: historyController ? historyController.hosting : null
    readonly property var gitlabController: historyController ? historyController.gitLabHosting : null

    function openHosting(gitLab) {
        usingGitLab = gitLab
        hostingOpen = true
        hostingPanel.focusPanel()
    }
    property var previousFocus
    Component.onCompleted: if (!designPreview && viewState === "empty") repositoryBar.focusPath()
    readonly property bool reportingProductivity: showingInvestigation || showingFlow

    function openPalette() {
        if (!historyController || designPreview || preferencesOpen || modelPreferencesOpen || modelSuggestionOpen || repositoryPickerOpen)
            return
        if (paletteOpen) {
            dismissPalette()
            return
        }
        previousFocus = Window.window ? Window.window.activeFocusItem : null
        paletteOpen = true
    }

    function dismissPalette() {
        paletteOpen = false
        if (previousFocus && previousFocus.visible && previousFocus.enabled)
            previousFocus.forceActiveFocus()
        else
            repositoryBar.focusPath()
        previousFocus = null
    }

    function clearProductivitySurfaces() {
        showingInvestigation = false
        showingFlow = false
    }

    function selectMainView(changes) {
        splitOpen = false
        clearProductivitySurfaces()
        showingTools = false
        showingRecovery = false
        showingRebase = false
        showingConflicts = false
        showingChanges = changes
    }

    function showFileInvestigation(mode, path) {
        selectMainView(false)
        showingInvestigation = true
        filePanel.start(mode, path || "", "")
    }

    function navigateProductivity(id) {
        switch (id) {
        case "palette": openPalette(); break
        case "open": openRepositoryPicker(); break
        case "preferences": preferencesOpen = true; break
        case "history": selectMainView(false); break
        case "stage":
        case "changes": selectMainView(true); break
        case "commit": selectMainView(true); Qt.callLater(workingChanges.focusCommit); break
        case "rebase": selectMainView(false); showingRebase = true; break
        case "mark-base": selectMainView(false); historyController.markRangeBase(); break
        case "compare-range": selectMainView(false); historyController.compareRange(true); break
        case "search": selectMainView(false); Qt.callLater(historyPage.focusSearch); break
        case "commit-actions": selectMainView(false); historyPage.openCommitActions(); break
        case "branch":
        case "tag":
            selectMainView(false)
            if (!sidebarVisible) sidebarToggleRequested()
            Qt.callLater(function() { liveSidebar.openEditor(id, ({})) })
            break
        case "file-history":
        case "blame":
            showFileInvestigation(id === "blame" ? "blame" : "history", historyController.currentFilePath)
            break
        case "flow": selectMainView(false); showingFlow = true; break
        case "continue":
        case "conflicts": selectMainView(false); showingConflicts = true; break
        case "recovery": selectMainView(false); showingRecovery = true; break
        case "clone": remotePanel.cloning = true; remotePanelOpen = true; break
        case "remote": remotePanelOpen = true; break
        case "stash":
        case "worktrees":
        case "submodules":
        case "sparse":
        case "lfs":
            selectMainView(false)
            toolsPanel.page = ["stash", "worktrees", "submodules", "sparse", "lfs"].indexOf(id)
            showingTools = true
            break
        }
    }

    Connections {
        target: shell.historyController || null
        function onOpenProductivityView(id) { shell.navigateProductivity(id) }
    }

    Repeater {
        model: shell.historyController && !shell.designPreview ? shell.historyController.availableCommands : []
        Item {
            width: 0
            height: 0
            Shortcut {
                context: Qt.WindowShortcut
                sequence: modelData.shortcut || ""
                enabled: !!modelData.shortcut && modelData.enabled && !shell.preferencesOpen && !shell.modelPreferencesOpen && !shell.modelSuggestionOpen && !shell.repositoryPickerOpen && !shell.hostingOpen && !shell.attentionOpen && !shell.splitOpen
                    && (!shell.paletteOpen || modelData.id === "palette")
                onActivated: shell.historyController.executeProductivityCommand(modelData.id)
            }
        }
    }

    property var remoteInfo: ({})
    property bool remotePanelOpen: false
    property var getRemoteLease
    signal cloneRequested(string source, string destination)
    signal remoteRequested(string action, string remote, string branch, string lease)
    property bool refCanUndo
    signal refRequested(string action, string name, string value, string message)
    signal hiddenRefsRequested()
    signal refUndoRequested()
    property int activeRepository: 0
    property bool sidebarVisible: false
    property var stagedFiles: []
    property var unstagedFiles: []
    property string workingStatusState
    property bool changesWritable
    property bool changesBusy
    property bool amendAvailable
    property bool amending
    property string commitDraft
    property string writeFeedback
    property bool writeError
    signal commitDraftRequested()
    signal commitDraftEdited(string text)
    signal amendRequested(bool enabled)
    signal stageRequested(string path)
    signal unstageRequested(string path)
    signal commitRequested()
    property var patchDetails: ({})
    property bool discardCanUndo
    signal patchRequested(string path, bool staged, bool discard)
    signal patchClosed()
    signal patchApplied(int level, int hunk, var lines)
    signal discardUndoRequested()
    property bool showingChanges: false
    property var graphModel
    property var searchModel
    property bool searchActive: false
    property bool searchPending: false
    property string searchError
    signal searchRequested(int field, string text)
    signal clearSearchRequested()
    function benchmarkScroll(offset) { historyPage.benchmarkScroll(offset) }
    property var changedFiles
    property var diffModel
    property var commitDetails: ({})
    property string selectedCommit
    property int selectedGraphRow: -1
    property bool detailsPending: false
    property int graphLaneCount: 0
    property int graphFirstRow: 0
    property bool graphCanGoNewer: false
    property bool graphCanGoOlder: false
    property bool graphPending: false
    property bool graphFailed: false
    signal graphNewerRequested()
    signal graphOlderRequested()
    signal graphRowRequested(int row)
    signal changedFolderRequested(int row)
    signal changedFileRequested(int row)
    readonly property alias displayedGraphRows: historyPage.displayedRows
    signal repositoryOpenRequested(string path)
    signal repositoryActivateRequested(int tabId)
    signal repositoryCloseRequested(int tabId)
    signal sidebarToggleRequested()
    property bool gitUnavailable: false
    readonly property string displayedHead: historyPage.visible ? historyPage.headSummary : headLabel.text
    readonly property alias gitUnavailableShown: gitNotice.visible
    property bool designPreview: false
    property bool light: false
    property bool forceLight: false
    property string viewState: designPreview ? "ready" : "empty"
    property int activeTab: 0

    readonly property bool compact: width < 1000
    color: theme.canvas

    Theme {
        id: theme
        light: shell.light || shell.forceLight
        highContrast: !shell.designPreview && !!shell.historyController
            && shell.historyController.productivityPreferences.theme === "high-contrast"
    }

    ColumnLayout {
        anchors.fill: parent
        enabled: !shell.hostingOpen && !shell.attentionOpen && !shell.splitOpen && !shell.paletteOpen && !shell.preferencesOpen && !shell.modelPreferencesOpen && !shell.modelSuggestionOpen && !shell.repositoryPickerOpen
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 66
            color: theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: shell.compact ? 12 : theme.gutter
                anchors.rightMargin: shell.compact ? 12 : theme.gutter
                spacing: shell.compact ? 6 : theme.gap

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
                    text: qsTr("localgit")
                    color: theme.text
                    font.pixelSize: theme.heading
                    font.bold: true
                }

                Rectangle {
                    visible: !shell.compact || !shell.gitlabController
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 24
                    color: theme.line
                }

                Text {
                    text: shell.designPreview ? qsTr("atlas-desktop") : qsTr("Workspace")
                    visible: !shell.compact || !shell.gitlabController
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
                    id: showGitHub
                    objectName: "showGitHub"
                    theme: theme
                    visible: !shell.designPreview && !!shell.githubController
                    label: qsTr("GitHub")
                    onTriggered: shell.openHosting(false)
                }

                ShellButton {
                    id: showGitLab
                    objectName: "showGitLab"
                    theme: theme
                    visible: !shell.designPreview && !!shell.gitlabController
                    label: qsTr("GitLab")
                    onTriggered: shell.openHosting(true)
                }

                ShellButton {
                    id: showAttention
                    objectName: "showAttention"
                    theme: theme
                    visible: !shell.designPreview && !!shell.gitlabController
                    label: qsTr("Attention")
                    onTriggered: { shell.attentionOpen = true; attentionPanel.focusPanel() }
                }

                ShellButton {
                    objectName: "showCommandPalette"
                    theme: theme
                    visible: !shell.designPreview && !!shell.historyController
                    label: qsTr("Commands")
                    onTriggered: shell.openPalette()
                }

                ShellButton {
                    theme: theme
                    visible: !shell.designPreview && (shell.viewState === "repository" || shell.viewState === "unborn")
                    label: shell.sidebarVisible ? qsTr("Hide refs") : qsTr("Show refs")
                    onTriggered: shell.sidebarToggleRequested()
                }

                ShellButton {
                    theme: theme
                    visible: !theme.highContrast
                    label: theme.light ? qsTr("Dark theme") : qsTr("Light theme")
                    onTriggered: { shell.light = !theme.light; shell.forceLight = false }
                }
            }

            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.line }
        }

        RepositoryBar {
            id: repositoryBar
            Layout.fillWidth: true
            visible: !shell.designPreview
            theme: theme
            tabs: shell.repositoryTabs
            activeId: shell.activeRepository
            onOpenRequested: shell.repositoryOpenRequested(path)
            onBrowseRequested: shell.openRepositoryPicker()
            remoteOpen: shell.remotePanelOpen
            onRemoteRequested: shell.remotePanelOpen = !shell.remotePanelOpen
            onActivateRequested: shell.repositoryActivateRequested(tabId)
            onCloseRequested: shell.repositoryCloseRequested(tabId)
        }

        RemotePanel {
            id: remotePanel
            Layout.fillWidth: true
            visible: !shell.designPreview && shell.remotePanelOpen
            theme: theme
            info: shell.remoteInfo
            repositoryId: shell.activeRepository
            lookupLease: shell.getRemoteLease
            onCloneRequested: shell.cloneRequested(source, destination)
            onOperationRequested: shell.remoteRequested(action, remote, branch, lease)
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

            RepositorySidebar {
                id: liveSidebar
                objectName: "liveRepositorySidebar"
                anchors.top: parent.top
                anchors.topMargin: 44
                anchors.bottom: parent.bottom
                width: 215
                visible: !shell.designPreview && shell.sidebarVisible
                theme: theme
                rows: shell.sidebarRows
                repositoryId: shell.activeRepository
                writable: shell.changesWritable
                canUndo: shell.refCanUndo
                historyWritable: shell.historyController ? shell.historyController.historyWritable : false
                rebaseWritable: !!shell.historyController && shell.historyController.historyWritable
                    && !!shell.historyController.historyHead.branch
                onRebaseRequested: if (shell.historyController) {
                    shell.clearProductivitySurfaces()
                    shell.showingConflicts = false
                    shell.showingRecovery = false
                    shell.showingTools = false
                    shell.showingRebase = true
                    shell.historyController.previewRebase(upstream)
                }
                historyCanUndo: shell.historyController ? shell.historyController.historyCanUndo : false
                historyHead: shell.historyController ? shell.historyController.historyHead : ({})
                onHistoryRequested: if (shell.historyController)
                    shell.historyController.runHistory(action, commit, source, expectedCommit, expectedBranch, tabId)
                onHistoryUndoRequested: if (shell.historyController) shell.historyController.undoHistory()
                feedback: shell.writeFeedback
                failed: shell.writeError
                onActionRequested: shell.refRequested(action, name, value, message)
                onLocationRequested: {
                    if (available) shell.repositoryOpenRequested(directory)
                    else {
                        shell.clearProductivitySurfaces()
                        shell.showingRecovery = false
                        shell.showingRebase = false
                        shell.showingConflicts = false
                        toolsPanel.page = submodule ? 2 : 1
                        shell.showingTools = true
                    }
                }
                onHiddenRequested: shell.hiddenRefsRequested()
                onUndoRequested: shell.refUndoRequested()
            }

            Row {
                height: 44
                spacing: 8
                anchors.left: parent.left
                anchors.leftMargin: theme.gutter
                visible: !shell.designPreview && shell.repositoryPath !== ""
                ShellButton {
                    theme: theme
                    label: qsTr("History")
                    selected: !shell.reportingProductivity && !shell.showingTools && !shell.showingRecovery && !shell.showingRebase && !shell.showingChanges && !shell.showingConflicts
                    onTriggered: shell.selectMainView(false)
                }
                ShellButton {
                    theme: theme
                    objectName: "showWorkingChanges"
                    label: qsTr("Changes")
                    selected: !shell.reportingProductivity && !shell.showingTools && !shell.showingRecovery && !shell.showingRebase && shell.showingChanges && !shell.showingConflicts
                    onTriggered: shell.selectMainView(true)
                }
                ShellButton {
                    theme: theme
                    objectName: "showConflicts"
                    visible: !!shell.historyController && (shell.historyController.conflictPaths.length > 0
                        || !!shell.historyController.conflictOperation || shell.showingConflicts)
                    label: qsTr("Conflicts (%1)").arg(shell.historyController ? shell.historyController.conflictPaths.length : 0)
                    selected: shell.showingConflicts
                    onTriggered: { shell.selectMainView(false); shell.showingConflicts = true }
                }
                ShellButton {
                    theme: theme
                    objectName: "showRecovery"
                    visible: !!shell.historyController
                    label: qsTr("Recovery")
                    selected: shell.showingRecovery
                    onTriggered: { shell.selectMainView(false); shell.showingRecovery = true }
                }
                ShellButton {
                    theme: theme
                    objectName: "showRepositoryTools"
                    visible: !!shell.historyController
                    label: qsTr("Repository tools")
                    selected: shell.showingTools
                    onTriggered: { shell.selectMainView(false); shell.showingTools = true }
                }
            }

            WorkingChanges {
                id: workingChanges
                objectName: "workingChanges"
                anchors.fill: parent
                anchors.topMargin: 44
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                visible: !shell.reportingProductivity && !shell.designPreview && shell.repositoryPath !== "" && shell.showingChanges && !shell.showingConflicts && !shell.showingRebase && !shell.showingRecovery && !shell.showingTools
                theme: theme
                staged: shell.stagedFiles
                unstaged: shell.unstagedFiles
                stateName: shell.workingStatusState
                repositoryId: shell.activeRepository
                writable: shell.changesWritable
                busy: shell.changesBusy
                amendAvailable: shell.amendAvailable
                amending: shell.amending
                draft: shell.commitDraft
                modelSuggestions: shell.modelSuggestions
                onModelMessageRequested: shell.startModelSuggestion("message", {})
                feedback: shell.writeFeedback
                writeError: shell.writeError
                onDraftRequested: shell.commitDraftRequested()
                onDraftEdited: shell.commitDraftEdited(text)
                onAmendRequested: shell.amendRequested(enabled)
                onStageRequested: shell.stageRequested(path)
                onUnstageRequested: shell.unstageRequested(path)
                onCommitRequested: shell.commitRequested()
                operationInProgress: shell.operationName.length > 0
                onConflictRequested: if (shell.historyController) {
                    shell.showingConflicts = true
                    shell.historyController.openConflict(path)
                }
                patchDetails: shell.patchDetails
                discardCanUndo: shell.discardCanUndo
                onPatchRequested: shell.patchRequested(path, staged, discard)
                onPatchClosed: shell.patchClosed()
                onPatchApplied: shell.patchApplied(level, hunk, lines)
                onDiscardUndoRequested: shell.discardUndoRequested()
            }

            RepositoryTools {
                id: toolsPanel
                objectName: "repositoryTools"
                anchors.fill: parent
                anchors.topMargin: 44
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                visible: !shell.designPreview && shell.showingTools && shell.repositoryPath !== ""
                theme: theme
                controller: shell.historyController
                onOpenRequested: shell.repositoryOpenRequested(path)
                onClosed: shell.showingTools = false
            }

            RecoveryPanel {
                objectName: "recoveryPanel"
                anchors.fill: parent
                anchors.topMargin: 44
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                visible: !shell.designPreview && shell.showingRecovery && shell.repositoryPath !== ""
                theme: theme
                controller: shell.historyController
                onClosed: shell.showingRecovery = false
            }

            RebasePlanner {
                objectName: "rebasePlanner"
                upstreams: shell.sidebarRows.filter(function(row) { return !row.head && (row.local || row.remote) })
                anchors.fill: parent
                anchors.topMargin: 44
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                visible: !shell.designPreview && shell.showingRebase && shell.repositoryPath !== ""
                theme: theme
                controller: shell.historyController
                onClosed: shell.showingRebase = false
            }

            ConflictEditor {
                id: conflictEditor
                onModelConflictRequested: shell.startModelSuggestion("conflict", {}, function(result) {
                    if (conflictEditor.visible) conflictEditor.modelGuidance = result.text
                })
                objectName: "conflictEditor"
                anchors.fill: parent
                anchors.topMargin: 44
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                visible: !shell.designPreview && shell.showingConflicts && shell.repositoryPath !== ""
                theme: theme
                controller: shell.historyController
                onClosed: shell.showingConflicts = false
            }

            FileInvestigation {
                id: filePanel
                objectName: "fileInvestigation"
                anchors.fill: parent
                anchors.topMargin: 44
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                visible: !shell.designPreview && shell.showingInvestigation && shell.repositoryPath !== ""
                theme: theme
                controller: shell.historyController
                onClosed: { shell.forceActiveFocus(); shell.showingInvestigation = false }
            }

            GitFlowPanel {
                objectName: "gitFlowPanel"
                anchors.fill: parent
                anchors.topMargin: 44
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                visible: !shell.designPreview && shell.showingFlow && shell.repositoryPath !== ""
                theme: theme
                controller: shell.historyController
                onClosed: { shell.forceActiveFocus(); shell.showingFlow = false }
            }

            HistoryPage {
                id: historyPage
                anchors.fill: parent
                anchors.leftMargin: liveSidebar.visible ? liveSidebar.width : 0
                anchors.topMargin: 44
                visible: !shell.reportingProductivity && !shell.showingTools && !shell.showingRecovery && !shell.showingRebase && !shell.showingConflicts && !shell.showingChanges && !shell.designPreview && shell.viewState !== "ready"
                    && (shell.searchActive || historyPage.displayedRows > 0 || shell.graphPending || shell.graphFailed)
                theme: theme
                historyController: shell.historyController
                displayWriteFeedback: !liveSidebar.visible
                graphModel: shell.graphModel || null
                searchModel: shell.searchModel || null
                searchActive: shell.searchActive
                searchPending: shell.searchPending
                searchError: shell.searchError
                onSearchRequested: shell.searchRequested(field, text)
                onClearSearchRequested: shell.clearSearchRequested()
                changedFiles: shell.changedFiles || null
                diffModel: shell.diffModel || null
                details: shell.commitDetails
                selectedCommit: shell.selectedCommit
                selectedRow: shell.selectedGraphRow
                detailsPending: shell.detailsPending
                headSummary: shell.headSummary
                laneCount: shell.graphLaneCount
                firstRow: shell.graphFirstRow
                newer: shell.graphCanGoNewer
                older: shell.graphCanGoOlder
                pending: shell.graphPending
                failed: shell.graphFailed
                onShowNewer: shell.graphNewerRequested()
                onShowOlder: shell.graphOlderRequested()
                onSelectRow: shell.graphRowRequested(row)
                onToggleFolder: shell.changedFolderRequested(row)
                onOpenFile: shell.changedFileRequested(row)
                onInvestigateRequested: shell.showFileInvestigation(mode, path)
                onExplainRequested: shell.startModelSuggestion("explain", {})
                onSplitRequested: {
                    shell.historyController.previewSplit(commit)
                    shell.splitOpen = true
                    splitPlanner.openPlanner()
                }
            }

            Column {
                anchors.centerIn: parent
                visible: !shell.reportingProductivity && !shell.showingTools && !shell.showingRecovery && !shell.showingRebase && !shell.showingConflicts && !historyPage.visible && !(shell.showingChanges && shell.repositoryPath !== "")
                anchors.horizontalCenterOffset: liveSidebar.visible ? liveSidebar.width / 2 : 0
                width: Math.min(parent.width - (liveSidebar.visible ? liveSidebar.width : 0) - 40, 520)
                spacing: theme.gap

                Text {
                    objectName: "workspaceStateHeading"
                    Accessible.role: shell.viewState === "error" ? Accessible.AlertMessage : Accessible.Heading
                    Accessible.name: text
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
                        : shell.viewState === "error" ? qsTr("Check that the folder contains a Git repository and that you can read it.")
                        : shell.viewState === "repository" || shell.viewState === "unborn" ? shell.headName
                        : qsTr("Choose an existing repository folder, or use Remote to clone one.")
                    textFormat: Text.PlainText
                    color: theme.muted
                    font.pixelSize: theme.body
                }

                ShellButton {
                    objectName: "focusRepositoryPath"
                    anchors.horizontalCenter: parent.horizontalCenter
                    theme: theme
                    visible: shell.viewState === "empty" || shell.viewState === "error"
                    label: shell.viewState === "error" ? qsTr("Try another path") : qsTr("Enter repository path")
                    onTriggered: {
                        if (shell.viewState === "error") repositoryBar.focusPath()
                        else shell.openRepositoryPicker()
                    }
                }

                Text {
                    visible: shell.repositoryPath !== ""
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WrapAnywhere
                    text: shell.repositoryPath
                    textFormat: Text.PlainText
                    color: theme.muted
                    font.pixelSize: theme.small
                }

                Text {
                    visible: shell.operationName !== ""
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: shell.operationName
                    color: theme.amber
                    font.pixelSize: theme.small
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
                id: gitNotice
                anchors.centerIn: parent
                visible: shell.gitUnavailable
                text: qsTr("Git 2.43 or later required for Git commands")
                color: theme.muted
                font.pixelSize: theme.small
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: theme.gutter
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Text {
                    objectName: "backendLabel"
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("libgit2 %1").arg(shell.backendVersion)
                    color: theme.muted
                    font.pixelSize: theme.small
                }

                ShellButton {
                    objectName: "releaseLink"
                    height: 24
                    theme: theme
                    visible: !shell.designPreview
                    label: Qt.application.version ? qsTr("Releases · %1").arg(Qt.application.version) : qsTr("Releases")
                    Accessible.description: qsTr("Opens the project releases page in your browser.")
                    onTriggered: Qt.openUrlExternally("https://github.com/miladmoham1400/gitline/releases")
                }
            }
        }
    }
    RepositoryFolderPicker {
        id: repositoryPicker
        objectName: "repositoryFolderPicker"
        anchors.fill: parent
        z: 25
        visible: shell.repositoryPickerOpen
        theme: theme
        controller: shell.folderBrowserController
        onChosen: {
            shell.repositoryPickerOpen = false
            shell.repositoryOpenRequested(folder)
        }
        onDismissed: {
            shell.repositoryPickerOpen = false
            repositoryBar.focusPath()
        }
    }

    CommandPalette {
        objectName: "commandPalette"
        anchors.fill: parent
        z: 20
        visible: shell.paletteOpen
        theme: theme
        controller: shell.historyController
        onDismissed: shell.dismissPalette()
        onChosen: {
            shell.dismissPalette()
            if (id !== "palette") shell.historyController.executeProductivityCommand(id)
        }
    }

    ProductivityPreferences {
        objectName: "productivityPreferences"
        anchors.fill: parent
        z: 21
        visible: shell.preferencesOpen
        theme: theme
        controller: shell.historyController
        onClosed: { shell.preferencesOpen = false; repositoryBar.focusPath() }
        onModelRequested: {
            shell.preferencesOpen = false
            shell.modelPreferencesOpen = true
        }
    }

    ModelPreferences {
        anchors.fill: parent
        z: 21
        visible: shell.modelPreferencesOpen
        theme: theme
        controller: shell.historyController ? shell.historyController.modelConnectivity : null
        onClosed: {
            shell.modelPreferencesOpen = false
            shell.preferencesOpen = true
        }
    }

    HostingPanel {
        id: hostingPanel
        anchors.fill: parent
        z: 22
        visible: shell.hostingOpen
        theme: theme
        gitLab: shell.usingGitLab
        controller: gitLab ? shell.gitlabController : shell.githubController
        remote: shell.remoteInfo
        modelSuggestions: shell.modelSuggestions
        onModelPullRequested: shell.startModelSuggestion("pull", {base: base, head: head}, acceptDraft)
        onClosed: {
            shell.hostingOpen = false
            if (shell.attentionOpen) attentionPanel.forceActiveFocus()
            else if (gitLab) showGitLab.forceActiveFocus()
            else showGitHub.forceActiveFocus()
        }
    }

    SplitPlanner {
        id: splitPlanner
        anchors.fill: parent
        z: 22
        visible: shell.splitOpen
        theme: theme
        controller: shell.historyController
        onModelSplitRequested: shell.startModelSuggestion("split", {}, function(result) {
            if (splitPlanner.visible && !splitPlanner.stale) splitPlanner.applyModelSplit(result)
        })
        onClosed: {
            shell.historyController.cancelSplit()
            shell.splitOpen = false
            shell.forceActiveFocus()
        }
    }

    ModelSuggestion {
        anchors.fill: parent
        z: 24
        visible: shell.modelSuggestionOpen
        theme: theme
        controller: shell.historyController
        onClosed: shell.closeModelSuggestion()
        onAccepted: {
            if (shell.modelSuggestionApply) shell.modelSuggestionApply(result)
            shell.closeModelSuggestion()
        }
    }

    AttentionPanel {
        id: attentionPanel
        anchors.fill: parent
        z: 21
        visible: shell.attentionOpen
        enabled: !shell.hostingOpen
        theme: theme
        github: shell.githubController
        gitlab: shell.gitlabController
        onClosed: { shell.attentionOpen = false; showAttention.forceActiveFocus() }
        onItemRequested: {
            var target = gitLab ? shell.gitlabController : shell.githubController
            target.openAttention(repository, number)
            shell.openHosting(gitLab)
        }
    }

}
