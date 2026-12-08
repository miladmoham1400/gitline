#pragma once

#include "model_connectivity.h"
#include "hosting_view_model.h"

#include "diff_model.h"
#include "history_models.h"
#include "repo_session.h"
#include "repository_refresh.h"

#include <QObject>
#include <QStringList>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <vector>

namespace gitlane {

class RepositoryWorker;
namespace core { struct GraphPage; }

class AppViewModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap repositoryFolders READ repositoryFolders NOTIFY repositoryFoldersChanged)
    Q_PROPERTY(QObject *modelConnectivity READ modelConnectivity CONSTANT)
    Q_PROPERTY(QVariantMap modelWorkflow READ modelWorkflow NOTIFY modelWorkflowChanged)
    Q_PROPERTY(QObject *hosting READ hosting CONSTANT)
    Q_PROPERTY(QObject *gitLabHosting READ gitLabHosting CONSTANT)
    Q_PROPERTY(QVariantList stagedFiles READ stagedFiles NOTIFY workingStatusChanged)
    Q_PROPERTY(QVariantList unstagedFiles READ unstagedFiles NOTIFY workingStatusChanged)
    Q_PROPERTY(QString workingStatusState READ workingStatusState NOTIFY workingStatusChanged)
    Q_PROPERTY(bool changesWritable READ changesWritable NOTIFY workingStatusChanged)
    Q_PROPERTY(bool changesBusy READ changesBusy NOTIFY workingStatusChanged)
    Q_PROPERTY(bool amendAvailable READ amendAvailable NOTIFY workingStatusChanged)
    Q_PROPERTY(bool amending READ amending NOTIFY workingStatusChanged)
    Q_PROPERTY(QString commitDraft READ commitDraft NOTIFY commitDraftChanged)
    Q_PROPERTY(QString writeFeedback READ writeFeedback NOTIFY workingStatusChanged)
    Q_PROPERTY(bool writeError READ writeError NOTIFY workingStatusChanged)
    Q_PROPERTY(QVariantMap patchDetails READ patchDetails NOTIFY patchChanged)
    Q_PROPERTY(bool discardCanUndo READ discardCanUndo NOTIFY workingStatusChanged)
    Q_PROPERTY(bool refCanUndo READ refCanUndo NOTIFY workingStatusChanged)
    Q_PROPERTY(QVariantMap remoteInfo READ remoteInfo NOTIFY remoteChanged)
    Q_PROPERTY(QString backendVersion READ backendVersion CONSTANT)
    Q_PROPERTY(QString repositoryState READ repositoryState NOTIFY startupChanged)
    Q_PROPERTY(QString headSummary READ headSummary NOTIFY startupChanged)
    Q_PROPERTY(QString headName READ headName NOTIFY startupChanged)
    Q_PROPERTY(QString repositoryPath READ repositoryPath NOTIFY startupChanged)
    Q_PROPERTY(QString operationName READ operationName NOTIFY startupChanged)
    Q_PROPERTY(QVariantList repositoryTabs READ repositoryTabs NOTIFY tabsChanged)
    Q_PROPERTY(QVariantList sidebarRows READ sidebarRows NOTIFY startupChanged)
    Q_PROPERTY(int activeRepository READ activeRepository NOTIFY startupChanged)
    Q_PROPERTY(bool sidebarVisible READ sidebarVisible NOTIFY startupChanged)
    Q_PROPERTY(QAbstractItemModel *graphModel READ graphModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *searchModel READ searchModel CONSTANT)
    Q_PROPERTY(bool searchActive READ searchActive NOTIFY searchChanged)
    Q_PROPERTY(bool searchPending READ searchPending NOTIFY searchChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY searchChanged)
    Q_PROPERTY(QAbstractItemModel *changedFiles READ changedFiles CONSTANT)
    Q_PROPERTY(QObject *diffModel READ diffModel CONSTANT)
    Q_PROPERTY(int selectedGraphRow READ selectedGraphRow NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedCommit READ selectedCommit NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap commitDetails READ commitDetails NOTIFY detailsChanged)
    Q_PROPERTY(bool detailsPending READ detailsPending NOTIFY detailsChanged)
    Q_PROPERTY(int graphLaneCount READ graphLaneCount NOTIFY graphRowsChanged)
    Q_PROPERTY(int graphFirstRow READ graphFirstRow NOTIFY graphRowsChanged)
    Q_PROPERTY(bool graphCanGoNewer READ graphCanGoNewer NOTIFY graphChanged)
    Q_PROPERTY(bool graphCanGoOlder READ graphCanGoOlder NOTIFY graphChanged)
    Q_PROPERTY(bool graphPending READ graphPending NOTIFY graphChanged)
    Q_PROPERTY(bool graphFailed READ graphFailed NOTIFY graphChanged)
    Q_PROPERTY(QVariantMap historyHead READ historyHead NOTIFY startupChanged)
    Q_PROPERTY(QVariantMap productivityPreferences READ productivityPreferences NOTIFY productivityChanged)
    Q_PROPERTY(QVariantList availableCommands READ availableCommands NOTIFY commandsChanged)
    Q_PROPERTY(QVariantMap fileInvestigation READ fileInvestigation NOTIFY fileInvestigationChanged)
    Q_PROPERTY(QString currentFilePath READ currentFilePath NOTIFY commandsChanged)
    Q_PROPERTY(QVariantMap repositoryTools READ repositoryTools NOTIFY repositoryToolsChanged)
    Q_PROPERTY(QVariantMap repositoryHealth READ repositoryHealth NOTIFY repositoryHealthChanged)
    Q_PROPERTY(QVariantList recoveryRows READ recoveryRows NOTIFY recoveryChanged)
    Q_PROPERTY(QVariantMap recoveryReview READ recoveryReview NOTIFY recoveryChanged)
    Q_PROPERTY(QString recoveryFeedback READ recoveryFeedback NOTIFY recoveryChanged)
    Q_PROPERTY(bool recoveryBusy READ recoveryBusy NOTIFY recoveryChanged)
    Q_PROPERTY(QStringList conflictPaths READ conflictPaths NOTIFY workingStatusChanged)
    Q_PROPERTY(QVariantMap conflictDetails READ conflictDetails NOTIFY conflictChanged)
    Q_PROPERTY(bool conflictPending READ conflictPending NOTIFY conflictChanged)
    Q_PROPERTY(QString conflictOperation READ conflictOperation NOTIFY startupChanged)
    Q_PROPERTY(QVariantMap rebasePreview READ rebasePreview NOTIFY rebaseChanged)
    Q_PROPERTY(QVariantMap splitPreview READ splitPreview NOTIFY splitChanged)
    Q_PROPERTY(QVariantMap rebasePrediction READ rebasePrediction NOTIFY rebasePredictionChanged)
    Q_PROPERTY(bool historyWritable READ historyWritable NOTIFY workingStatusChanged)
    Q_PROPERTY(bool historyCanUndo READ historyCanUndo NOTIFY workingStatusChanged)
    Q_PROPERTY(QString rangeBase READ rangeBase NOTIFY detailsChanged)
    Q_PROPERTY(bool gitUnavailable READ gitUnavailable NOTIFY startupChanged)

