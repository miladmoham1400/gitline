#include "git_write_queue.h"

#include "git_cli.h"
#include "git_reader.h"
#include "repository_scope.h"

#include <QDir>
#include <QFileInfo>
#include <QLockFile>

#include <algorithm>
#include <deque>
#include <map>
#include <utility>

namespace gitlane {
namespace {

QString canonical(const QString &path)
{
    if (path.isEmpty())
        return {};
    return QDir::fromNativeSeparators(QFileInfo(path).canonicalFilePath());
}

bool matchesHead(const WriteTarget &target, const std::optional<ExpectedWriteHead> &expected)
{
    if (!expected)
        return true;
    const auto snapshot = core::readRepository(target.directory.toUtf8().toStdString(), nullptr, true, false);
    return snapshot && QString::fromStdString(snapshot->head.id) == expected->id
        && QString::fromStdString(snapshot->head.name) == expected->branch;
}

bool matchesReferenceGuards(const WriteTarget &target, const QMap<QString, QString> &guards)
{
    if (guards.isEmpty())
        return true;
    const auto snapshot = core::readRepository(target.directory.toUtf8().toStdString(), nullptr, false, true);
    if (!snapshot)
        return false;
    for (auto guard = guards.cbegin(); guard != guards.cend(); ++guard)
        if (!std::any_of(snapshot->refs.cbegin(), snapshot->refs.cend(), [&](const core::RepositoryRef &ref) {
                return ref.kind == core::RefKind::Local && "refs/heads/" + QString::fromStdString(ref.name) == guard.key()
                    && QString::fromStdString(ref.directId) == guard.value();
            }))
            return false;
    return true;
}

bool matchesPatch(const WriteTarget &target, const QString &executable, const std::optional<PatchGuard> &expected)
{
    return !expected || (!expected->fingerprint.isEmpty()
        && readPatch(target, executable, expected->source).guard.fingerprint == expected->fingerprint);
}

} // namespace

WriteTarget WriteTarget::fromPaths(const QString &directory, const QString &gitDirectory, const QString &commonDirectory, bool bare)
{
    return {canonical(directory), canonical(gitDirectory), canonical(commonDirectory), bare};
}

unsigned WriteTarget::affectedScopes(const WriteTarget &other, unsigned scopes) const
{
    if (commonDirectory.isEmpty() || commonDirectory != other.commonDirectory)
        return 0;
    if (gitDirectory == other.gitDirectory)
        return scopes | ((scopes & Refs) ? Head : 0u);
    return scopes & Refs ? Head | Refs : 0u;
}

GitCommand boundGitCommand(const WriteTarget &target, const QString &executable, const QStringList &arguments)
{
    GitCommand command;
    command.executable = executable;
    command.workingDirectory = target.directory;
    command.arguments = arguments;
    // Bind the command to the selected repository, even when GitLane was launched by Git.
    for (const auto *name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE",
                             "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_PREFIX",
                             "GIT_NAMESPACE", "GIT_QUARANTINE_PATH", "GIT_CONFIG_COUNT", "GIT_CONFIG_PARAMETERS"})
        command.environment.remove(QString::fromLatin1(name));
    if (!target.standalone) {
        command.environment.insert(QStringLiteral("GIT_DIR"), target.gitDirectory);
        command.environment.insert(QStringLiteral("GIT_COMMON_DIR"), target.commonDirectory);
        if (!target.bare)
            command.environment.insert(QStringLiteral("GIT_WORK_TREE"), target.directory);
    }
    return command;
}

WritePreview WriteOperation::preview() const
{
    unsigned scopes = 0;
    for (const auto &step : forward.steps)
        scopes |= step.scopes;
    return {summary, scopes, forward.requiresRecovery || !forward.pullTrackingRef.isEmpty(), false, forward.recovery.paths, forward.recovery.refs};
}

WritePlan WriteOperation::run() const
{
    auto plan = forward;
    plan.summary = summary;
    return plan;
}

class GitWriteQueue::Worker final : public QObject
{
public:
    explicit Worker(GitWriteQueue *owner) : owner_(owner) {}

    void submit(quint64 id, const WriteTarget &target, const QString &executable, const WritePlan &plan)
    {
        if (target.commonDirectory.isEmpty() || (!target.standalone && target.gitDirectory.isEmpty()) || target.directory.isEmpty()
            || executable.isEmpty() || (plan.steps.isEmpty() && !plan.history && !plan.conflict && !plan.conflictFinish && !plan.rebase && !plan.repositoryAction && !plan.split && !plan.maintenance)
            || ((plan.history || plan.conflict || plan.conflictFinish || plan.rebase || plan.split) && !plan.requiresRecovery)
            || std::any_of(plan.steps.begin(), plan.steps.end(), [](const WriteStep &step) {
                return step.arguments.isEmpty() || !step.scopes || (step.scopes & ~All);
            })) {
            deliver(target, {id, WriteState::Failed});
            return;
        }

        enqueue({id, target, executable, plan, {}, {}, false});
    }

