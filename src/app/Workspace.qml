import QtQuick 2.14

Shell {
    historyController: appViewModel
    folderBrowserController: appViewModel
    light: appViewModel.productivityPreferences.theme === "light"
    backendVersion: appViewModel.backendVersion
    viewState: designPreview ? "ready" : appViewModel.repositoryState
    headSummary: appViewModel.headSummary
    headName: appViewModel.headName
    gitUnavailable: appViewModel.gitUnavailable
    repositoryPath: appViewModel.repositoryPath
    operationName: appViewModel.operationName
    repositoryTabs: appViewModel.repositoryTabs
    sidebarRows: appViewModel.sidebarRows
    remoteInfo: appViewModel.remoteInfo
    getRemoteLease: function(remote, branch) { return appViewModel.remoteLease(remote, branch) }
    onCloneRequested: appViewModel.cloneRepository(source, destination)
    onRemoteRequested: appViewModel.runRemote(action, remote, branch, lease)
    refCanUndo: appViewModel.refCanUndo
    onRefRequested: appViewModel.changeRef(action, name, value, message)
    onHiddenRefsRequested: appViewModel.toggleHiddenRefs()
    onRefUndoRequested: appViewModel.undoRefChange()
    activeRepository: appViewModel.activeRepository
    sidebarVisible: appViewModel.sidebarVisible
    stagedFiles: appViewModel.stagedFiles
    unstagedFiles: appViewModel.unstagedFiles
    workingStatusState: appViewModel.workingStatusState
    changesWritable: appViewModel.changesWritable
    changesBusy: appViewModel.changesBusy
    amendAvailable: appViewModel.amendAvailable
    amending: appViewModel.amending
    commitDraft: appViewModel.commitDraft
    writeFeedback: appViewModel.writeFeedback
    writeError: appViewModel.writeError
    onCommitDraftRequested: appViewModel.prepareCommitDraft()
    onCommitDraftEdited: appViewModel.setCommitDraft(text)
    onAmendRequested: appViewModel.setAmending(enabled)
    onStageRequested: appViewModel.stagePath(path)
    onUnstageRequested: appViewModel.unstagePath(path)
    onCommitRequested: appViewModel.submitCommit()
    patchDetails: appViewModel.patchDetails
    discardCanUndo: appViewModel.discardCanUndo
    onPatchRequested: appViewModel.reviewPatch(path, staged, discard)
    onPatchClosed: appViewModel.closePatch()
    onPatchApplied: appViewModel.applyPatch(level, hunk, lines)
    onDiscardUndoRequested: appViewModel.undoDiscard()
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