public:
    QObject *hosting() { return &hosting_; }
    QObject *gitLabHosting() { return &gitLabHosting_; }
    explicit AppViewModel(QObject *parent = nullptr);
    ~AppViewModel() override;

    void initialize(const QStringList &repositoryPaths, const QString &gitOverride);
    Q_INVOKABLE void openRepository(const QString &path);
    Q_INVOKABLE void browseRepositoryFolders(const QString &path);
    QVariantMap repositoryFolders() const { return repositoryFolders_; }
    Q_INVOKABLE void activateRepository(int id);
    Q_INVOKABLE void closeRepository(int id);
    Q_INVOKABLE void toggleSidebar();
    Q_INVOKABLE void showNewerGraphPage();
    Q_INVOKABLE void showOlderGraphPage();
    Q_INVOKABLE void selectGraphRow(int row);
    Q_INVOKABLE void searchHistory(int field, const QString &text);
    Q_INVOKABLE void clearSearch();
    Q_INVOKABLE void toggleChangedFolder(int row);
    Q_INVOKABLE void openChangedFile(int row);
    Q_INVOKABLE void runHistory(const QString &action, const QString &commit, const QString &source,
                                const QString &expectedCommit, const QString &expectedBranch, int repositoryId);
    QVariantMap productivityPreferences() const;
    QVariantList availableCommands() const;
    QVariantMap fileInvestigation() const;
    QString currentFilePath() const;
    Q_INVOKABLE QVariantList findCommands(const QString &query) const;
    Q_INVOKABLE void executeProductivityCommand(const QString &id);
    Q_INVOKABLE bool editProductivity(const QString &scope, const QString &field, const QString &value,
                                      const QString &command = {});
    Q_INVOKABLE void inspectFile(const QString &mode, const QString &path, const QString &revision = {});
    Q_INVOKABLE QVariantMap previewFlow(const QString &mode, const QString &type, const QString &name) const;
    Q_INVOKABLE void executeFlow(const QVariantMap &preview);
    Q_INVOKABLE void refreshRepositoryTools();
    Q_INVOKABLE void scanRepositoryHealth();
    Q_INVOKABLE void reviewRepositoryMaintenance(const QString &action);
    Q_INVOKABLE void confirmRepositoryMaintenance();
    Q_INVOKABLE void cancelRepositoryMaintenance();
    QVariantMap repositoryHealth() const;
    Q_INVOKABLE void runRepositoryAction(const QString &action, const QString &value = {},
                                        const QString &option = {}, bool flag = false);
    QVariantMap repositoryTools() const;
    Q_INVOKABLE void refreshRecovery();
    Q_INVOKABLE void reviewRecovery(const QString &journal);
    Q_INVOKABLE void restoreReviewedRecovery(const QString &journal);
    Q_INVOKABLE void pruneRecovery();
    QVariantList recoveryRows() const;
    QVariantMap recoveryReview() const;
    QString recoveryFeedback() const;
    bool recoveryBusy() const;
    Q_INVOKABLE void undoHistory();
    Q_INVOKABLE void previewRebase(const QString &upstream);
    Q_INVOKABLE void previewSplit(const QString &commit);
    Q_INVOKABLE void cancelSplit();
    Q_INVOKABLE void runSplit(const QStringList &firstPaths, const QString &firstMessage, const QString &secondMessage);
    QVariantMap splitPreview() const;
    Q_INVOKABLE void previewRebaseOrder(const QStringList &order);
    Q_INVOKABLE void runRebase(bool interactive, const QVariantList &items);
    QVariantMap rebasePreview() const;
    QVariantMap rebasePrediction() const;
    Q_INVOKABLE void openConflict(const QString &path);
    Q_INVOKABLE QString conflictDraft(const QVariantList &choices) const;
    Q_INVOKABLE void resolveConflict(int side, const QVariantList &choices, const QString &edited,
                                    bool manual, const QString &destination);
    Q_INVOKABLE void finishConflictOperation(bool abort);
    QStringList conflictPaths() const;
    QVariantMap conflictDetails() const;
    bool conflictPending() const;
    QString conflictOperation() const;
    Q_INVOKABLE void markRangeBase();
    Q_INVOKABLE void compareRange(bool enabled);
    QString rangeBase() const;
    QVariantMap historyHead() const;
    bool historyWritable() const;
    bool historyCanUndo() const;

    Q_INVOKABLE void prepareCommitDraft();
    Q_INVOKABLE void setCommitDraft(const QString &message);
    Q_INVOKABLE void setAmending(bool enabled);
    Q_INVOKABLE void stagePath(const QString &path);
    Q_INVOKABLE void unstagePath(const QString &path);
    Q_INVOKABLE void submitCommit();
    bool changesWritable() const;
    bool changesBusy() const;
    bool amendAvailable() const;
    bool amending() const;
    QString commitDraft() const;
    QString writeFeedback() const;
    bool writeError() const;

    Q_INVOKABLE void reviewPatch(const QString &path, bool staged, bool discard = false);
    Q_INVOKABLE void closePatch();
    Q_INVOKABLE void applyPatch(int level, int hunk, const QVariantList &lines);
    Q_INVOKABLE void undoDiscard();
    QVariantMap patchDetails() const;
    bool discardCanUndo() const;

    Q_INVOKABLE void changeRef(const QString &action, const QString &name, const QString &value = {},
                               const QString &message = {});
    Q_INVOKABLE void toggleHiddenRefs();
    Q_INVOKABLE void undoRefChange();
    bool refCanUndo() const;

    Q_INVOKABLE void cloneRepository(const QString &source, const QString &destination);
    Q_INVOKABLE void runRemote(const QString &action, const QString &remote, const QString &branch,
                               const QString &lease = {});
    Q_INVOKABLE QString remoteLease(const QString &remote, const QString &branch) const;
    QVariantMap remoteInfo() const;

    QVariantList stagedFiles() const;
    QVariantList unstagedFiles() const;
    QString workingStatusState() const;
    void gitWriteCompleted(int id, unsigned scopes) { refresh_.gitWriteCompleted(id, scopes); }
    WritePreview previewWrite(const WriteOperation &operation) const { return operation.preview(); }
    quint64 runWrite(int id, const WriteOperation &operation);
    quint64 undoWrite(int id, const QString &journal, const QByteArray &observedState = {});
    void inspectRecovery(int id, const QString &journal);
    void listRecovery(int id);
    void cancelWrite(quint64 id) { writes_.cancel(id); }
    QString backendVersion() const;
    QString repositoryState() const;
    QString headSummary() const;
    QString headName() const;
    QString repositoryPath() const;
    QString operationName() const;
    QVariantList repositoryTabs() const;
    QVariantList sidebarRows() const;
    QAbstractItemModel *searchModel() { return &searchModel_; }
    bool searchActive() const { return searchActive_; }
    bool searchPending() const { return searchPending_; }
    QString searchError() const { return searchError_; }
    QAbstractItemModel *graphModel() { return &graphModel_; }
    QAbstractItemModel *changedFiles() { return &changedFiles_; }
    DiffModel *diffModel() { return &diff_; }
    int selectedGraphRow() const;
    QString selectedCommit() const;
    QVariantMap commitDetails() const;
    bool detailsPending() const;
    int graphLaneCount() const;
    int graphFirstRow() const;
    bool graphCanGoOlder() const;
    bool graphCanGoNewer() const;
    bool graphPending() const;
    bool graphFailed() const;
    bool graphReady() const;
    int activeRepository() const { return activeId_; }
    bool sidebarVisible() const;
    bool gitUnavailable() const { return gitProbeDone_ && !gitAvailable_; }
    bool startupDone() const;

    QVariantMap modelWorkflow() const;
    Q_INVOKABLE void beginModelWorkflow(const QString &action, const QVariantMap &options);
    Q_INVOKABLE QVariantMap acceptModelWorkflow();
    Q_INVOKABLE void cancelModelWorkflow();
    QObject *modelConnectivity() { return &modelConnectivity_; }