    void undo(quint64 id, const WriteTarget &target, const QString &journal, const QByteArray &observedState)
    {
        if (target.commonDirectory.isEmpty() || journal.isEmpty()) {
            deliver(target, {id, WriteState::RecoveryRequired});
            return;
        }
        enqueue({id, target, {}, {}, journal, observedState, true});
    }

    void cancel(quint64 id)
    {
        for (auto &[key, lane] : lanes_) {
            if (lane.cli && lane.current.id == id) {
                if (!lane.cancelling) {
                    lane.cancelling = true;
                    state(id, WriteState::Cancelling);
                    // Let the active Git command, including synchronous hooks, leave the
                    // repository before releasing the lane. Cancel its remaining steps.
                }
                return;
            }
            const auto found = std::find_if(lane.waiting.begin(), lane.waiting.end(),
                                            [id](const Job &job) { return job.id == id; });
            if (found != lane.waiting.end()) {
                const auto target = found->target;
                lane.waiting.erase(found);
                deliver(target, {id, WriteState::Cancelled});
                return;
            }
        }
    }

private:
    struct Job
    {
        quint64 id = 0;
        WriteTarget target;
        QString executable;
        WritePlan plan;
        QString journal;
        QByteArray observedState;
        bool undo = false;
    };

    struct Lane
    {
        std::deque<Job> waiting;
        Job current;
        GitCli *cli = nullptr;
        int completed = 0;
        int progress = -1;
        unsigned affected = 0;
        bool cancelling = false;
        bool staleLease = false;
        QByteArray pushStatusTail;
        std::unique_ptr<QLockFile> recoveryLock;
    };

    void enqueue(Job job)
    {
        const auto key = job.target.commonDirectory;
        auto &lane = lanes_[key];
        state(job.id, WriteState::Queued);
        lane.waiting.push_back(std::move(job));
        if (!lane.cli)
            advance(key);
    }

    void state(quint64 id, WriteState value)
    {
        QMetaObject::invokeMethod(owner_, [owner = owner_, id, value] { emit owner->stateChanged(id, value); },
                                  Qt::QueuedConnection);
    }

    void deliver(const WriteTarget &target, const WriteResult &result)
    {
        QMetaObject::invokeMethod(owner_, [owner = owner_, target, result] {
            if (result.affectedScopes && !target.standalone)
                emit owner->repositoryChanged(target, result.affectedScopes);
            emit owner->stateChanged(result.id, result.state);
            emit owner->finished(result);
        }, Qt::QueuedConnection);
    }

