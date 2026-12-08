#pragma once

#include "git_recovery.h"
#include "git_maintenance.h"
#include "git_repository_tools.h"
#include "git_conflict.h"
#include "git_history.h"
#include "git_patch.h"
#include "git_cli.h"

#include <QObject>
#include <QMap>
#include <QStringList>
#include <QThread>
#include <QVector>

#include <optional>

namespace gitlane {

struct WriteTarget
{
    QString directory;
    QString gitDirectory;
    QString commonDirectory;
    bool bare = false;
    bool standalone = false;

    static WriteTarget fromPaths(const QString &directory, const QString &gitDirectory, const QString &commonDirectory,
                                 bool bare = false);
    unsigned affectedScopes(const WriteTarget &other, unsigned scopes) const;
};

GitCommand boundGitCommand(const WriteTarget &target, const QString &executable, const QStringList &arguments);

struct WriteStep
{
    QStringList arguments;
    unsigned scopes = 0;
    QByteArray input;
    bool network = false;
    QMap<QString, QString> environment = {};
};

struct RecoverySpec
{
    QStringList paths;
    QStringList refs;
    bool branchConfig = false;
    QMap<QString, QString> expectedRefs;
    bool historyState = false;
    bool rebaseState = false;
    unsigned metadata = 0;
};

struct ExpectedWriteHead
{
    QString id;
    QString branch;
};

struct WritePlan
{
    QVector<WriteStep> steps;
    bool requiresRecovery = true;
    RecoverySpec recovery;
    QString summary;
    std::optional<ExpectedWriteHead> expectedHead;
    std::optional<PatchGuard> patchGuard;
    QString remoteName;
    QString cloneDestination;
    bool explicitLease = false;
    std::optional<HistoryRequest> history = std::nullopt;
    std::optional<ConflictResolution> conflict = std::nullopt;
    std::optional<ConflictFinish> conflictFinish = std::nullopt;
    std::optional<RebaseRequest> rebase = std::nullopt;
    QString pullTrackingRef = {};
    std::optional<RepositoryAction> repositoryAction = std::nullopt;
    QMap<QString, QString> referenceGuards = {};
    std::optional<SplitRequest> split = std::nullopt;
    std::optional<MaintenanceReview> maintenance = std::nullopt;
};

struct WritePreview
{
    QString summary;
    unsigned scopes = 0;
    bool requiresRecovery = false;
    bool undoAvailable = false;
    QStringList paths;
    QStringList refs;
};

struct WriteOperation
{
    QString summary;
    WritePlan forward;

    WritePreview preview() const;
    WritePlan run() const;
};

enum class WriteState { Queued, Running, Cancelling, Succeeded, Failed, PartialFailure, Cancelled, RecoveryRequired, RecoveryConflict, StaleHead, StalePatch, StaleLease, HistoryPreflight };

struct WriteResult
{
    quint64 id = 0;
    WriteState state = WriteState::Failed;
    int completedSteps = 0;
    int exitCode = -1;
    unsigned affectedScopes = 0;
    QString recoveryId;
    QString maintenanceBackup = {};
};

class GitWriteQueue final : public QObject
{
    Q_OBJECT

public:
    explicit GitWriteQueue(QObject *parent = nullptr);
    ~GitWriteQueue() override;
    quint64 submit(const WriteTarget &target, const QString &executable, const WritePlan &plan);
    void cancel(quint64 id);
    quint64 undo(const WriteTarget &target, const QString &id, const QByteArray &observedState = {});
    void inspect(const WriteTarget &target, const QString &id, quint64 review = 0);
    void catalogRecovery(const WriteTarget &target, quint64 review);
    void pruneRecovery(const WriteTarget &target, quint64 review);
    void listRecovery(const WriteTarget &target);

signals:
    void recoveryInspected(const gitlane::RecoveryPreview &preview);
    void recoveryReviewed(const gitlane::WriteTarget &target, const gitlane::RecoveryPreview &preview, quint64 review);
    void recoveryCatalog(const gitlane::WriteTarget &target, const QVector<gitlane::RecoveryPreview> &entries, quint64 review);
    void recoveryPruned(const gitlane::WriteTarget &target, int removed, quint64 review);
    void recoveryListed(const gitlane::WriteTarget &target, const QStringList &ids);
    void stateChanged(quint64 id, gitlane::WriteState state);
    void progressChanged(quint64 id, int percent);
    void finished(const gitlane::WriteResult &result);
    void repositoryChanged(const gitlane::WriteTarget &target, unsigned scopes);

private:
    class Worker;
    QThread thread_;
    Worker *worker_;
    quint64 nextId_ = 1;
};

} // namespace gitlane

Q_DECLARE_METATYPE(gitlane::WriteResult)
Q_DECLARE_METATYPE(gitlane::WriteState)