signals:
    void repositoryFoldersChanged();
    void modelWorkflowChanged();
    void writeStateChanged(quint64 id, gitlane::WriteState state);
    void writeProgressChanged(quint64 id, int percent);
    void recoveryInspected(const gitlane::RecoveryPreview &preview);
    void recoveryListed(const gitlane::WriteTarget &target, const QStringList &ids);
    void writeFinished(const gitlane::WriteResult &result);
    void workingStatusChanged();
    void productivityChanged();
    void commandsChanged();
    void fileInvestigationChanged();
    void openProductivityView(const QString &id);
    void conflictChanged();
    void repositoryToolsChanged();
    void repositoryHealthChanged();
    void recoveryChanged();
    void rebaseChanged();
    void splitChanged();
    void rebasePredictionChanged();
    void remoteChanged();
    void patchChanged();
    void commitDraftChanged();
    void refreshMeasured(int id, unsigned scopes, qint64 debounceMs, qint64 executionMs);
    void startupChanged();
    void tabsChanged();
    void graphChanged();
    void searchChanged();
    void graphRowsChanged();
    void selectionChanged();
    void detailsChanged();

private:
    HostingViewModel hosting_;
    HostingViewModel gitLabHosting_{nullptr, true};
    ModelConnectivity modelConnectivity_;
    QVariantMap repositoryFolders_;
    quint64 repositoryFolderRequest_ = 0;
    quint64 modelWorkflowGeneration_ = 0;
    int modelWorkflowTab_ = 0;
    QString modelWorkflowAction_;
    QString modelWorkflowReview_;
    QString modelWorkflowError_;
    QString modelWorkflowDraft_;
    QVariantMap modelWorkflowOptions_;
    QByteArray modelWorkflowConflict_;
    bool modelWorkflowPreparing_ = false;

    void loadRepositoryTools(int id);
    const RepoSession *activeSession() const;
    const core::GraphPage *activeGraphPage() const;
    void refreshGraphModel();
    void refreshCommitDetails();
    void requestCommitDetails(const QString &base = {});
    void prefetchActiveGraph();
    void requestGraphPage(int id);
    void scanSearch(unsigned int generation);
    void applyRefresh(int id, const RefreshResult &result);
    quint64 enqueueWrite(int id, const WritePlan &plan);
    void submitChangesPlan(WritePlan plan, bool commit, bool discard = false);
    void changePath(const QString &path, bool stage);
    void applyChangesWriteResult(const WriteResult &result);
    void applyRemoteResult(const WriteResult &result);

    QThread workerThread_;
    RepositoryWorker *worker_;
    RepositoryRefresh refresh_;
    GitWriteQueue writes_;
    std::vector<RepoSession> sessions_;
    GraphListModel graphModel_;
    GraphListModel searchModel_;
    std::atomic_uint searchGeneration_{0};
    bool searchActive_ = false;
    bool searchPending_ = false;
    QString searchError_;
    ChangedFilesModel changedFiles_;
    DiffModel diff_;
    int activeId_ = 0;
    int nextId_ = 1;
    QString graphGitExecutable_;
    QString writeGitExecutable_;
    quint64 nextRecoveryRequest_ = 1;
    quint64 remoteJob_ = 0;
    int remoteProgress_ = -1;
    QString remoteFeedback_;
    QString remoteCloneDestination_;
    bool remoteError_ = false;
    bool gitProbeDone_ = false;
    QJsonObject productivity_;
    bool productivityBusy_ = false;
    QString productivityFeedback_;
    bool gitAvailable_ = false;
    bool gitWorktrees_ = false;
    bool gitSparseCheckout_ = false;
    bool gitLfs_ = false;
    quint64 nextToolsRequest_ = 1;
};

} // namespace gitlane