    void advance(const QString &key)
    {
        auto &lane = lanes_.at(key);
        lane.recoveryLock.reset();
        while (true) {
            if (lane.waiting.empty()) {
                lanes_.erase(key);
                return;
            }
            lane.current = std::move(lane.waiting.front());
            lane.waiting.pop_front();
            lane.completed = 0;
            lane.affected = 0;
            lane.progress = -1;
            lane.cancelling = false;
            lane.staleLease = false;
            lane.pushStatusTail.clear();
            const auto &job = lane.current;
            const QFileInfo destination(job.plan.cloneDestination);
            if ((!job.plan.cloneDestination.isEmpty() && (destination.exists() || destination.isSymLink()))
                || (!job.plan.remoteName.isEmpty() && !core::hasRemote(job.target.directory.toUtf8().toStdString(),
                                                                      job.plan.remoteName.toUtf8().toStdString()))) {
                deliver(job.target, {job.id, WriteState::Failed});
                continue;
            }
            if (!job.undo && (!matchesHead(job.target, job.plan.expectedHead)
                || !matchesReferenceGuards(job.target, job.plan.referenceGuards))) {
                deliver(job.target, {job.id, WriteState::StaleHead});
                continue;
            }
            if (!job.undo && !matchesPatch(job.target, job.executable, job.plan.patchGuard)) {
                deliver(job.target, {job.id, WriteState::StalePatch});
                continue;
            }
            if (job.plan.repositoryAction && (repositoryActionNeedsRecovery(job.plan.repositoryAction->action)
                    != job.plan.requiresRecovery || !prepareRepositoryAction(job.target, job.executable, lane.current.plan))) {
                deliver(job.target, {job.id, WriteState::HistoryPreflight});
                continue;
            }
            if (job.plan.maintenance) {
                GitRecovery recovery(job.target);
                const auto lockPath = recovery.lockPath();
                auto lock = std::make_unique<QLockFile>(lockPath);
                lock->setStaleLockTime(0);
                if (lockPath.isEmpty() || !lock->tryLock() ||
                    !matchesMaintenanceReview(job.target, job.executable, *job.plan.maintenance)) {
                    deliver(job.target, {job.id, WriteState::HistoryPreflight});
                    continue;
                }
                if (job.plan.maintenance->action == "prune") {
                    state(job.id, WriteState::Running);
                    QString backup;
                    const auto outcome = pruneReviewedObjects(job.target, job.executable, *job.plan.maintenance, backup);
                    const auto value = outcome == PruneOutcome::Succeeded ? WriteState::Succeeded
                        : outcome == PruneOutcome::RecoveryRequired ? WriteState::RecoveryRequired
                        : outcome == PruneOutcome::Restored ? WriteState::PartialFailure : WriteState::Failed;
                    deliver(job.target, {job.id, value, value == WriteState::Succeeded ? 1 : 0,
                                         value == WriteState::Succeeded ? 0 : -1,
                                         backup.isEmpty() ? 0u : unsigned(Refs), {}, backup});
                    continue;
                }
                prepareMaintenanceSteps(lane.current.plan);
                lane.recoveryLock = std::move(lock);
                break;
            }
            if (!job.undo && !job.plan.requiresRecovery)
                break;

            GitRecovery recovery(job.target);
            const auto lockPath = recovery.lockPath();
            if (lockPath.isEmpty()) {
                deliver(job.target, {job.id, WriteState::RecoveryRequired});
                continue;
            }
            auto lock = std::make_unique<QLockFile>(lockPath);
            lock->setStaleLockTime(0);
            if (!lock->tryLock()) {
                deliver(job.target, {job.id, WriteState::RecoveryRequired});
                continue;
            }
            if (job.undo) {
                state(job.id, WriteState::Running);
                const bool success = recovery.restore(job.journal, job.observedState, lane.affected);
                deliver(job.target, {job.id, success ? WriteState::Succeeded
                                                     : lane.affected ? WriteState::PartialFailure : WriteState::RecoveryConflict,
                                    0, -1, lane.affected, job.journal});
                continue;
            }
            if (job.plan.history && !prepareHistoryWrite(job.target, job.executable, lane.current.plan)) {
                deliver(job.target, {job.id, WriteState::HistoryPreflight});
                continue;
            }
            if (job.plan.conflictFinish && !prepareConflictFinish(job.target, job.executable, lane.current.plan)) {
                deliver(job.target, {job.id, WriteState::HistoryPreflight});
                continue;
            }
            if (job.plan.rebase && !prepareRebaseWrite(job.target, job.executable, lane.current.plan)) {
                deliver(job.target, {job.id, WriteState::HistoryPreflight});
                continue;
            }
            if (job.plan.conflict && !prepareConflictWrite(job.target, lane.current.plan)) {
                deliver(job.target, {job.id, WriteState::StalePatch});
                continue;
            }
            if (job.plan.split && !prepareSplitWrite(job.target, lane.current.plan)) {
                deliver(job.target, {job.id, WriteState::HistoryPreflight});
                continue;
            }
            unsigned scopes = job.plan.split ? Head | Refs : 0u;
            for (const auto &step : job.plan.steps)
                scopes |= step.scopes;
            lane.current.journal = recovery.prepare(job.plan.summary, scopes, job.plan.recovery);
            if (lane.current.journal.isEmpty()) {
                deliver(job.target, {job.id, WriteState::RecoveryRequired});
                continue;
            }
            if (!matchesHead(job.target, job.plan.expectedHead) || !matchesReferenceGuards(job.target, job.plan.referenceGuards)) {
                recovery.markUnused(job.journal);
                deliver(job.target, {job.id, WriteState::StaleHead, 0, -1, 0, job.journal});
                continue;
            }
            if (!matchesPatch(job.target, job.executable, job.plan.patchGuard)) {
                recovery.markUnused(job.journal);
                deliver(job.target, {job.id, WriteState::StalePatch, 0, -1, 0, job.journal});
                continue;
            }
            if (job.plan.history || job.plan.conflictFinish || job.plan.rebase || job.plan.repositoryAction) {
                auto verified = job.plan;
                const bool valid = job.plan.history ? prepareHistoryWrite(job.target, job.executable, verified)
                                                    : job.plan.rebase ? prepareRebaseWrite(job.target, job.executable, verified)
                                                                      : job.plan.repositoryAction ? prepareRepositoryAction(job.target, job.executable, verified)
                                                                      : prepareConflictFinish(job.target, job.executable, verified);
                if (!valid
                    || verified.recovery.paths != job.plan.recovery.paths
                    || verified.recovery.refs != job.plan.recovery.refs
                    || (job.plan.repositoryAction && (verified.recovery.expectedRefs != job.plan.recovery.expectedRefs
                        || verified.steps.first().arguments != job.plan.steps.first().arguments
                        || verified.steps.first().input != job.plan.steps.first().input))
                    || !matchesHead(job.target, job.plan.expectedHead)) {
                    recovery.markUnused(job.journal);
                    deliver(job.target, {job.id, WriteState::HistoryPreflight, 0, -1, 0, job.journal});
                    continue;
                }
            }
            if (job.plan.split) {
                state(job.id, WriteState::Running);
                const bool written = writeCommitSplit(job.target, job.plan);
                if (!written) {
                    recovery.markUnused(job.journal);
                    deliver(job.target, {job.id, WriteState::HistoryPreflight, 0, -1, 0, job.journal});
                } else {
                    const bool sealed = recovery.seal(job.journal);
                    deliver(job.target, {job.id, sealed ? WriteState::Succeeded : WriteState::PartialFailure,
                                         1, 0, Head | Refs, job.journal});
                }
                continue;
            }
            if (job.plan.conflict) {
                if (!prepareConflictWrite(job.target, lane.current.plan)) {
                    recovery.markUnused(job.journal);
                    deliver(job.target, {job.id, WriteState::StalePatch});
                    continue;
                }
                lane.affected = Worktree;
                if (!writeConflictFiles(job.target, job.plan)) {
                    recovery.seal(job.journal);
                    deliver(job.target, {job.id, WriteState::PartialFailure, 0, -1, lane.affected, job.journal});
                    continue;
                }
            }
            lane.recoveryLock = std::move(lock);
            break;
        }
        auto *cli = new GitCli(this);
        lane.cli = cli;
        connect(cli, &GitCli::started, this, [&lane] {
            lane.affected |= lane.current.plan.steps.at(lane.completed).scopes;
        });
        connect(cli, &GitCli::progress, this, [this, &lane](int value) {
            progress(lane, (100 * lane.completed + value) / lane.current.plan.steps.size());
        });
        if (lane.current.plan.explicitLease) {
            connect(cli, &GitCli::standardOutput, this, [&lane](const QByteArray &bytes) {
                const auto status = lane.pushStatusTail + bytes;
                lane.staleLease |= status.contains("\t[rejected] (stale info)");
                lane.pushStatusTail = status.right(40);
            });
        }
        connect(cli, &GitCli::finished, this, [this, key](GitCli::Outcome outcome, int exitCode) {
            auto &lane = lanes_.at(key);
            if (outcome == GitCli::Outcome::Success) {
                ++lane.completed;
                progress(lane, 100 * lane.completed / lane.current.plan.steps.size());
                if (!lane.cancelling && lane.completed < lane.current.plan.steps.size()) {
                    const auto &job = lane.current;
                    if ((job.plan.remoteName.isEmpty() || matchesHead(job.target, job.plan.expectedHead))
                        && (job.plan.pullTrackingRef.isEmpty() || protectLocalPull(lane))) {
                        startStep(lane);
                        return;
                    }
                    // Fetch completed, but the local update could not be protected.
                    outcome = GitCli::Outcome::Failed;
                }
            }
            auto value = outcome != GitCli::Outcome::Success && outcome != GitCli::Outcome::Cancelled
                ? (lane.affected ? WriteState::PartialFailure : WriteState::Failed)
                : outcome == GitCli::Outcome::Cancelled || lane.completed < lane.current.plan.steps.size()
                    ? WriteState::Cancelled
                : WriteState::Succeeded;
            const auto &job = lane.current;
            if (value == WriteState::PartialFailure && lane.staleLease)
                value = WriteState::StaleLease;
            if (!job.journal.isEmpty() && !GitRecovery(job.target).seal(job.journal) && lane.affected)
                value = WriteState::PartialFailure;
            deliver(job.target, {job.id, value, lane.completed, exitCode, lane.affected, job.journal});
            lane.cli->deleteLater();
            lane.cli = nullptr;
            advance(key);
        });
        state(lane.current.id, WriteState::Running);
        progress(lane, 0);
        startStep(lane);
    }

