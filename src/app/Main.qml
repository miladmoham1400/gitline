import QtQuick.Window 2.14

Window {
    width: 1280
    height: 800
    minimumWidth: 680
    minimumHeight: 580
    visible: true
    title: qsTr("GitLane")

    readonly property alias backendVersion: shell.backendVersion
    function benchmarkScroll(offset) { shell.benchmarkScroll(offset) }

    readonly property alias displayedGraphRows: shell.displayedGraphRows
    readonly property alias displayedHead: shell.displayedHead
    readonly property alias gitUnavailableShown: shell.gitUnavailableShown
    property alias designPreview: shell.designPreview
    property alias lightTheme: shell.light
    property alias activeTab: shell.activeTab

    Shell {
        id: shell
        anchors.fill: parent
        backendVersion: appViewModel.backendVersion
        viewState: designPreview ? "ready" : appViewModel.repositoryState
        headSummary: appViewModel.headSummary
        headName: appViewModel.headName
        gitUnavailable: appViewModel.gitUnavailable
        repositoryPath: appViewModel.repositoryPath
        operationName: appViewModel.operationName
        repositoryTabs: appViewModel.repositoryTabs
        sidebarRows: appViewModel.sidebarRows
        activeRepository: appViewModel.activeRepository
        sidebarVisible: appViewModel.sidebarVisible
        stagedFiles: appViewModel.stagedFiles
        unstagedFiles: appViewModel.unstagedFiles
        workingStatusState: appViewModel.workingStatusState
        graphModel: appViewModel.graphModel
        searchModel: appViewModel.searchModel
        searchActive: appViewModel.searchActive
        searchPending: appViewModel.searchPending
        searchError: appViewModel.searchError
        onSearchRequested: appViewModel.searchHistory(field, text)
        onClearSearchRequested: appViewModel.clearSearch()
        changedFiles: appViewModel.changedFiles
        diffModel: appViewModel.diffModel
        commitDetails: appViewModel.commitDetails
        selectedCommit: appViewModel.selectedCommit
        selectedGraphRow: appViewModel.selectedGraphRow
        detailsPending: appViewModel.detailsPending
        graphLaneCount: appViewModel.graphLaneCount
        graphFirstRow: appViewModel.graphFirstRow
        graphCanGoNewer: appViewModel.graphCanGoNewer
        graphCanGoOlder: appViewModel.graphCanGoOlder
        graphPending: appViewModel.graphPending
        graphFailed: appViewModel.graphFailed
        onGraphNewerRequested: appViewModel.showNewerGraphPage()
        onGraphOlderRequested: appViewModel.showOlderGraphPage()
        onGraphRowRequested: appViewModel.selectGraphRow(row)
        onChangedFolderRequested: appViewModel.toggleChangedFolder(row)
        onChangedFileRequested: appViewModel.openChangedFile(row)
        onRepositoryOpenRequested: appViewModel.openRepository(path)
        onRepositoryActivateRequested: appViewModel.activateRepository(tabId)
        onRepositoryCloseRequested: appViewModel.closeRepository(tabId)
        onSidebarToggleRequested: appViewModel.toggleSidebar()
    }
}
