#include "git_write_queue.h"

#include "git_cli.h"
#include "repository_scope.h"

#include <QDir>
#include <QFileInfo>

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

WritePreview WriteOperation::preview() const
{
    unsigned scopes = 0;
    for (const auto &step : forward.steps)
        scopes |= step.scopes;
    // Recovery is unavailable until GL-012 supplies and verifies recovery state.
    return {summary, scopes, forward.requiresRecovery, false};
}

WritePlan WriteOperation::undo() const
{
    auto plan = recovery;
    plan.requiresRecovery = true;
    return plan;
}

class GitWriteQueue::Worker final : public QObject
{
public:
    explicit Worker(GitWriteQueue *owner) : owner_(owner) {}

    void submit(quint64 id, const WriteTarget &target, const QString &executable, const WritePlan &plan)
    {
        if (plan.requiresRecovery) {
            deliver(target, {id, WriteState::RecoveryRequired});
            return;
        }
        if (target.commonDirectory.isEmpty() || target.gitDirectory.isEmpty() || target.directory.isEmpty()
            || executable.isEmpty() || plan.steps.isEmpty()
            || std::any_of(plan.steps.begin(), plan.steps.end(), [](const WriteStep &step) {
                return step.arguments.isEmpty() || !step.scopes || (step.scopes & ~All);
            })) {
            deliver(target, {id, WriteState::Failed});
            return;
        }

        auto &lane = lanes_[target.commonDirectory];
        lane.waiting.push_back({id, target, executable, plan});
        state(id, WriteState::Queued);
        if (!lane.cli)
            advance(target.commonDirectory);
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
    };

    void state(quint64 id, WriteState value)
    {
        QMetaObject::invokeMethod(owner_, [owner = owner_, id, value] { emit owner->stateChanged(id, value); },
                                  Qt::QueuedConnection);
    }

    void deliver(const WriteTarget &target, const WriteResult &result)
    {
        QMetaObject::invokeMethod(owner_, [owner = owner_, target, result] {
            if (result.affectedScopes)
                emit owner->repositoryChanged(target, result.affectedScopes);
            emit owner->stateChanged(result.id, result.state);
            emit owner->finished(result);
        }, Qt::QueuedConnection);
    }

    void advance(const QString &key)
    {
        auto &lane = lanes_.at(key);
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
        auto *cli = new GitCli(this);
        lane.cli = cli;
        connect(cli, &GitCli::started, this, [&lane] {
            lane.affected |= lane.current.plan.steps.at(lane.completed).scopes;
        });
        connect(cli, &GitCli::progress, this, [this, &lane](int value) {
            progress(lane, (100 * lane.completed + value) / lane.current.plan.steps.size());
        });
        connect(cli, &GitCli::finished, this, [this, key](GitCli::Outcome outcome, int exitCode) {
            auto &lane = lanes_.at(key);
            if (outcome == GitCli::Outcome::Success) {
                ++lane.completed;
                progress(lane, 100 * lane.completed / lane.current.plan.steps.size());
                if (!lane.cancelling && lane.completed < lane.current.plan.steps.size()) {
                    startStep(lane);
                    return;
                }
            }
            const auto value = outcome != GitCli::Outcome::Success && outcome != GitCli::Outcome::Cancelled
                ? (lane.affected ? WriteState::PartialFailure : WriteState::Failed)
                : outcome == GitCli::Outcome::Cancelled || lane.completed < lane.current.plan.steps.size()
                    ? WriteState::Cancelled
                : WriteState::Succeeded;
            deliver(lane.current.target, {lane.current.id, value, lane.completed, exitCode, lane.affected});
            lane.cli->deleteLater();
            lane.cli = nullptr;
            advance(key);
        });
        state(lane.current.id, WriteState::Running);
        progress(lane, 0);
        startStep(lane);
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
        GitCommand command;
        command.executable = lane.current.executable;
        command.workingDirectory = lane.current.target.directory;
        command.arguments = step.arguments;

        // Bind the command to the selected repository, even when GitLane was launched by Git.
        for (const auto *name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE",
                                 "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_PREFIX",
                                 "GIT_NAMESPACE", "GIT_QUARANTINE_PATH", "GIT_CONFIG_COUNT", "GIT_CONFIG_PARAMETERS"})
            command.environment.remove(QString::fromLatin1(name));
        command.environment.insert(QStringLiteral("GIT_DIR"), lane.current.target.gitDirectory);
        command.environment.insert(QStringLiteral("GIT_COMMON_DIR"), lane.current.target.commonDirectory);
        if (!lane.current.target.bare)
            command.environment.insert(QStringLiteral("GIT_WORK_TREE"), lane.current.target.directory);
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

} // namespace gitlane