    static bool protectLocalPull(Lane &lane)
    {
        auto &job = lane.current;
        GitRecovery recovery(job.target);
        const auto lockPath = recovery.lockPath();
        if (lockPath.isEmpty())
            return false;
        auto lock = std::make_unique<QLockFile>(lockPath);
        lock->setStaleLockTime(0);
        if (!lock->tryLock() || !prepareFastForward(job.target, job.plan))
            return false;
        const auto journal = recovery.prepare(job.plan.summary, job.plan.steps[1].scopes, job.plan.recovery);
        if (journal.isEmpty())
            return false;

        auto verified = job.plan;
        if (!matchesHead(job.target, job.plan.expectedHead) || !prepareFastForward(job.target, verified)
            || verified.steps[1].arguments != job.plan.steps[1].arguments
            || verified.recovery.paths != job.plan.recovery.paths) {
            recovery.markUnused(journal);
            return false;
        }
        lane.recoveryLock = std::move(lock);
        job.journal = journal;
        return true;
    }

    void progress(Lane &lane, int value)
    {
        if (value <= lane.progress)
            return;
        lane.progress = value;
        const auto id = lane.current.id;
        QMetaObject::invokeMethod(owner_, [owner = owner_, id, value] { emit owner->progressChanged(id, value); },
                                  Qt::QueuedConnection);
    }

    static void startStep(Lane &lane)
    {
        const auto &step = lane.current.plan.steps.at(lane.completed);
        auto command = boundGitCommand(lane.current.target, lane.current.executable, step.arguments);
        command.input = step.input;
        for (auto it = step.environment.cbegin(); it != step.environment.cend(); ++it)
            command.environment.insert(it.key(), it.value());
        command.network = step.network;
        if (lane.current.plan.explicitLease)
            command.environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
        lane.cli->start(command);
    }

    GitWriteQueue *owner_;
    std::map<QString, Lane> lanes_;
};

GitWriteQueue::GitWriteQueue(QObject *parent) : QObject(parent), worker_(new Worker(this))
{
    worker_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
    thread_.start();
}

GitWriteQueue::~GitWriteQueue()
{
    thread_.quit();
    thread_.wait();
}

quint64 GitWriteQueue::submit(const WriteTarget &target, const QString &executable, const WritePlan &plan)
{
    const auto id = nextId_++;
    QMetaObject::invokeMethod(worker_, [worker = worker_, id, target, executable, plan] {
        worker->submit(id, target, executable, plan);
    }, Qt::QueuedConnection);
    return id;
}

void GitWriteQueue::cancel(quint64 id)
{
    QMetaObject::invokeMethod(worker_, [worker = worker_, id] { worker->cancel(id); }, Qt::QueuedConnection);
}

quint64 GitWriteQueue::undo(const WriteTarget &target, const QString &id, const QByteArray &observedState)
{
    const auto request = nextId_++;
    QMetaObject::invokeMethod(worker_, [worker = worker_, request, target, id, observedState] {
        worker->undo(request, target, id, observedState);
    }, Qt::QueuedConnection);
    return request;
}

void GitWriteQueue::inspect(const WriteTarget &target, const QString &id, quint64 review)
{
    QMetaObject::invokeMethod(worker_, [this, target, id, review] {
        const auto preview = GitRecovery(target).inspect(id);
        QMetaObject::invokeMethod(this, [this, target, preview, review] {
            if (review)
                emit recoveryReviewed(target, preview, review);
            else
                emit recoveryInspected(preview);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void GitWriteQueue::listRecovery(const WriteTarget &target)
{
    QMetaObject::invokeMethod(worker_, [this, target] {
        const auto ids = target.commonDirectory.isEmpty() ? QStringList{} : GitRecovery(target).entries();
        QMetaObject::invokeMethod(this, [this, target, ids] { emit recoveryListed(target, ids); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void GitWriteQueue::catalogRecovery(const WriteTarget &target, quint64 review)
{
    QMetaObject::invokeMethod(worker_, [this, target, review] {
        const auto entries = GitRecovery(target).timeline();
        QMetaObject::invokeMethod(this, [this, target, entries, review] {
            emit recoveryCatalog(target, entries, review);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void GitWriteQueue::pruneRecovery(const WriteTarget &target, quint64 review)
{
    QMetaObject::invokeMethod(worker_, [this, target, review] {
        GitRecovery recovery(target);
        const auto lockPath = recovery.lockPath();
        QLockFile lock(lockPath);
        lock.setStaleLockTime(0);
        const auto removed = !lockPath.isEmpty() && lock.tryLock() ? recovery.prune(QDateTime::currentDateTimeUtc()) : -1;
        QMetaObject::invokeMethod(this, [this, target, removed, review] {
            emit recoveryPruned(target, removed, review);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

} // namespace gitlane
