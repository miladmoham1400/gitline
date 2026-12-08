#include "app_view_model.h"
#include "repository_health.h"
#include "model_workflows.h"

#include "file_investigation.h"
#include "productivity_settings.h"

#include "commit_details.h"
#include "commit_graph.h"
#include "git_backend_version.h"
#include "git_capabilities.h"
#include "git_settings.h"
#include "git_remote.h"
#include "private_log.h"
#include "repo_settings.h"
#include "working_status.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimer>
#include <QUrl>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QMetaObject>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QVariantMap>

#include <algorithm>
#include <unordered_map>
#include <utility>

namespace gitlane {
namespace {

QString localRepositoryPath(const QString &input)
{
    if (input.trimmed().isEmpty() || input.contains(QChar::Null))
        return {};
    auto path = input;
    if (!QFileInfo::exists(path))
        path = path.trimmed();
    if (path.startsWith("file:", Qt::CaseInsensitive)) {
        const QUrl url(path, QUrl::StrictMode);
        if (!url.isValid() || !url.isLocalFile() || url.hasQuery() || url.hasFragment())
            return {};
        path = url.toLocalFile();
    } else if (path == "~" || path.startsWith("~/")) {
        path.replace(0, 1, QDir::homePath());
    }
    return path.isEmpty() ? QString{} : QDir::cleanPath(QDir(path).absolutePath());
}

auto findSession(std::vector<RepoSession> &sessions, int id)
{
    return std::find_if(sessions.begin(), sessions.end(), [id](const RepoSession &session) {
        return session.id == id;
    });
}

QString pathFromSnapshot(const RepoSession &session)
{
    return session.snapshot
        ? QDir::cleanPath(QString::fromUtf8(session.snapshot->directory.c_str()))
        : session.requestedPath;
}

// Each request returns at most one page. No subprocess keeps accumulating rows
// or memory while a tab sits idle.
class IndexedGraphOrder
{
public:
    IndexedGraphOrder(const core::RepositorySnapshot &snapshot, QString executable)
        : executable_(std::move(executable)), gitDirectory_(QString::fromStdString(snapshot.gitDirectory))
    {
        QSet<QByteArray> tips;
        tips.insert(QByteArray::fromStdString(snapshot.head.id));
        for (const auto &ref : snapshot.refs)
            tips.insert(QByteArray::fromStdString(ref.id));
        tips.remove(QByteArray{});
        auto sorted = tips.values();
        std::sort(sorted.begin(), sorted.end());
        for (const auto &tip : sorted)
            input_ += tip + '\n';
    }

    int next(std::string &id)
    {
        if (cursor_ == rows_.size()) {
            if (finished_ || input_.isEmpty())
                return 0;
            if (!loadPage())
                return -1;
        }
        if (rows_.isEmpty())
            return 0;
        id = rows_.at(cursor_++).toStdString();
        return 1;
    }

private:
    bool loadPage()
    {
        QProcess git;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("GIT_NO_LAZY_FETCH"), QStringLiteral("1"));
        environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
        git.setProcessEnvironment(environment);
        git.setStandardErrorFile(QProcess::nullDevice());
        git.start(executable_, {QStringLiteral("--no-replace-objects"),
                               QStringLiteral("--git-dir=%1").arg(gitDirectory_),
                               QStringLiteral("-c"), QStringLiteral("protocol.allow=never"),
                               QStringLiteral("-c"), QStringLiteral("core.commitGraph=true"),
                               QStringLiteral("rev-list"), QStringLiteral("--date-order"),
                               QStringLiteral("--max-count=%1").arg(core::graphPageSize),
                               QStringLiteral("--skip=%1").arg(offset_), QStringLiteral("--stdin")});
        if (!git.waitForStarted(1000))
            return false;
        git.write(input_);
        git.closeWriteChannel();
        if (!git.waitForFinished(15000)) {
            git.kill();
            git.waitForFinished(1000);
            return false;
        }
        if (git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0)
            return false;
        rows_ = git.readAllStandardOutput().split('\n');
        if (!rows_.isEmpty() && rows_.last().isEmpty())
            rows_.removeLast();
        cursor_ = 0;
        offset_ += rows_.size();
        finished_ = static_cast<std::size_t>(rows_.size()) < core::graphPageSize;
        return true;
    }

    QString executable_;
    QString gitDirectory_;
    QByteArray input_;
    QList<QByteArray> rows_;
    int cursor_ = 0;
    qulonglong offset_ = 0;
    bool finished_ = false;
};

core::GraphWalk::NextCommit indexedGraphOrder(const core::RepositorySnapshot &snapshot,
                                             const QString &override)
{
    const QDir common(QString::fromStdString(snapshot.commonDirectory));
    if (common.exists(QStringLiteral("shallow")) || common.exists(QStringLiteral("info/grafts")))
        return {};
    const QDir objects(common.filePath(QStringLiteral("objects/info")));
    if (!objects.exists(QStringLiteral("commit-graph")) &&
        !objects.exists(QStringLiteral("commit-graphs/commit-graph-chain")))
        return {};
    const auto executable = override.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("git")) : override;
    if (executable.isEmpty())
        return {};
    auto order = std::make_shared<IndexedGraphOrder>(snapshot, executable);
    return [order](std::string &id) { return order->next(id); };
}

} // namespace

class RepositoryWorker : public QObject
{
public:
    std::unordered_map<int, std::unique_ptr<core::GraphWalk>> walks;
    std::unique_ptr<core::GraphWalk> search;
};

AppViewModel::AppViewModel(QObject *parent) : QObject(parent), worker_(new RepositoryWorker),
      refresh_([this](int id, const RefreshResult &result) { applyRefresh(id, result); }), diff_(worker_)
{
    connect(this, &AppViewModel::startupChanged, this, [this] {
        const auto *session = activeSession();
        if (modelWorkflowTab_ && modelWorkflowTab_ != activeId_)
            cancelModelWorkflow();
        modelConnectivity_.setRepository(activeId_, session ? session->writeTarget.commonDirectory : QString{});
    });
    connect(&hosting_, &HostingViewModel::cloneRequested, this, &AppViewModel::cloneRepository);
    connect(&gitLabHosting_, &HostingViewModel::cloneRequested, this, &AppViewModel::cloneRepository);
    connect(&refresh_, &RepositoryRefresh::applied, this, &AppViewModel::refreshMeasured);
    connect(&writes_, &GitWriteQueue::stateChanged, this, &AppViewModel::writeStateChanged);
    connect(&writes_, &GitWriteQueue::progressChanged, this, &AppViewModel::writeProgressChanged);
    const auto recoverySession = [this](const WriteTarget &target) {
        return std::find_if(sessions_.begin(), sessions_.end(), [&](const RepoSession &session) {
            return session.writeTarget.gitDirectory == target.gitDirectory;
        });
    };
    connect(&writes_, &GitWriteQueue::recoveryCatalog, this,
        [this, recoverySession](const WriteTarget &target, const QVector<RecoveryPreview> &entries, quint64 review) {
            const auto session = recoverySession(target);
            if (session == sessions_.end() || session->recoveryListing != review)
                return;
            session->recoveryListing = 0;
            session->recoveryRows.clear();
            QSet<QString> available;
            for (const auto &entry : entries) {
                session->recoveryRows << QVariantMap{{"id", entry.id}, {"summary", entry.summary},
                    {"phase", entry.phase}, {"utc", entry.utc}, {"ref", entry.ref},
                    {"before", entry.before}, {"after", entry.after}};
                if (entry.phase == "completed" || entry.phase == "prepared" || entry.phase == "restoring")
                    available.insert(entry.id);
            }
            if (session->recoveryReview.phase == "reflog" &&
                std::none_of(entries.begin(), entries.end(), [&](const RecoveryPreview &entry) {
                    return entry.id == session->recoveryReview.id;
                }))
                session->recoveryReview = {};
            if (!available.contains(session->lastRefChange)) session->lastRefChange.clear();
            if (!available.contains(session->lastDiscard)) session->lastDiscard.clear();
            session->historyJournals.erase(std::remove_if(session->historyJournals.begin(), session->historyJournals.end(),
                [&](const QString &id) { return !available.contains(id); }), session->historyJournals.end());
            if (session->id == activeId_) {
                emit recoveryChanged();
                emit workingStatusChanged();
            }
        });
    connect(&writes_, &GitWriteQueue::recoveryReviewed, this,
        [this, recoverySession](const WriteTarget &target, const RecoveryPreview &preview, quint64 review) {
            const auto session = recoverySession(target);
            if (session == sessions_.end() || session->recoveryInspection != review)
                return;
            session->recoveryInspection = 0;
            session->recoveryReview = preview;
            if (preview.id.isEmpty())
                session->recoveryFeedback = tr("This entry is no longer available.");
            if (session->id == activeId_)
                emit recoveryChanged();
        });
    connect(&writes_, &GitWriteQueue::recoveryPruned, this,
        [this, recoverySession](const WriteTarget &target, int removed, quint64 review) {
            const auto session = recoverySession(target);
            if (session == sessions_.end() || session->recoveryPruning != review)
                return;
            session->recoveryPruning = 0;
            session->recoveryFeedback = removed < 0 ? tr("Cleanup could not finish. Refresh the journal and try again.")
                : removed == 0 ? tr("No expired entries to remove.")
                : tr("Removed %n expired recovery entry(s).", nullptr, removed);
            session->recoveryListing = nextRecoveryRequest_++;
            writes_.catalogRecovery(session->writeTarget, session->recoveryListing);
            if (session->id == activeId_)
                emit recoveryChanged();
        });
    connect(this, &AppViewModel::startupChanged, this, &AppViewModel::commandsChanged);
    connect(this, &AppViewModel::workingStatusChanged, this, &AppViewModel::commandsChanged);
    connect(this, &AppViewModel::graphChanged, this, &AppViewModel::commandsChanged);
    connect(this, &AppViewModel::detailsChanged, this, &AppViewModel::commandsChanged);
    connect(this, &AppViewModel::productivityChanged, this, &AppViewModel::commandsChanged);
    connect(&diff_, &DiffModel::changed, this, &AppViewModel::commandsChanged);
    connect(&writes_, &GitWriteQueue::recoveryInspected, this, &AppViewModel::recoveryInspected);
    connect(&writes_, &GitWriteQueue::recoveryListed, this, &AppViewModel::recoveryListed);
    connect(&writes_, &GitWriteQueue::finished, this, &AppViewModel::writeFinished);
    connect(this, &AppViewModel::startupChanged, this, &AppViewModel::remoteChanged);
    connect(this, &AppViewModel::workingStatusChanged, this, &AppViewModel::remoteChanged);
    connect(&writes_, &GitWriteQueue::progressChanged, this, [this](quint64 id, int percent) {
        if (id == remoteJob_) {
            remoteProgress_ = percent;
            emit remoteChanged();
        }
    });
    connect(&writes_, &GitWriteQueue::finished, this, &AppViewModel::applyChangesWriteResult);
    connect(&writes_, &GitWriteQueue::finished, this, &AppViewModel::applyRemoteResult);
    connect(&writes_, &GitWriteQueue::finished, this, [this](const WriteResult &result) {
        auto session = std::find_if(sessions_.begin(), sessions_.end(), [&](const RepoSession &entry) {
            return entry.maintenanceJob == result.id;
        });
        if (session == sessions_.end())
            return;
        session->maintenanceJob = 0;
        session->maintenance = {
            {"state", result.state == WriteState::Succeeded ? "succeeded"
                : result.state == WriteState::Cancelled ? "cancelled"
                : result.state == WriteState::HistoryPreflight ? "stale"
                : result.state == WriteState::RecoveryRequired ? "recovery"
                : result.state == WriteState::PartialFailure ? "partial" : "failed"},
            {"backup", result.maintenanceBackup}
        };
        if (session->id == activeId_)
            emit repositoryHealthChanged();
    });
    connect(&writes_, &GitWriteQueue::repositoryChanged, this, [this](const WriteTarget &target, unsigned scopes) {
        for (const auto &session : sessions_)
            if (const auto affected = target.affectedScopes(session.writeTarget, scopes))
                refresh_.gitWriteCompleted(session.id, affected);
    });
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    workerThread_.start();
}

AppViewModel::~AppViewModel()
{
    for (const auto &session : sessions_)
        if (session.healthCancellation)
            session.healthCancellation->store(true, std::memory_order_relaxed);
    workerThread_.requestInterruption();
    // Drain queued preference writes. Interrupted workers skip unopened repositories.
    QMetaObject::invokeMethod(worker_, [] {}, Qt::BlockingQueuedConnection);
    workerThread_.quit();
    workerThread_.wait();
}

QString AppViewModel::backendVersion() const
{
    const auto version = core::gitBackendVersion();
    return QStringLiteral("%1.%2.%3").arg(version.major).arg(version.minor).arg(version.patch);
}

void AppViewModel::initialize(const QStringList &repositoryPaths, const QString &gitOverride)
{
    QMetaObject::invokeMethod(worker_, [this] {
        const auto data = readJsonSettings({}).value("productivity").toObject();
        QMetaObject::invokeMethod(this, [this, data] {
            productivity_ = data;
            emit productivityChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    graphGitExecutable_ = gitOverride.isEmpty() ? configuredGitExecutable() : gitOverride;
    for (const auto &path : repositoryPaths)
        openRepository(path);

    QMetaObject::invokeMethod(worker_, [this, gitOverride] {
        if (QThread::currentThread()->isInterruptionRequested())
            return;
        auto *probe = new GitProbe(worker_);
        connect(probe, &GitProbe::detected, probe, [this, probe](const GitCapabilities &capabilities) {
            const bool available = capabilities.cliAvailable;
            QMetaObject::invokeMethod(this, [this, available, capabilities] {
                gitAvailable_ = available;
                writeGitExecutable_ = available ? capabilities.executable : QString{};
                gitWorktrees_ = capabilities.worktree;
                gitSparseCheckout_ = capabilities.sparseCheckout;
                gitLfs_ = capabilities.lfs;
                for (const auto &session : sessions_)
                    if (session.snapshot)
                        loadRepositoryTools(session.id);
                emit repositoryToolsChanged();
                emit workingStatusChanged();
                gitProbeDone_ = true;
                emit startupChanged();
            }, Qt::QueuedConnection);
            probe->deleteLater();
        });
        probe->start(gitOverride.isEmpty() ? configuredGitExecutable() : gitOverride);
    }, Qt::QueuedConnection);
}

void AppViewModel::browseRepositoryFolders(const QString &path)
{
    const auto request = ++repositoryFolderRequest_;
    const auto start = path.isEmpty() ? QDir::homePath() : path;
    repositoryFolders_ = {{"path", start}, {"loading", true}};
    emit repositoryFoldersChanged();
    QMetaObject::invokeMethod(worker_, [this, request, start] {
        const auto absolute = localRepositoryPath(start);
        const QFileInfo info(absolute);
        QVariantMap folders{{"path", absolute.isEmpty() ? start : absolute}};
        if (absolute.isEmpty() || !info.isDir() || !info.isReadable()) {
            folders["error"] = tr("This folder is unavailable. Enter another path.");
        } else {
            const QDir directory(absolute);
            auto parent = directory;
            const auto filters = QDir::Dirs | QDir::Drives | QDir::NoDotAndDotDot;
            QVariantList rows;
            const auto entries = directory.entryInfoList(filters, QDir::Name | QDir::IgnoreCase);
            for (const auto &entry : entries)
                rows.append(QVariantMap{{"name", entry.fileName()}, {"path", entry.absoluteFilePath()}});
            folders["entries"] = rows;
            if (parent.cdUp())
                folders["parent"] = parent.absolutePath();
        }
        QMetaObject::invokeMethod(this, [this, request, folders] {
            if (request != repositoryFolderRequest_)
                return;
            repositoryFolders_ = folders;
            emit repositoryFoldersChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::openRepository(const QString &path)
{
    const auto absolute = localRepositoryPath(path);
    if (absolute.isEmpty())
        return;
    const auto existing = std::find_if(sessions_.begin(), sessions_.end(), [&](const RepoSession &session) {
        return session.requestedPath == absolute || pathFromSnapshot(session) == absolute;
    });
    if (existing != sessions_.end()) {
        const int id = existing->id;
        if (existing->loading || existing->snapshot) {
            activateRepository(id);
            return;
        }
        closeRepository(id);
    }

    const int id = nextId_++;
    RepoSession session;
    session.id = id;
    session.requestedPath = absolute;
    sessions_.push_back(std::move(session));
    activeId_ = id;
    emit conflictChanged();
    emit productivityChanged();
    emit fileInvestigationChanged();
    emit repositoryToolsChanged();
    emit repositoryHealthChanged();
    emit rebaseChanged();
    emit rebasePredictionChanged();
    emit splitChanged();
    emit recoveryChanged();
    emit patchChanged();
    emit commitDraftChanged();
    emit workingStatusChanged();
    clearSearch();
    diff_.clear();
    emit tabsChanged();
    emit startupChanged();
    refreshGraphModel();
    refreshCommitDetails();
    emit graphChanged();

    QMetaObject::invokeMethod(worker_, [this, id, absolute] {
        if (QThread::currentThread()->isInterruptionRequested())
            return;
        auto snapshot = core::readRepository(absolute.toUtf8().toStdString());
        QString settingsKey;
        WriteTarget writeTarget;
        bool sidebarVisible = true;
        QStringList pinned, hidden;
        QJsonObject productivity;
        if (snapshot) {
            const QFileInfo directory(QString::fromUtf8(snapshot->directory.c_str()));
            settingsKey = directory.canonicalFilePath();
            if (settingsKey.isEmpty())
                settingsKey = directory.absoluteFilePath();
            sidebarVisible = repositorySidebarVisible(settingsKey);
            productivity = readJsonSettings(settingsKey).value("productivity").toObject();
            pinned = repositoryRefPreference(settingsKey, "pinnedRefs");
            hidden = repositoryRefPreference(settingsKey, "hiddenRefs");
            writeTarget = WriteTarget::fromPaths(QString::fromUtf8(snapshot->directory.c_str()),
                                                 QString::fromUtf8(snapshot->gitDirectory.c_str()),
                                                 QString::fromUtf8(snapshot->commonDirectory.c_str()), snapshot->bare);
        } else {
            logGitEvent(GitLogEvent::RepositoryUnavailable);
        }
        QMetaObject::invokeMethod(this, [this, id, snapshot = std::move(snapshot), settingsKey, sidebarVisible, writeTarget, pinned, hidden, productivity] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end())
                return;
            const auto priorPath = pathFromSnapshot(*session);
            session->snapshot = snapshot;
            session->loading = false;
            session->settingsKey = settingsKey;
            session->productivity = productivity;
            if (id == activeId_) emit productivityChanged();
            session->writeTarget = writeTarget;
            session->sidebarVisible = sidebarVisible;
            session->pinnedRefs = pinned;
            session->hiddenRefs = hidden;
            if (priorPath != pathFromSnapshot(*session))
                emit tabsChanged();
            emit startupChanged();
            if (snapshot) {
                requestGraphPage(id);
                refresh_.add(id, snapshot);
                if (gitProbeDone_)
                    loadRepositoryTools(id);
            }
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::activateRepository(int id)
{
    if (id == activeId_ || findSession(sessions_, id) == sessions_.end())
        return;
    activeId_ = id;
    emit conflictChanged();
    emit productivityChanged();
    emit fileInvestigationChanged();
    emit repositoryToolsChanged();
    emit repositoryHealthChanged();
    emit rebaseChanged();
    emit rebasePredictionChanged();
    emit splitChanged();
    emit recoveryChanged();
    emit patchChanged();
    emit commitDraftChanged();
    emit workingStatusChanged();
    clearSearch();
    diff_.clear();
    emit startupChanged();
    refreshGraphModel();
    refreshCommitDetails();
    emit graphChanged();
    prefetchActiveGraph();
}

void AppViewModel::closeRepository(int id)
{
    const auto session = findSession(sessions_, id);
    if (session == sessions_.end())
        return;

    refresh_.remove(id);
    if (session->healthCancellation)
        session->healthCancellation->store(true, std::memory_order_relaxed);
    ++*session->detailGeneration;
    const auto next = sessions_.erase(session);
    const bool active = id == activeId_;
    if (active)
        activeId_ = next != sessions_.end() ? next->id : sessions_.empty() ? 0 : sessions_.back().id;
    QMetaObject::invokeMethod(worker_, [worker = worker_, id] {
        worker->walks.erase(id);
    }, Qt::QueuedConnection);
    emit tabsChanged();
    emit startupChanged();
    if (active) {
        emit conflictChanged();
        emit productivityChanged();
        emit fileInvestigationChanged();
        emit repositoryToolsChanged();
        emit repositoryHealthChanged();
        emit rebaseChanged();
        emit rebasePredictionChanged();
        emit splitChanged();
        emit recoveryChanged();
        emit patchChanged();
        emit commitDraftChanged();
        emit workingStatusChanged();
        clearSearch();
        diff_.clear();
        refreshGraphModel();
        refreshCommitDetails();
        emit graphChanged();
        prefetchActiveGraph();
    }
}

namespace {

QVariantList fileRows(const RepoSession *session, bool staged)
{
    QVariantList rows;
    if (!session || !session->snapshot || !session->snapshot->status)
        return rows;
    for (const auto &[file, status] : session->snapshot->status->files) {
        const auto flags = staged ? status.staged : status.unstaged;
        if (!flags)
            continue;
        const char *label = flags & core::Conflicted ? "!" : flags & core::Deleted ? "D"
            : flags & core::Added ? "A" : flags & core::Renamed ? "R" : flags & core::TypeChanged ? "T" : "M";
        rows.push_back(QVariantMap{{QStringLiteral("path"), QString::fromUtf8(file.c_str())},
                                   {QStringLiteral("kind"), QString::fromLatin1(label)}});
    }
    return rows;
}

bool sameRef(const core::RepositoryRef &a, const core::RepositoryRef &b)
{
    return a.id == b.id && a.directId == b.directId && a.name == b.name && a.kind == b.kind;
}

} // namespace

QVariantList AppViewModel::stagedFiles() const { return fileRows(activeSession(), true); }
QVariantList AppViewModel::unstagedFiles() const { return fileRows(activeSession(), false); }

QString AppViewModel::workingStatusState() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return QStringLiteral("unavailable");
    if (session->statusFailed)
        return QStringLiteral("error");
    if (session->snapshot->bare)
        return QStringLiteral("bare");
    return session->snapshot->status ? QStringLiteral("ready") : QStringLiteral("loading");
}

namespace {
constexpr int messageLimit = 64 * 1024;

ExpectedWriteHead expectedHead(const core::RepositorySnapshot &snapshot)
{
    return {QString::fromStdString(snapshot.head.id), QString::fromStdString(snapshot.head.name)};
}
} // namespace

bool AppViewModel::changesWritable() const
{
    return gitAvailable_ && workingStatusState() == QStringLiteral("ready") && !changesBusy();
}

bool AppViewModel::changesBusy() const
{
    const auto *session = activeSession();
    return session && (session->changesWrite || session->awaitingWriteRefresh);
}

bool AppViewModel::amendAvailable() const
{
    const auto *session = activeSession();
    return session && session->snapshot && !session->snapshot->head.id.empty()
        && session->snapshot->operation == core::RepositoryOperation::None;
}

bool AppViewModel::amending() const
{
    const auto *session = activeSession();
    return session && session->amendCommit;
}

QString AppViewModel::commitDraft() const
{
    const auto *session = activeSession();
    return session ? session->amendCommit ? session->amendDraft : session->draft : QString{};
}

QString AppViewModel::writeFeedback() const
{
    const auto *session = activeSession();
    return session ? session->writeFeedback : QString{};
}

bool AppViewModel::writeError() const
{
    const auto *session = activeSession();
    return session && session->writeError;
}

void AppViewModel::prepareCommitDraft()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !session->snapshot || session->snapshot->bare)
        return;
    const bool amend = session->amendCommit;
    if (amend ? session->amendInitialized : session->draftInitialized)
        return;
    const auto directory = session->snapshot->directory;
    const auto head = session->snapshot->head.id;
    const auto id = session->id;
    QMetaObject::invokeMethod(worker_, [this, directory, head, amend, id] {
        QByteArray bytes;
        if (amend) {
            const auto message = core::readCommitMessage(directory, head);
            if (message.size() <= messageLimit)
                bytes = QByteArray::fromStdString(message);
        } else {
            const auto path = QString::fromStdString(core::readCommitTemplatePath(directory));
            QFile file(QDir(QString::fromStdString(directory)).filePath(path));
            if (!path.isEmpty() && file.open(QIODevice::ReadOnly) && file.size() <= messageLimit)
                bytes = file.read(messageLimit + 1);
        }
        if (bytes.size() > messageLimit || bytes.contains('\0'))
            bytes.clear();
        QMetaObject::invokeMethod(this, [this, id, amend, head, bytes] {
            auto current = findSession(sessions_, id);
            if (current == sessions_.end() || (amend && current->snapshot->head.id != head))
                return;
            auto &initialized = amend ? current->amendInitialized : current->draftInitialized;
            if (initialized)
                return;
            initialized = true;
            (amend ? current->amendDraft : current->draft) = QString::fromUtf8(bytes);
            if (id == activeId_ && current->amendCommit == amend)
                emit commitDraftChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::setCommitDraft(const QString &message)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end())
        return;
    auto &draft = session->amendCommit ? session->amendDraft : session->draft;
    if (draft == message)
        return;
    draft = message;
    (session->amendCommit ? session->amendInitialized : session->draftInitialized) = true;
    emit commitDraftChanged();
}

void AppViewModel::setAmending(bool enabled)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || changesBusy() || (enabled && !amendAvailable()))
        return;
    session->amendCommit = enabled;
    emit commitDraftChanged();
    emit workingStatusChanged();
    prepareCommitDraft();
}

void AppViewModel::stagePath(const QString &path) { changePath(path, true); }
void AppViewModel::unstagePath(const QString &path) { changePath(path, false); }

void AppViewModel::changePath(const QString &path, bool stage)
{
    if (!changesWritable() || path.contains(QChar::Null))
        return;
    const auto &snapshot = *activeSession()->snapshot;
    const auto &files = snapshot.status->files;
    const auto item = files.find(path.toUtf8().toStdString());
    if (item == files.end() || !(stage ? item->second.unstaged : item->second.staged))
        return;

    QStringList args{"--literal-pathspecs"};
    if (stage)
        args << "add" << "--" << path;
    else if (snapshot.head.state == core::HeadState::Unborn)
        args << "rm" << "--cached" << "--force" << "--ignore-unmatch" << "--" << path;
    else
        args << "restore" << "--staged" << "--" << path;
    submitChangesPlan({{{args, Index}}, true, {}, stage ? tr("Stage file") : tr("Unstage file"),
                       expectedHead(snapshot)}, false);
}

void AppViewModel::submitCommit()
{
    if (!changesWritable() || (amending() && !amendAvailable()))
        return;
    const auto &snapshot = *activeSession()->snapshot;
    if (snapshot.operation != core::RepositoryOperation::None || (!amending() && stagedFiles().isEmpty()))
        return;
    const auto message = commitDraft().toUtf8();
    if (message.trimmed().isEmpty() || message.size() > messageLimit || message.contains('\0')) {
        auto session = findSession(sessions_, activeId_);
        session->writeFeedback = tr("Enter a commit message of up to 64 KiB.");
        session->writeError = true;
        emit workingStatusChanged();
        return;
    }

    QStringList args{"commit", "--file=-", "--cleanup=strip"};
    if (amending())
        args << "--amend";
    const auto head = expectedHead(snapshot);
    RecoverySpec recovery;
    if (!head.branch.isEmpty())
        recovery.refs << "refs/heads/" + head.branch;
    const unsigned scopes = Head | Index | (recovery.refs.isEmpty() ? 0u : Refs);
    submitChangesPlan({{{args, scopes, message}}, true, recovery,
                       amending() ? tr("Amend commit") : tr("Create commit"), head}, true);
}

QVariantMap AppViewModel::patchDetails() const
{
    const auto *session = activeSession();
    if (!session || session->patchPath.isEmpty())
        return {};
    QString state = QStringLiteral("loading");
    QVariantList lines;
    if (session->patch) {
        switch (session->patch->state) {
        case PatchPreview::State::Text: state = QStringLiteral("text"); break;
        case PatchPreview::State::WholeFileOnly: state = QStringLiteral("whole"); break;
        case PatchPreview::State::Binary: state = QStringLiteral("binary"); break;
        case PatchPreview::State::Large: state = QStringLiteral("large"); break;
        case PatchPreview::State::Unavailable: state = QStringLiteral("unavailable"); break;
        }
        lines = session->patch->display();
    }
    return {{"path", session->patchPath}, {"staged", session->patchStaged},
            {"action", session->patchAction}, {"state", state}, {"lines", lines}, {"error", session->patchError}};
}

void AppViewModel::reviewPatch(const QString &path, bool staged, bool discard)
{
    if (!changesWritable() || (staged && discard))
        return;
    auto session = findSession(sessions_, activeId_);
    const auto &files = session->snapshot->status->files;
    const auto item = files.find(path.toUtf8().toStdString());
    if (item == files.end() || !(staged ? item->second.staged : item->second.unstaged))
        return;
    const auto action = discard ? PatchAction::Discard : staged ? PatchAction::Unstage : PatchAction::Stage;
    const auto source = PatchSource{path, action, !staged && bool(item->second.unstaged & core::Added)};
    const auto generation = ++session->patchRevision;
    const auto id = session->id;
    const auto target = session->writeTarget;
    const auto executable = writeGitExecutable_;
    session->patchPath = path;
    session->patchError.clear();
    session->patchStaged = staged;
    session->patchAction = int(action);
    session->patch.reset();
    emit patchChanged();
    QMetaObject::invokeMethod(worker_, [this, target, executable, source, generation, id] {
        auto result = std::make_shared<const PatchPreview>(readPatch(target, executable, source));
        QMetaObject::invokeMethod(this, [this, result, generation, id] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->patchRevision != generation)
                return;
            session->patch = result;
            if (activeId_ == id)
                emit patchChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::closePatch()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end())
        return;
    ++session->patchRevision;
    session->patchPath.clear();
    session->patch.reset();
    emit patchChanged();
}

void AppViewModel::applyPatch(int level, int hunk, const QVariantList &lines)
{
    if (!changesWritable() || level < int(PatchLevel::File) || level > int(PatchLevel::Lines))
        return;
    auto session = findSession(sessions_, activeId_);
    if (!session->patch)
        return;
    auto plan = patchPlan(*session->patch, static_cast<PatchLevel>(level), hunk, lines);
    if (plan.steps.isEmpty()) {
        session->patchError = tr("This selection cannot form a safe patch. Select the complete replacement or hunk.");
        emit patchChanged();
        return;
    }
    const bool discard = session->patch->guard.source.action == PatchAction::Discard;
    plan.expectedHead = expectedHead(*session->snapshot);
    closePatch();
    submitChangesPlan(std::move(plan), false, discard);
}

bool AppViewModel::discardCanUndo() const
{
    const auto *session = activeSession();
    return session && !session->lastDiscard.isEmpty();
}

void AppViewModel::undoDiscard()
{
    if (!changesWritable() || !discardCanUndo())
        return;
    auto session = findSession(sessions_, activeId_);
    session->writingCommit = false;
    session->writingDiscard = false;
    session->writingPatch = false;
    session->undoingDiscard = true;
    session->writeError = false;
    session->writeFeedback = tr("Undoing discard…");
    session->changesWrite = undoWrite(session->id, session->lastDiscard);
    emit workingStatusChanged();
}

QVariantMap AppViewModel::remoteInfo() const
{
    const auto *session = activeSession();
    QStringList names;
    QString branch, localHead, upstreamRemote, upstreamBranch;
    if (session && session->snapshot) {
        for (const auto &remote : session->snapshot->remotes)
            names << QString::fromStdString(remote);
        const auto &head = session->snapshot->head;
        if (head.state == core::HeadState::Branch)
            branch = QString::fromStdString(head.name);
        localHead = QString::fromStdString(head.id);
        upstreamRemote = QString::fromStdString(head.upstreamRemote);
        upstreamBranch = QString::fromStdString(head.upstreamBranch);
        if (!upstreamRemote.isEmpty() && names.removeAll(upstreamRemote))
            names.prepend(upstreamRemote);
    }
    return {{"names", names}, {"branch", branch}, {"head", localHead},
            {"upstreamRemote", upstreamRemote}, {"upstreamBranch", upstreamBranch}, {"git", gitAvailable_}, {"writable", changesWritable()},
            {"busy", remoteJob_ != 0}, {"progress", remoteProgress_}, {"feedback", remoteFeedback_},
            {"error", remoteError_}};
}

QString AppViewModel::remoteLease(const QString &remote, const QString &branch) const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return {};
    const auto name = (remote + '/' + branch).toUtf8().toStdString();
    for (const auto &ref : session->snapshot->refs)
        if (ref.kind == core::RefKind::Remote && ref.name == name)
            return QString::fromStdString(ref.id);
    return {};
}

void AppViewModel::cloneRepository(const QString &source, const QString &destination)
{
    if (!gitAvailable_ || remoteJob_)
        return;
    const auto path = QDir::cleanPath(QDir(destination.trimmed()).absolutePath());
    const auto plan = clonePlan(source.trimmed(), path);
    if (destination.trimmed().isEmpty() || destination.contains(QChar::Null) || plan.steps.isEmpty()) {
        remoteError_ = true;
        remoteFeedback_ = tr("Enter a repository URL without credentials and a new destination folder.");
        emit remoteChanged();
        return;
    }
    const auto parent = QFileInfo(path).absolutePath();
    remoteCloneDestination_ = path;
    remoteProgress_ = -1;
    remoteError_ = false;
    remoteFeedback_ = tr("Cloning repository…");
    remoteJob_ = writes_.submit({parent, {}, "clone:" + path, false, true}, writeGitExecutable_, plan);
    emit remoteChanged();
}

void AppViewModel::runRemote(const QString &action, const QString &remote, const QString &branch, const QString &lease)
{
    if (!changesWritable() || remoteJob_)
        return;
    auto session = findSession(sessions_, activeId_);
    const auto &names = session->snapshot->remotes;
    if (std::find(names.begin(), names.end(), remote.toUtf8().toStdString()) == names.end())
        return;
    const auto kind = action == "fetch" ? RemoteAction::Fetch : action == "pull" ? RemoteAction::Pull
        : action == "push" ? RemoteAction::Push : RemoteAction::ForcePush;
    if (kind == RemoteAction::ForcePush && (action != "force" || lease.isEmpty() || lease != remoteLease(remote, branch))) {
        remoteError_ = true;
        remoteFeedback_ = tr("Fetch and review the current remote commit before pushing with a lease.");
        emit remoteChanged();
        return;
    }
    const auto plan = remotePlan(kind, remote, branch, expectedHead(*session->snapshot), lease);
    if (plan.steps.isEmpty()) {
        remoteError_ = true;
        remoteFeedback_ = tr("Choose a valid remote branch and check out a local branch.");
        emit remoteChanged();
        return;
    }
    remoteError_ = false;
    remoteProgress_ = -1;
    remoteFeedback_ = plan.summary + tr("…");
    submitChangesPlan(plan, false);
    remoteJob_ = session->changesWrite;
    emit remoteChanged();
}

void AppViewModel::applyRemoteResult(const WriteResult &result)
{
    if (result.id != remoteJob_)
        return;
    remoteJob_ = 0;
    const bool success = result.state == WriteState::Succeeded;
    remoteError_ = !success;
    remoteProgress_ = success ? 100 : -1;
    remoteFeedback_ = success ? tr("Remote operation completed.")
        : result.state == WriteState::StaleLease ? tr("The remote branch changed. Fetch and review a new lease.")
        : tr("Git could not finish the remote operation. Check credentials, branch state, or whether the remote changed.");
    const auto clone = std::exchange(remoteCloneDestination_, {});
    if (success && !clone.isEmpty())
        openRepository(clone);
    emit remoteChanged();
}

void AppViewModel::toggleHiddenRefs()
{
    auto session = findSession(sessions_, activeId_);
    if (session != sessions_.end()) {
        session->showingHiddenRefs = !session->showingHiddenRefs;
        emit startupChanged();
    }
}

bool AppViewModel::refCanUndo() const
{
    const auto *session = activeSession();
    return session && !session->lastRefChange.isEmpty();
}

void AppViewModel::undoRefChange()
{
    if (!changesWritable() || !refCanUndo())
        return;
    auto session = findSession(sessions_, activeId_);
    session->writingCommit = session->writingPatch = session->writingDiscard = session->undoingDiscard = false;
    session->writingRef = session->undoingRef = true;
    session->writeFeedback = tr("Undoing ref change…");
    session->writeError = false;
    session->changesWrite = undoWrite(session->id, session->lastRefChange);
    emit workingStatusChanged();
}

void AppViewModel::changeRef(const QString &action, const QString &name, const QString &value,
                              const QString &message)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !session->snapshot)
        return;
    const auto &snapshot = *session->snapshot;
    const bool tag = action == "tag" || action == "deleteTag";
    const auto found = std::find_if(snapshot.refs.begin(), snapshot.refs.end(), [&](const core::RepositoryRef &ref) {
        return ref.kind == (tag ? core::RefKind::Tag : core::RefKind::Local)
            && QString::fromStdString(ref.name) == name;
    });
    if (action == "pin" || action == "hide") {
        if (found == snapshot.refs.end())
            return;
        auto &list = action == "pin" ? session->pinnedRefs : session->hiddenRefs;
        if (!list.removeAll(name))
            list << name;
        const auto key = session->settingsKey;
        const QString setting = action == "pin" ? "pinnedRefs" : "hiddenRefs";
        QMetaObject::invokeMethod(worker_, [key, setting, list] {
            saveRepositoryRefPreference(key, setting, list);
        }, Qt::QueuedConnection);
        emit startupChanged();
        return;
    }
    if (!changesWritable())
        return;

    const auto fail = [&] {
        session->writeError = true;
        session->writeFeedback = tr("Choose a valid ref name and an existing commit.");
        emit workingStatusChanged();
    };
    const bool creating = action == "branch" || action == "tag";
    const auto valid = [](const QString &input, bool isTag) {
        return core::validLocalRefName(input.toUtf8().toStdString(), isTag);
    };
    if (!valid(name, tag) || (creating ? found != snapshot.refs.end() : found == snapshot.refs.end())
        || (action == "rename" && (name == value || !valid(value, false)))) {
        fail();
        return;
    }

    const QString full = (tag ? "refs/tags/" : "refs/heads/") + name;
    const bool current = !tag && snapshot.head.name == name.toStdString();
    unsigned scopes = Refs;
    bool protectedWrite = true;
    RecoverySpec recovery{{}, {full}};
    recovery.expectedRefs.insert(full, creating ? QString{} : QString::fromStdString(found->directId));
    QStringList arguments;
    QString description;
    if (creating) {
        const auto oid = session->selectedCommit.isEmpty() ? QString::fromStdString(snapshot.head.id)
                                                           : session->selectedCommit;
        if (oid.isEmpty() || (tag && value == "annotated" && message.trimmed().isEmpty())
            || message.toUtf8().size() > 64 * 1024 || message.contains(QChar::Null)) {
            fail();
            return;
        }
        if (tag) {
            arguments << "tag";
            if (value == "annotated")
                arguments << "--annotate" << "--file=-";
            else
                arguments << "--no-sign";
            description = tr("Create tag");
        } else {
            arguments << "branch" << "--no-track";
            description = tr("Create branch");
        }
        arguments << "--" << name << oid;
    } else if (action == "rename") {
        arguments << "branch" << "--move" << "--" << name << value;
        recovery.refs << "refs/heads/" + value;
        recovery.expectedRefs.insert("refs/heads/" + value, QString{});
        recovery.branchConfig = true;
        if (current)
            scopes |= Head;
        description = tr("Rename branch");
    } else if (action == "deleteBranch" || action == "deleteTag") {
        if (current) {
            session->writeError = true;
            session->writeFeedback = tr("Switch to another branch before deleting this branch.");
            emit workingStatusChanged();
            return;
        }
        arguments << (tag ? "tag" : "branch") << "--delete" << "--" << name;
        recovery.branchConfig = !tag;
        description = tag ? tr("Delete tag") : tr("Delete branch");
    } else if (action == "checkout") {
        if (current)
            return;
        arguments << "switch" << "--no-guess" << "--no-overwrite-ignore" << "--" << name;
        scopes = Head | Index | Worktree;
        protectedWrite = false;
        recovery = {};
        description = tr("Switch branch");
    } else {
        return;
    }
    const auto input = tag && value == "annotated" ? message.toUtf8() : QByteArray{};
    submitChangesPlan({{{arguments, scopes, input}}, protectedWrite, recovery, description, expectedHead(snapshot)}, false);
    session->writingRef = true;
}

QStringList AppViewModel::conflictPaths() const
{
    const auto *session = activeSession();
    QStringList paths;
    if (session && session->snapshot && session->snapshot->status)
        for (const auto &[path, state] : session->snapshot->status->files)
            if ((state.staged | state.unstaged) & core::Conflicted)
                paths << QString::fromUtf8(path.c_str());
    return paths;
}

QVariantMap AppViewModel::conflictDetails() const
{
    const auto *session = activeSession();
    return session && session->conflict ? session->conflict->view() : QVariantMap{};
}

bool AppViewModel::conflictPending() const
{
    const auto *session = activeSession();
    return session && session->conflictPending;
}

QString AppViewModel::conflictOperation() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return {};
    switch (session->snapshot->operation) {
    case core::RepositoryOperation::Merge: return "merge";
    case core::RepositoryOperation::CherryPick: return "cherry-pick";
    case core::RepositoryOperation::Revert: return "revert";
    case core::RepositoryOperation::Rebase: return "rebase";
    default: return {};
    }
}

void AppViewModel::openConflict(const QString &path)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !conflictPaths().contains(path))
        return;
    const auto id = session->id;
    const auto revision = ++session->conflictRequest;
    session->conflictPending = true;
    session->conflict.reset();
    emit conflictChanged();
    QMetaObject::invokeMethod(worker_, [this, id, revision, path, target = session->writeTarget, git = writeGitExecutable_] {
        auto preview = std::make_shared<const ConflictPreview>(readConflict(target, path, git));
        QMetaObject::invokeMethod(this, [this, id, revision, preview] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->conflictRequest != revision)
                return;
            session->conflictPending = false;
            session->conflict = preview;
            if (id == activeId_)
                emit conflictChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

namespace {
std::optional<QByteArray> assembleConflict(const ConflictPreview &preview, const QVariantList &choices)
{
    if (!preview.text || choices.size() != preview.hunks.size())
        return std::nullopt;
    QByteArray bytes;
    for (int i = 0; i < choices.size(); ++i) {
        const auto choice = choices.at(i).toInt();
        const auto &hunk = preview.hunks.at(i);
        if (choice < 1 || choice > 3)
            return std::nullopt;
        bytes += hunk.prefix;
        if (choice & 1)
            bytes += hunk.alternatives[1];
        if (choice & 2)
            bytes += hunk.alternatives[2];
    }
    return bytes + preview.suffix;
}
} // namespace

QString AppViewModel::conflictDraft(const QVariantList &choices) const
{
    const auto *session = activeSession();
    if (!session || !session->conflict)
        return {};
    const auto draft = assembleConflict(*session->conflict, choices);
    return draft ? QString::fromUtf8(*draft) : QString{};
}

void AppViewModel::resolveConflict(int side, const QVariantList &choices, const QString &edited,
                                   bool manual, const QString &destination)
{
    auto session = findSession(sessions_, activeId_);
    if (!changesWritable() || session == sessions_.end() || !session->conflict
        || session->conflict->fingerprint.isEmpty()
        || !conflictPaths().contains(session->conflict->path))
        return;
    const auto &preview = *session->conflict;
    ConflictResolution resolution{preview.path, preview.fingerprint, destination, {}, side};
    if (side == -1) {
        const auto bytes = manual ? std::optional<QByteArray>(edited.toUtf8()) : assembleConflict(preview, choices);
        if (!preview.text || !bytes)
            return;
        resolution.bytes = *bytes;
    } else if (side != 1 && side != 2) {
        return;
    }
    WritePlan plan;
    plan.summary = tr("Stage conflict resolution");
    plan.expectedHead = expectedHead(*session->snapshot);
    plan.conflict = std::move(resolution);
    submitChangesPlan(plan, false);
}

void AppViewModel::finishConflictOperation(bool abort)
{
    auto session = findSession(sessions_, activeId_);
    const auto operation = conflictOperation();
    if (!changesWritable() || operation.isEmpty() || (!abort && !conflictPaths().isEmpty()))
        return;
    WritePlan plan;
    plan.summary = abort ? tr("Abort Git operation") : tr("Continue Git operation");
    plan.expectedHead = expectedHead(*session->snapshot);
    plan.conflictFinish = ConflictFinish{operation, abort};
    submitChangesPlan(plan, false);
}

QVariantMap AppViewModel::historyHead() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return {};
    const auto head = expectedHead(*session->snapshot);
    return {{"id", head.id}, {"branch", head.branch}};
}

bool AppViewModel::historyWritable() const
{
    return changesWritable() && amendAvailable();
}

static QVariantMap predictionDetails(const RebasePrediction &prediction, const QString &order = {})
{
    return {{"state", prediction.state}, {"commit", prediction.commit}, {"paths", prediction.paths}, {"order", order}};
}

QVariantMap AppViewModel::rebasePrediction() const
{
    const auto *session = activeSession();
    return session ? session->rebasePrediction : QVariantMap{};
}

void AppViewModel::previewRebaseOrder(const QStringList &order)
{
    auto session = findSession(sessions_, activeId_);
    if (!historyWritable() || session == sessions_.end() || !session->rebase || session->rebasePending ||
        !session->rebase->error.isEmpty() || order.size() != session->rebase->commits.size())
        return;
    const auto revision = ++session->predictionRequest;
    const auto id = session->id;
    const auto key = order.join(' ');
    const auto preview = session->rebase;
    session->rebasePrediction = {{"state", "pending"}, {"order", key}};
    emit rebasePredictionChanged();
    QMetaObject::invokeMethod(worker_, [this, revision, id, order, key, preview, target = session->writeTarget] {
        const auto result = predictionDetails(predictRebase(target, *preview, order), key);
        QMetaObject::invokeMethod(this, [this, revision, id, result] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->predictionRequest != revision)
                return;
            session->rebasePrediction = result;
            if (activeId_ == id)
                emit rebasePredictionChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

QVariantMap AppViewModel::rebasePreview() const
{
    const auto *session = activeSession();
    if (!session)
        return {};
    if (session->rebasePending)
        return {{"pending", true}};
    if (!session->rebase)
        return {};
    const auto &preview = *session->rebase;
    QVariantList commits;
    QVariantList autosquash;
    bool suggested = false;
    for (const auto &item : suggestAutosquash(preview.commits)) {
        suggested |= item.action != "pick";
        autosquash.append(QVariantMap{{"id", item.id}, {"action", item.action}});
    }
    for (const auto &commit : preview.commits)
        commits << QVariantMap{{"id", commit.id}, {"subject", commit.subject}, {"message", commit.message}};
    const auto prefix = preview.upstream.startsWith("refs/heads/") ? 11 : 13;
    return {{"branch", preview.branch}, {"head", preview.head}, {"upstream", preview.upstream.mid(prefix)},
            {"onto", preview.onto}, {"upstreamRef", preview.upstream}, {"base", preview.base}, {"commits", commits}, {"error", preview.error},
            {"prediction", predictionDetails(preview.prediction)},
            {"autosquash", suggested ? autosquash : QVariantList{}}};
}

void AppViewModel::previewRebase(const QString &upstream)
{
    auto session = findSession(sessions_, activeId_);
    if (!historyWritable() || session == sessions_.end())
        return;
    const auto revision = ++session->rebaseRequest;
    const auto id = session->id;
    session->rebasePending = true;
    session->rebase.reset();
    ++session->predictionRequest;
    session->rebasePrediction.clear();
    emit rebaseChanged();
    emit rebasePredictionChanged();
    QMetaObject::invokeMethod(worker_, [this, revision, id, upstream, target = session->writeTarget] {
        auto preview = std::make_shared<const RebasePreview>(readRebasePreview(target, upstream));
        QMetaObject::invokeMethod(this, [this, revision, id, preview] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->rebaseRequest != revision)
                return;
            session->rebase = preview;
            session->rebasePending = false;
            if (id == activeId_)
                emit rebaseChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

QVariantMap AppViewModel::splitPreview() const
{
    const auto *session = activeSession();
    return session ? session->splitPreview : QVariantMap{};
}

void AppViewModel::previewSplit(const QString &commit)
{
    auto session = findSession(sessions_, activeId_);
    if (!historyWritable() || session == sessions_.end())
        return;
    const auto revision = ++session->splitRequest;
    const auto id = session->id;
    session->splitPreview = {{"pending", true}};
    emit splitChanged();
    QMetaObject::invokeMethod(worker_, [this, revision, id, commit, target = session->writeTarget] {
        const auto preview = readSplitPreview(target, commit);
        QVariantList descendants;
        for (const auto &entry : preview.descendants)
            descendants.append(QVariantMap{{"id", entry.id}, {"subject", entry.subject}});
        const QVariantMap data{{"commit", preview.commit}, {"subject", preview.subject}, {"branch", preview.branch},
            {"head", preview.head}, {"paths", preview.paths}, {"descendants", descendants}, {"error", preview.error}};
        QMetaObject::invokeMethod(this, [this, revision, id, data] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->splitRequest != revision)
                return;
            session->splitPreview = data;
            if (id == activeId_)
                emit splitChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::cancelSplit()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end())
        return;
    ++session->splitRequest;
    session->splitPreview.clear();
    emit splitChanged();
}

void AppViewModel::runSplit(const QStringList &firstPaths, const QString &firstMessage, const QString &secondMessage)
{
    const auto preview = splitPreview();
    if (!historyWritable() || preview.value("pending").toBool() || !preview.value("error").toString().isEmpty() ||
        preview.value("head").toString().isEmpty() || firstPaths.isEmpty() ||
        firstPaths.size() >= preview.value("paths").toStringList().size() ||
        firstMessage.trimmed().isEmpty() || secondMessage.trimmed().isEmpty())
        return;

    WritePlan plan;
    plan.summary = tr("Split commit %1").arg(preview.value("commit").toString().left(10));
    plan.expectedHead = ExpectedWriteHead{preview.value("head").toString(), preview.value("branch").toString()};
    plan.split = SplitRequest{preview.value("commit").toString(), firstPaths, firstMessage, secondMessage};
    cancelSplit();
    submitChangesPlan(plan, false);
}

void AppViewModel::runRebase(bool interactive, const QVariantList &items)
{
    auto session = findSession(sessions_, activeId_);
    if (!historyWritable() || session == sessions_.end() || !session->rebase || !session->rebase->error.isEmpty())
        return;
    const auto &preview = *session->rebase;
    RebaseRequest request{preview.upstream, preview.onto, preview.base, interactive, {}};
    if (interactive) {
        for (const auto &entry : items) {
            const auto row = entry.toMap();
            request.items.append(RebaseItem{row.value("id").toString(), row.value("action").toString(),
                                           row.value("message").toString()});
        }
    }
    WritePlan plan;
    plan.summary = tr("Rebase %1 onto %2").arg(preview.branch, preview.upstream);
    plan.expectedHead = ExpectedWriteHead{preview.head, preview.branch};
    plan.rebase = std::move(request);
    session->rebase.reset();
    ++session->predictionRequest;
    session->rebasePrediction.clear();
    emit rebaseChanged();
    emit rebasePredictionChanged();
    submitChangesPlan(plan, false);
}

QVariantMap AppViewModel::productivityPreferences() const
{
    const auto *session = activeSession();
    const auto overrides = session ? session->productivity : QJsonObject{};
    auto result = effectiveProductivity(productivity_, overrides).toVariantMap();
    result.insert("global", effectiveProductivity(productivity_, {}).toVariantMap());
    result.insert("repositoryAvailable", session && !session->settingsKey.isEmpty());
    result.insert("repositoryTheme", overrides.value("theme").toString());
    result.insert("repositoryPrimary", overrides.value("primaryBranch").toString());
    result.insert("repositoryDevelopment", overrides.value("developmentBranch").toString());
    result.insert("repositoryShortcuts", overrides.value("shortcuts").toObject().toVariantMap());
    result.insert("busy", productivityBusy_);
    result.insert("feedback", productivityFeedback_);
    return result;
}

bool AppViewModel::editProductivity(const QString &scope, const QString &field, const QString &value,
                                    const QString &command)
{
    const bool repoScope = scope == "repository";
    const auto *session = activeSession();
    if (productivityBusy_ || (scope != "global" && !repoScope) || (repoScope && (!session || session->settingsKey.isEmpty())))
        return false;
    auto global = productivity_;
    auto local = session ? session->productivity : QJsonObject{};
    auto profiles = global.value("profiles").toObject();
    const auto profileName = effectiveProductivity(global, {}).value("profile").toString();
    auto profile = profiles.value(profileName).toObject();
    auto &target = repoScope ? local : profile;
    const auto fail = [&](const QString &message) {
        productivityFeedback_ = message;
        emit productivityChanged();
        return false;
    };
    if (field == "createProfile") {
        if (repoScope || !validProfileName(value) || value.compare("Default", Qt::CaseInsensitive) == 0
            || profiles.size() >= 24 || profiles.keys().contains(value, Qt::CaseInsensitive))
            return fail(tr("Enter a unique profile name using up to 40 letters, numbers, spaces, underscores, or hyphens."));
        profiles.insert(value, profile);
        global.insert("profiles", profiles);
        global.insert("activeProfile", value);
    } else if (field == "profile") {
        if ((!repoScope || !value.isEmpty()) && value != "Default" && !profiles.contains(value))
            return fail(tr("Choose an existing profile."));
        if (repoScope) {
            if (value.isEmpty()) local.remove("profile");
            else local.insert("profile", value);
        } else {
            global.insert("activeProfile", value);
        }
    } else if (field == "reset" && repoScope) {
        local = {};
    } else {
        if (field == "theme") {
            if (!validTheme(value) && !(repoScope && value.isEmpty()))
                return fail(tr("Choose an available theme."));
            if (value.isEmpty()) target.remove(field);
            else target.insert(field, value);
        } else if (field == "primaryBranch" || field == "developmentBranch") {
            if (!(repoScope && value.isEmpty()) && !core::validLocalRefName(value.toStdString(), false))
                return fail(tr("Enter a valid local branch name."));
            if (value.isEmpty()) target.remove(field);
            else target.insert(field, value);
        } else if (field == "shortcut" || field == "inheritShortcut") {
            const auto &commands = productivityCommands();
            const auto found = std::find_if(commands.cbegin(), commands.cend(), [&](const ProductivityCommand &entry) {
                return command == QString::fromLatin1(entry.id);
            });
            if (found == commands.cend())
                return false;
            const auto normalized = normalizeShortcut(value);
            if (!value.trimmed().isEmpty() && normalized.isEmpty())
                return fail(tr("Enter a single shortcut with Ctrl, Alt, or Meta, or use a function key."));
            const auto owner = shortcutOwner(effectiveProductivity(global, repoScope ? local : QJsonObject{}), normalized, command);
            if (field == "shortcut" && !owner.isEmpty()) {
                const auto existing = std::find_if(commands.cbegin(), commands.cend(), [&](const ProductivityCommand &entry) {
                    return owner == QString::fromLatin1(entry.id);
                });
                return fail(tr("%1 is already assigned to %2.").arg(normalized,
                    QCoreApplication::translate("Productivity", existing->title)));
            }
            auto shortcuts = target.value("shortcuts").toObject();
            if (field == "inheritShortcut")
                shortcuts.remove(command);
            else
                shortcuts.insert(command, normalized);
            target.insert("shortcuts", shortcuts);
        } else {
            return false;
        }
        if (!repoScope) {
            profiles.insert(profileName, profile);
            global.insert("profiles", profiles);
        }
    }

    const auto id = session ? session->id : 0;
    const auto key = repoScope ? session->settingsKey : QString{};
    const auto data = repoScope ? local : global;
    productivityBusy_ = true;
    productivityFeedback_.clear();
    emit productivityChanged();
    QMetaObject::invokeMethod(worker_, [this, id, key, repoScope, data] {
        const bool saved = updateJsonSetting(key, "productivity", data);
        QMetaObject::invokeMethod(this, [this, id, repoScope, data, saved] {
            productivityBusy_ = false;
            if (saved) {
                if (repoScope) {
                    auto session = findSession(sessions_, id);
                    if (session != sessions_.end())
                        session->productivity = data;
                } else {
                    productivity_ = data;
                }
            } else {
                productivityFeedback_ = tr("Settings could not be saved.");
            }
            emit productivityChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    return true;
}

QVariantList AppViewModel::availableCommands() const
{
    const auto *session = activeSession();
    const auto prefs = effectiveProductivity(productivity_, session ? session->productivity : QJsonObject{});
    const auto shortcuts = prefs.value("shortcuts").toObject();
    const bool repository = session && session->snapshot;
    const bool hasHead = repository && !session->snapshot->head.id.empty();
    QVariantList result;
    for (const auto &command : productivityCommands()) {
        const QString id = QString::fromLatin1(command.id);
        bool enabled = repository;
        if (id == "open" || id == "preferences" || id == "palette")
            enabled = true;
        else if (id == "clone")
            enabled = gitAvailable_;
        else if (id == "rebase")
            enabled = hasHead && historyWritable() && session->snapshot->head.state == core::HeadState::Branch;
        else if (id == "stage" || id == "commit")
            enabled = changesWritable();
        else if (id == "mark-base" || id == "compare-range")
            enabled = session && !session->selectedCommit.isEmpty()
                && (id == "mark-base" || (!session->rangeBase.isEmpty() && session->rangeBase != session->selectedCommit));
        else if (id == "undo-history")
            enabled = changesWritable() && historyCanUndo();
        else if (id == "close")
            enabled = session != nullptr;
        else if (id == "next")
            enabled = sessions_.size() > 1;
        else if (id == "branch" || id == "tag" || id == "flow")
            enabled = hasHead && changesWritable();
        else if (id == "blame")
            enabled = hasHead;
        else if (id == "file-history")
            enabled = hasHead && gitAvailable_;
        else if (id == "commit-actions")
            enabled = session && session->details && !session->selectedCommit.isEmpty();
        else if (id == "conflicts" || id == "continue")
            enabled = repository && (!conflictPaths().isEmpty() || !conflictOperation().isEmpty());
        else if (id == "older")
            enabled = graphCanGoOlder();
        else if (id == "newer")
            enabled = graphCanGoNewer();
        result << QVariantMap{{"id", id}, {"title", QCoreApplication::translate("Productivity", command.title)},
            {"keywords", QString::fromLatin1(command.keywords)}, {"enabled", enabled}, {"shortcut", shortcuts.value(id).toString()}};
    }
    return result;
}

QVariantList AppViewModel::findCommands(const QString &query) const
{
    QVariantList results;
    QVector<QPair<int, QVariant>> ranked;
    for (const auto &entry : availableCommands()) {
        const auto row = entry.toMap();
        if (!row.value("enabled").toBool() || row.value("id").toString() == "palette")
            continue;
        const auto title = commandMatch(row.value("title").toString(), query);
        const auto aliases = commandMatch(row.value("keywords").toString(), query);
        if (title >= 0 || aliases >= 0)
            ranked.append({qMax(title < 0 ? -1 : title * 2, aliases), entry});
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    for (const auto &entry : ranked)
        results << entry.second;
    return results;
}

void AppViewModel::executeProductivityCommand(const QString &id)
{
    const auto commands = availableCommands();
    const bool enabled = std::any_of(commands.cbegin(), commands.cend(), [&](const QVariant &entry) {
        const auto command = entry.toMap();
        return command.value("id").toString() == id && command.value("enabled").toBool();
    });
    if (!enabled)
        return;
    if (id == "close") {
        closeRepository(activeId_);
    } else if (id == "next") {
        const auto current = findSession(sessions_, activeId_);
        const auto next = current == sessions_.end() ? sessions_.begin() : std::next(current);
        activateRepository((next == sessions_.end() ? sessions_.begin() : next)->id);
    } else if (id == "refs") {
        toggleSidebar();
    } else if (id == "older") {
        showOlderGraphPage();
    } else if (id == "newer") {
        showNewerGraphPage();
    } else if (id == "undo-history") {
        undoHistory();
    } else {
        emit openProductivityView(id);
    }
}

QString AppViewModel::currentFilePath() const
{
    return diff_.path();
}

QVariantMap AppViewModel::fileInvestigation() const
{
    const auto *session = activeSession();
    return session ? session->fileInvestigation : QVariantMap{};
}

void AppViewModel::inspectFile(const QString &mode, const QString &path, const QString &revision)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !session->snapshot || (mode != "blame" && mode != "history"))
        return;
    const auto selected = revision.isEmpty()
        ? session->selectedCommit.isEmpty() ? QString::fromStdString(session->snapshot->head.id) : session->selectedCommit
        : revision;
    const auto serial = ++session->investigationRequest;
    const auto id = session->id;
    const auto context = QVariantMap{{"mode", mode}, {"path", path}, {"revision", selected}};
    session->fileInvestigation = context;
    session->fileInvestigation.insert("state", "loading");
    emit fileInvestigationChanged();
    QMetaObject::invokeMethod(worker_, [this, id, serial, context, mode, path, selected,
        target = session->writeTarget, git = writeGitExecutable_] {
        auto result = investigateFile(target, git, mode, selected, path);
        for (auto it = context.cbegin(); it != context.cend(); ++it)
            result.insert(it.key(), it.value());
        QMetaObject::invokeMethod(this, [this, id, serial, result = std::move(result)] {
            const auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->investigationRequest != serial)
                return;
            session->fileInvestigation = result;
            if (id == activeId_)
                emit fileInvestigationChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

QVariantMap AppViewModel::previewFlow(const QString &mode, const QString &type, const QString &name) const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot || !changesWritable() || (mode != "start" && mode != "finish")
        || (type != "feature" && type != "release" && type != "hotfix"))
        return {{"error", tr("Choose a Git Flow action in an open, writable repository.")}};
    const auto &snapshot = *session->snapshot;
    if (snapshot.operation != core::RepositoryOperation::None)
        return {{"error", tr("Finish the current Git operation first.")}};
    const auto names = effectiveProductivity(productivity_, session->productivity);
    const auto primary = names.value("primaryBranch").toString();
    const auto develop = names.value("developmentBranch").toString();
    const auto feature = type == "feature";
    const auto active = QString::fromStdString(snapshot.head.name);
    const auto source = mode == "start" ? type == "hotfix" ? primary : develop : type + '/' + name;
    const auto branch = mode == "start" ? type + '/' + name : active;
    const auto find = [&](const QString &ref) {
        return std::find_if(snapshot.refs.cbegin(), snapshot.refs.cend(), [&](const core::RepositoryRef &entry) {
            return entry.kind == core::RefKind::Local && QString::fromStdString(entry.name) == ref;
        });
    };
    const auto found = find(source);
    if (name.isEmpty() || found == snapshot.refs.cend() || source == branch
        || !core::validLocalRefName(branch.toStdString(), false) || !core::validLocalRefName(source.toStdString(), false))
        return {{"error", tr("Choose a valid branch name and make sure the required base branch exists.")}};
    if (mode == "start" && find(branch) != snapshot.refs.cend())
        return {{"error", tr("That flow branch already exists.")}};
    if (mode == "finish" && (snapshot.head.state != core::HeadState::Branch
        || (active != develop && (feature || active != primary))))
        return {{"error", feature ? tr("Check out the development branch to finish a feature.")
                                   : tr("Check out the primary or development branch to finish this flow branch.")}};
    return {{"mode", mode}, {"type", type}, {"name", name}, {"branch", branch}, {"source", source},
            {"commit", QString::fromStdString(found->directId)}, {"head", QString::fromStdString(snapshot.head.id)},
            {"activeBranch", active}, {"repository", session->id}};
}

void AppViewModel::executeFlow(const QVariantMap &preview)
{
    const auto mode = preview.value("mode").toString();
    const auto current = previewFlow(mode, preview.value("type").toString(), preview.value("name").toString());
    if (current != preview || preview.contains("error")) {
        auto session = findSession(sessions_, activeId_);
        if (session != sessions_.end()) {
            session->writeError = true;
            session->writeFeedback = tr("The Git Flow preview changed. Review it again.");
            emit workingStatusChanged();
        }
        return;
    }

    const auto commit = preview.value("commit").toString();
    const auto source = preview.value("source").toString();
    if (mode == "finish") {
        runHistory("merge", commit, source, preview.value("head").toString(),
                   preview.value("activeBranch").toString(), preview.value("repository").toInt());
        return;
    }
    auto session = findSession(sessions_, activeId_);
    const auto branch = preview.value("branch").toString();
    const auto ref = "refs/heads/" + branch;
    WritePlan plan{{{{"branch", "--no-track", "--", branch, commit}, Refs, {}}}, true,
                   {{}, {ref}}, tr("Create Git Flow branch %1").arg(branch), expectedHead(*session->snapshot)};
    plan.recovery.expectedRefs.insert(ref, QStringLiteral(""));
    plan.referenceGuards.insert("refs/heads/" + source, commit);
    submitChangesPlan(plan, false);
    session->writingRef = true;
}

QVariantMap AppViewModel::repositoryTools() const
{
    const auto *session = activeSession();
    auto result = session ? session->tools : QVariantMap{};
    result["git"] = gitAvailable_;
    result["worktreeCapability"] = gitWorktrees_;
    result["sparseCapability"] = gitSparseCheckout_;
    result["lfsCapability"] = gitLfs_;
    result["loading"] = session && session->toolsRequest;
    QStringList remotes;
    if (session && session->snapshot)
        for (const auto &name : session->snapshot->remotes)
            remotes << QString::fromStdString(name);
    result["remotes"] = remotes;
    return result;
}

QVariantMap AppViewModel::modelWorkflow() const
{
    return {{"action", modelWorkflowAction_}, {"review", modelWorkflowReview_},
            {"error", modelWorkflowError_}, {"preparing", modelWorkflowPreparing_}};
}

void AppViewModel::beginModelWorkflow(const QString &action, const QVariantMap &options)
{
    cancelModelWorkflow();
    const auto *session = activeSession();
    modelWorkflowAction_ = action;
    if (!session || !session->snapshot || !modelConnectivity_.canReview()) {
        modelWorkflowError_ = tr("Enable model access and turn off Never Send for this repository in Preferences.");
        emit modelWorkflowChanged();
        return;
    }
    modelWorkflowTab_ = session->id;
    modelWorkflowDraft_ = commitDraft();
    modelWorkflowOptions_ = options;
    if (action == "message")
        modelWorkflowOptions_["amend"] = amending();
    else if (action == "explain")
        modelWorkflowOptions_["commit"] = session->selectedCommit;
    else if (action == "split")
        modelWorkflowOptions_ = session->splitPreview;
    else if (action == "pull")
        modelWorkflowOptions_["remote"] = remoteInfo().value("names").toStringList().value(0);
    const auto conflict = action == "conflict" ? session->conflict : nullptr;
    modelWorkflowConflict_ = conflict ? conflict->fingerprint : QByteArray{};
    modelWorkflowPreparing_ = true;
    emit modelWorkflowChanged();
    QMetaObject::invokeMethod(worker_, [this, request = modelWorkflowGeneration_, target = session->writeTarget,
                                       git = writeGitExecutable_, action, data = modelWorkflowOptions_, conflict] {
        const auto prompt = readModelPrompt(target, git, action, data, conflict);
        QMetaObject::invokeMethod(this, [this, request, prompt] {
            if (request != modelWorkflowGeneration_)
                return;
            modelWorkflowPreparing_ = false;
            modelWorkflowError_ = prompt.error;
            if (prompt.error.isEmpty())
                modelWorkflowReview_ = modelConnectivity_.reviewWorkflow(prompt.instruction, prompt.context, prompt.responseFormat);
            emit modelWorkflowChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

QVariantMap AppViewModel::acceptModelWorkflow()
{
    const auto *session = activeSession();
    const auto text = modelConnectivity_.responseFor(modelWorkflowReview_).trimmed();
    if (!session || session->id != modelWorkflowTab_ || text.isEmpty())
        return {};
    if (modelWorkflowAction_ == "message") {
        if (commitDraft() != modelWorkflowDraft_ || amending() != modelWorkflowOptions_.value("amend").toBool() ||
            text.contains(QChar::Null))
            return {{"error", tr("The commit draft changed. Copy the suggestion manually or prepare a new one.")}};
        setCommitDraft(text);
    } else if (modelWorkflowAction_ == "split") {
        const auto head = historyHead();
        const auto result = session->splitPreview == modelWorkflowOptions_ &&
            head.value("id") == modelWorkflowOptions_.value("head") && head.value("branch") == modelWorkflowOptions_.value("branch")
            ? parseModelSplit(text, session->splitPreview.value("paths").toStringList()) : QVariantMap{};
        if (result.isEmpty())
            return {{"error", tr("The suggestion did not match the current split plan. Review the text and edit the plan manually.")}};
        cancelModelWorkflow();
        return result;
    } else if (modelWorkflowAction_ == "conflict" &&
               (!session->conflict || session->conflict->fingerprint != modelWorkflowConflict_)) {
        return {{"error", tr("The selected conflict changed. Prepare new guidance.")}};
    }
    cancelModelWorkflow();
    return {{"text", text}};
}

void AppViewModel::cancelModelWorkflow()
{
    ++modelWorkflowGeneration_;
    modelWorkflowTab_ = 0;
    modelWorkflowAction_.clear();
    modelWorkflowReview_.clear();
    modelWorkflowError_.clear();
    modelWorkflowDraft_.clear();
    modelWorkflowOptions_.clear();
    modelWorkflowConflict_.clear();
    modelWorkflowPreparing_ = false;
    modelConnectivity_.cancel();
    emit modelWorkflowChanged();
}

QVariantMap AppViewModel::repositoryHealth() const
{
    const auto *session = activeSession();
    if (!session)
        return {};
    auto result = session->health;
    if (!session->maintenance.isEmpty())
        result["maintenance"] = session->maintenance;
    return result;
}

void AppViewModel::scanRepositoryHealth()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !session->snapshot || session->writeTarget.directory.isEmpty() ||
        session->healthCancellation)
        return;
    const auto id = session->id;
    const auto cancelled = std::make_shared<std::atomic_bool>(false);
    session->healthCancellation = cancelled;
    session->health = {{"state", "loading"}};
    emit repositoryHealthChanged();
    QMetaObject::invokeMethod(worker_, [this, target = session->writeTarget, id, cancelled] {
        const auto data = readRepositoryHealth(target, cancelled.get());
        QMetaObject::invokeMethod(this, [this, data, id, cancelled] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->healthCancellation != cancelled)
                return;
            session->healthCancellation.reset();
            session->health = data;
            if (id == activeId_)
                emit repositoryHealthChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::reviewRepositoryMaintenance(const QString &action)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !session->snapshot || session->maintenanceJob)
        return;
    const auto request = ++session->maintenanceRequest;
    session->maintenanceReview.reset();
    session->maintenance = {{"state", "reviewing"}};
    emit repositoryHealthChanged();
    QMetaObject::invokeMethod(worker_, [this, target = session->writeTarget, git = writeGitExecutable_,
                                        id = session->id, request, action] {
        auto review = reviewMaintenance(target, git, action);
        QMetaObject::invokeMethod(this, [this, id, request, review = std::move(review)] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->maintenanceRequest != request)
                return;
            const auto ready = review.error.isEmpty();
            session->maintenance = {{"state", ready ? "ready" : "blocked"}, {"action", review.action},
                                    {"error", review.error}, {"objects", review.objects},
                                    {"cutoff", QDateTime::fromSecsSinceEpoch(review.cutoff).toLocalTime().toString(Qt::ISODate)}};
            if (ready)
                session->maintenanceReview = review;
            if (id == activeId_)
                emit repositoryHealthChanged();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::confirmRepositoryMaintenance()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !session->maintenanceReview || session->maintenanceJob)
        return;
    const auto &review = *session->maintenanceReview;
    if (review.action == "prune" && review.objects.isEmpty())
        return;
    WritePlan plan;
    plan.requiresRecovery = false;
    plan.summary = tr("Repository maintenance");
    plan.maintenance = review;
    session->maintenanceReview.reset();
    session->maintenance = {{"state", "running"}};
    session->maintenanceJob = enqueueWrite(session->id, plan);
    emit repositoryHealthChanged();
}

void AppViewModel::cancelRepositoryMaintenance()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end())
        return;
    if (session->maintenanceJob) {
        writes_.cancel(session->maintenanceJob);
        session->maintenance = {{"state", "cancelling"}};
    } else {
        ++session->maintenanceRequest;
        session->maintenanceReview.reset();
        session->maintenance.clear();
    }
    emit repositoryHealthChanged();
}

void AppViewModel::refreshRepositoryTools()
{
    loadRepositoryTools(activeId_);
}

void AppViewModel::loadRepositoryTools(int id)
{
    auto session = findSession(sessions_, id);
    if (session == sessions_.end() || !session->snapshot)
        return;
    const auto request = nextToolsRequest_++;
    session->toolsRequest = request;
    if (id == activeId_)
        emit repositoryToolsChanged();
    QMetaObject::invokeMethod(worker_, [this, id, request, target = session->writeTarget,
        executable = writeGitExecutable_, worktrees = gitWorktrees_, sparse = gitSparseCheckout_] {
        const auto data = readRepositoryTools(target, executable, worktrees, sparse);
        QMetaObject::invokeMethod(this, [this, id, request, data] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->toolsRequest != request)
                return;
            session->toolsRequest = 0;
            session->tools = data;
            if (id == activeId_) {
                emit repositoryToolsChanged();
                emit startupChanged();
            }
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::runRepositoryAction(const QString &action, const QString &value, const QString &option, bool flag)
{
    if (!changesWritable() || (action.startsWith("worktree-") && !gitWorktrees_)
        || (action.startsWith("sparse-") && !gitSparseCheckout_) || (action.startsWith("lfs-") && !gitLfs_))
        return;
    auto session = findSession(sessions_, activeId_);
    const QMap<QString, QString> labels{
        {"stash-push", tr("Stash changes")}, {"stash-apply", tr("Apply stash")}, {"stash-pop", tr("Pop stash")},
        {"stash-drop", tr("Drop stash")}, {"worktree-add", tr("Add worktree")},
        {"worktree-lock", tr("Lock worktree")}, {"worktree-unlock", tr("Unlock worktree")},
        {"submodule-update", tr("Update submodule")}, {"sparse-set", tr("Set sparse directories")},
        {"sparse-disable", tr("Disable sparse checkout")}, {"lfs-track", tr("Track LFS pattern")},
        {"lfs-untrack", tr("Untrack LFS pattern")}, {"lfs-fetch", tr("Fetch LFS objects")}};
    const auto label = labels.value(action);
    if (label.isEmpty() || session->snapshot->head.id.empty())
        return;
    WritePlan plan;
    plan.summary = label;
    plan.expectedHead = expectedHead(*session->snapshot);
    plan.requiresRecovery = repositoryActionNeedsRecovery(action);
    plan.repositoryAction = RepositoryAction{action, value, option, flag};
    submitChangesPlan(plan, false);
}

QVariantList AppViewModel::recoveryRows() const
{
    const auto *session = activeSession();
    return session ? session->recoveryRows : QVariantList{};
}

QVariantMap AppViewModel::recoveryReview() const
{
    const auto *session = activeSession();
    if (!session || session->recoveryReview.id.isEmpty())
        return {};
    const auto &review = session->recoveryReview;
    if (review.phase == "reflog")
        return {{"id", review.id}, {"phase", review.phase}, {"summary", review.summary}, {"state", review.state},
                {"ref", review.ref}, {"before", review.before}, {"after", review.after}};
    QStringList scopes;
    if (review.scopes & Head) scopes << tr("HEAD");
    if (review.scopes & Refs) scopes << tr("References");
    if (review.scopes & Index) scopes << tr("Index");
    if (review.scopes & Worktree) scopes << tr("Working files");
    return {{"id", review.id}, {"summary", review.summary}, {"phase", review.phase},
            {"state", review.state}, {"paths", review.paths}, {"refs", review.refs},
            {"differences", review.differences}, {"scopes", scopes.join(", ")}, {"originalUtc", review.utc}};
}

QString AppViewModel::recoveryFeedback() const
{
    const auto *session = activeSession();
    return session ? session->recoveryFeedback : QString{};
}

bool AppViewModel::recoveryBusy() const
{
    const auto *session = activeSession();
    return session && (session->recoveryListing || session->recoveryInspection
        || session->recoveryPruning || session->writingRecovery);
}

void AppViewModel::refreshRecovery()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || session->writeTarget.gitDirectory.isEmpty() || session->writingRecovery)
        return;
    const auto previous = session->recoveryReview.id;
    session->recoveryListing = nextRecoveryRequest_++;
    writes_.catalogRecovery(session->writeTarget, session->recoveryListing);
    if (!previous.isEmpty())
        reviewRecovery(previous);
    emit recoveryChanged();
}

void AppViewModel::reviewRecovery(const QString &journal)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || session->writeTarget.gitDirectory.isEmpty()
        || journal.isEmpty() || session->writingRecovery || session->recoveryPruning)
        return;
    session->recoveryReview = {};
    session->recoveryFeedback.clear();
    if (journal.startsWith("reflog:")) {
        session->recoveryInspection = 0;
        for (const auto &row : session->recoveryRows) {
            const auto entry = row.toMap();
            if (entry.value("id").toString() != journal)
                continue;
            auto &review = session->recoveryReview;
            review.id = journal;
            review.summary = entry.value("summary").toString();
            review.phase = "reflog";
            review.state = "read-only";
            review.ref = entry.value("ref").toString();
            review.before = entry.value("before").toString();
            review.after = entry.value("after").toString();
            break;
        }
        emit recoveryChanged();
        return;
    }
    session->recoveryInspection = nextRecoveryRequest_++;
    writes_.inspect(session->writeTarget, journal, session->recoveryInspection);
    emit recoveryChanged();
}

void AppViewModel::restoreReviewedRecovery(const QString &journal)
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || changesBusy() || recoveryBusy() || session->recoveryReview.id != journal
        || session->recoveryReview.observedState.isEmpty() || session->recoveryReview.state != "ready")
        return;
    session->writingCommit = session->writingPatch = session->writingRef = session->undoingRef = false;
    session->writingDiscard = session->undoingDiscard = session->writingHistory = session->undoingHistory = false;
    session->writingConflict = false;
    session->writingRecovery = true;
    session->recoveryFeedback = tr("Restoring the reviewed state…");
    session->changesWrite = undoWrite(session->id, journal, session->recoveryReview.observedState);
    emit recoveryChanged();
    emit workingStatusChanged();
}

void AppViewModel::pruneRecovery()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || changesBusy() || recoveryBusy() || session->writeTarget.gitDirectory.isEmpty())
        return;
    session->recoveryReview = {};
    session->recoveryFeedback = tr("Removing expired recovery entries…");
    session->recoveryPruning = nextRecoveryRequest_++;
    writes_.pruneRecovery(session->writeTarget, session->recoveryPruning);
    emit recoveryChanged();
}

bool AppViewModel::historyCanUndo() const
{
    const auto *session = activeSession();
    return session && !session->historyJournals.isEmpty();
}

void AppViewModel::undoHistory()
{
    if (!changesWritable() || !historyCanUndo())
        return;
    auto session = findSession(sessions_, activeId_);
    session->writingCommit = session->writingRef = session->undoingRef = false;
    session->writingDiscard = session->undoingDiscard = session->writingPatch = false;
    session->writingHistory = session->undoingHistory = true;
    session->writeFeedback = tr("Undoing history operation…");
    session->writeError = false;
    session->changesWrite = undoWrite(session->id, session->historyJournals.last());
    emit workingStatusChanged();
}

void AppViewModel::runHistory(const QString &action, const QString &commit, const QString &source,
                              const QString &expectedCommit, const QString &expectedBranch, int repositoryId)
{
    if (repositoryId != activeId_ || !historyWritable())
        return;
    auto session = findSession(sessions_, activeId_);
    const auto &snapshot = *session->snapshot;
    const auto head = expectedHead(snapshot);
    if (head.id != expectedCommit || head.branch != expectedBranch) {
        session->writeFeedback = tr("HEAD changed. Open a new history preview.");
        session->writeError = true;
        emit workingStatusChanged();
        return;
    }

    WritePlan plan;
    plan.expectedHead = head;
    HistoryRequest request{HistoryAction::Merge, commit, {}};
    if (action == "merge") {
        if (snapshot.head.state != core::HeadState::Branch || head.branch == source
            || !core::validLocalRefName(source.toStdString(), false))
            return;
        request.sourceRef = "refs/heads/" + source;
        plan.summary = tr("Merge %1 into %2").arg(source, head.branch);
    } else {
        static const QMap<QString, HistoryAction> actions{
            {"pick", HistoryAction::CherryPick}, {"revert", HistoryAction::Revert},
            {"soft", HistoryAction::ResetSoft}, {"mixed", HistoryAction::ResetMixed}, {"hard", HistoryAction::ResetHard}};
        const auto found = actions.constFind(action);
        if (found == actions.constEnd() || commit != session->selectedCommit)
            return;
        request.action = found.value();
        switch (request.action) {
        case HistoryAction::CherryPick: plan.summary = tr("Cherry-pick commit"); break;
        case HistoryAction::Revert: plan.summary = tr("Revert commit"); break;
        case HistoryAction::ResetSoft: plan.summary = tr("Soft reset"); break;
        case HistoryAction::ResetMixed: plan.summary = tr("Mixed reset"); break;
        case HistoryAction::ResetHard: plan.summary = tr("Hard reset"); break;
        case HistoryAction::Merge: return;
        }
    }
    plan.history = request;
    submitChangesPlan(plan, false);
}

void AppViewModel::submitChangesPlan(WritePlan plan, bool commit, bool discard)
{
    auto session = findSession(sessions_, activeId_);
    session->writingRef = session->undoingRef = false;
    session->writingConflict = plan.conflict.has_value() || plan.conflictFinish.has_value();
    session->writingRepositoryTools = plan.repositoryAction.has_value();
    session->writingHistory = plan.history.has_value() || plan.conflictFinish.has_value() || plan.rebase.has_value() || plan.split.has_value();
    session->undoingHistory = false;
    session->writingCommit = commit;
    session->writingDiscard = discard;
    session->writingPatch = plan.patchGuard.has_value();
    session->undoingDiscard = false;
    session->writingAmend = commit && session->amendCommit;
    session->writeError = false;
    session->writeFeedback = plan.summary + tr("…");
    session->changesWrite = enqueueWrite(session->id, plan);
    emit workingStatusChanged();
}

void AppViewModel::applyChangesWriteResult(const WriteResult &result)
{
    const auto session = std::find_if(sessions_.begin(), sessions_.end(), [&](const RepoSession &candidate) {
        return candidate.changesWrite == result.id;
    });
    if (session == sessions_.end())
        return;
    const bool success = result.state == WriteState::Succeeded;
    const bool isRemote = result.id == remoteJob_;
    session->changesWrite = 0;
    const bool history = session->writingHistory;
    if (std::exchange(session->writingRecovery, false)) {
        const auto id = session->recoveryReview.id;
        session->recoveryReview = {};
        session->awaitingWriteRefresh = bool(result.affectedScopes);
        if (success) {
            session->historyJournals.removeAll(id);
            if (session->lastRefChange == id) session->lastRefChange.clear();
            if (session->lastDiscard == id) session->lastDiscard.clear();
        }
        session->recoveryFeedback = success ? tr("Reviewed state restored.")
            : result.state == WriteState::PartialFailure ? tr("Restore stopped partway through. Review the entry to resume.")
            : tr("Restore could not start. Review the entry again and check for repository changes.");
        session->recoveryListing = nextRecoveryRequest_++;
        writes_.catalogRecovery(session->writeTarget, session->recoveryListing);
        if (session->id == activeId_) {
            emit recoveryChanged();
            emit workingStatusChanged();
        }
        return;
    }
    const bool conflict = std::exchange(session->writingConflict, false);
    const bool tools = std::exchange(session->writingRepositoryTools, false);
    session->awaitingWriteRefresh = result.affectedScopes
        & (Index | Worktree | ((session->writingRef || isRemote || tools) ? Refs : 0u) | (history ? Head | Refs : 0u));
    if ((history || conflict || tools) && !session->undoingHistory && !result.recoveryId.isEmpty() && result.affectedScopes)
        session->historyJournals.append(result.recoveryId);
    if (success && session->undoingHistory)
        session->historyJournals.removeLast();
    const bool historyUndo = session->undoingHistory;
    session->writingHistory = session->undoingHistory = false;
    if (session->writingRef && !session->undoingRef && !result.recoveryId.isEmpty()
        && (result.affectedScopes & Refs))
        session->lastRefChange = result.recoveryId;
    if (success && session->undoingRef)
        session->lastRefChange.clear();
    if (session->writingDiscard && !result.recoveryId.isEmpty() && (result.affectedScopes & Worktree))
        session->lastDiscard = result.recoveryId;
    if (success && session->undoingDiscard)
        session->lastDiscard.clear();
    session->writeError = !success;
    if (success) {
        if (conflict) {
            ++session->conflictRequest;
            session->conflictPending = false;
            session->conflict.reset();
        }
        session->writeFeedback = session->writingCommit ? tr("Commit saved.")
            : session->writingDiscard ? tr("Changes discarded.")
            : session->undoingDiscard ? tr("Discard undone.")
            : session->writingRef ? tr("Repository refs updated.")
            : historyUndo ? tr("History operation undone.")
            : conflict ? tr("Conflict action completed.")
            : tools ? tr("Repository action completed.")
            : history ? tr("History operation completed.") : QString{};
        if (session->writingCommit) {
            if (session->writingAmend)
                session->amendDraft.clear();
            else {
                session->draft.clear();
                session->draftInitialized = false;
            }
            session->amendCommit = false;
            session->amendInitialized = false;
        }
    } else if (result.state == WriteState::RecoveryRequired) {
        session->writeFeedback = tr("The operation stopped because GitLane could not prepare recovery.");
    } else if (result.state == WriteState::StalePatch && conflict) {
        session->writeFeedback = tr("The conflict changed. Reopen it before staging.");
    } else if (result.state == WriteState::StalePatch) {
        session->writeFeedback = tr("The file or index changed. Review the latest diff and try again.");
    } else if (result.state == WriteState::RecoveryConflict) {
        session->writeFeedback = tr("Undo stopped because the repository changed after the operation.");
    } else if (result.state == WriteState::StaleHead) {
        session->writeFeedback = tr("HEAD changed. Review the current branch and try again.");
    } else if (isRemote) {
        session->writeFeedback.clear();
        session->writeError = false;
    } else if (tools) {
        session->writeFeedback = result.state == WriteState::PartialFailure
            ? tr("Git could not finish. Check for conflicts, local edits, or an inaccessible remote. Review Recovery if available.")
            : tr("Repository action stopped. Refresh the selection and check for local changes or an unsupported layout.");
    } else if (result.state == WriteState::HistoryPreflight) {
        session->writeFeedback = tr("History operation stopped. Check for local edits, an active Git operation, moved refs, or an unsupported plan.");
    } else if (conflict && !history) {
        session->writeFeedback = tr("Could not stage the conflict. Review the working files and use Undo history if needed.");
    } else if (history) {
        session->writeFeedback = result.state == WriteState::PartialFailure
            ? tr("Git did not finish. Check for conflicts or a pending Git operation. Use Undo history to restore the previous state.")
            : tr("Git could not finish the history operation.");
    } else if (session->writingRef) {
        session->writeFeedback = tr("Git refused the ref operation. Check branch state, local edits, and linked worktrees.");
    } else if (session->writingPatch) {
        session->writeFeedback = tr("Git rejected the patch. Review the current diff and try again.");
    } else {
        session->writeFeedback = session->writingCommit
            ? tr("Commit could not be completed. Check the message, Git hooks, signing, or Git configuration.")
            : tr("Git could not update the staging area.");
    }
    if (tools)
        loadRepositoryTools(session->id);
    if (session->id == activeId_) {
        if (conflict)
            emit conflictChanged();
        emit commitDraftChanged();
        emit workingStatusChanged();
        if (success && session->writingCommit)
            prepareCommitDraft();
    }
}

void AppViewModel::applyRefresh(int id, const RefreshResult &result)
{
    const auto session = findSession(sessions_, id);
    if (session == sessions_.end())
        return;
    auto snapshot = std::make_shared<core::RepositorySnapshot>(*session->snapshot);
    bool historyChanged = false;
    if (result.metadata) {
        const auto &metadata = *result.metadata;
        historyChanged = snapshot->head.id != metadata.head.id || snapshot->head.name != metadata.head.name
            || !std::equal(snapshot->refs.begin(), snapshot->refs.end(),
                           metadata.refs.begin(), metadata.refs.end(), sameRef);
        snapshot->head = metadata.head;
        snapshot->refs = metadata.refs;
        snapshot->remotes = metadata.remotes;
        snapshot->operation = metadata.operation;
    }
    if (result.status)
        snapshot->status = result.status;
    session->statusFailed = result.failed;
    if (result.status || result.failed || result.metadata)
        session->awaitingWriteRefresh = false;
    if (historyChanged && session->amendCommit && !session->changesWrite
        && snapshot->head.id != session->snapshot->head.id) {
        session->amendCommit = false;
        session->amendInitialized = false;
        session->amendDraft.clear();
        if (id == activeId_)
            emit commitDraftChanged();
    }
    if (historyChanged) {
        ++session->graphGeneration;
        snapshot->graph.reset();
        session->graphPending = false;
        session->graphPageIndex = 0;
        QMetaObject::invokeMethod(worker_, [worker = worker_, id] { worker->walks.erase(id); },
                                  Qt::QueuedConnection);
    }
    session->snapshot = std::move(snapshot);
    if (id == activeId_) {
        emit workingStatusChanged();
        if (result.metadata)
            emit startupChanged();
        if (historyChanged) {
            clearSearch();
            refreshGraphModel();
            emit graphChanged();
        }
    }
    if (historyChanged)
        requestGraphPage(id);
}

quint64 AppViewModel::runWrite(int id, const WriteOperation &operation)
{
    return enqueueWrite(id, operation.run());
}

quint64 AppViewModel::undoWrite(int id, const QString &journal, const QByteArray &observedState)
{
    const auto session = findSession(sessions_, id);
    return writes_.undo(session == sessions_.end() ? WriteTarget{} : session->writeTarget, journal, observedState);
}

void AppViewModel::inspectRecovery(int id, const QString &journal)
{
    const auto session = findSession(sessions_, id);
    if (session != sessions_.end())
        writes_.inspect(session->writeTarget, journal);
}

void AppViewModel::listRecovery(int id)
{
    const auto session = findSession(sessions_, id);
    if (session != sessions_.end())
        writes_.listRecovery(session->writeTarget);
}

quint64 AppViewModel::enqueueWrite(int id, const WritePlan &plan)
{
    const auto session = findSession(sessions_, id);
    return writes_.submit(session == sessions_.end() ? WriteTarget{} : session->writeTarget,
                          writeGitExecutable_, plan);
}

void AppViewModel::toggleSidebar()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || !session->snapshot)
        return;

    session->sidebarVisible = !session->sidebarVisible;
    const auto key = session->settingsKey;
    const bool visible = session->sidebarVisible;
    QMetaObject::invokeMethod(worker_, [key, visible] {
        saveRepositorySidebarVisible(key, visible);
    }, Qt::QueuedConnection);
    emit startupChanged();
}

const RepoSession *AppViewModel::activeSession() const
{
    const auto session = std::find_if(sessions_.cbegin(), sessions_.cend(), [this](const RepoSession &item) {
        return item.id == activeId_;
    });
    return session == sessions_.cend() ? nullptr : &*session;
}

bool AppViewModel::startupDone() const
{
    return gitProbeDone_ && std::none_of(sessions_.cbegin(), sessions_.cend(), [](const RepoSession &session) {
        return session.loading;
    });
}

QString AppViewModel::repositoryState() const
{
    const auto *session = activeSession();
    if (!session)
        return QStringLiteral("empty");
    if (session->loading)
        return QStringLiteral("loading");
    if (!session->snapshot)
        return QStringLiteral("error");
    return session->snapshot->head.state == core::HeadState::Unborn
        ? QStringLiteral("unborn") : QStringLiteral("repository");
}

QString AppViewModel::headSummary() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return {};
    const auto &head = session->snapshot->head;
    return head.state == core::HeadState::Unborn ? tr("Unborn HEAD")
        : QStringLiteral("HEAD %1").arg(QString::fromLatin1(head.id.c_str()));
}

QString AppViewModel::headName() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return {};
    const auto &head = session->snapshot->head;
    return head.state == core::HeadState::Detached ? tr("Detached HEAD")
        : QString::fromUtf8(head.name.c_str());
}

QString AppViewModel::repositoryPath() const
{
    const auto *session = activeSession();
    return session ? pathFromSnapshot(*session) : QString();
}

QString AppViewModel::operationName() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return {};
    switch (session->snapshot->operation) {
    case core::RepositoryOperation::Merge: return tr("Merge in progress");
    case core::RepositoryOperation::Rebase: return tr("Rebase in progress");
    case core::RepositoryOperation::CherryPick: return tr("Cherry-pick in progress");
    case core::RepositoryOperation::Revert: return tr("Revert in progress");
    case core::RepositoryOperation::Other: return tr("Git operation in progress");
    case core::RepositoryOperation::None: return {};
    }
    return {};
}

bool AppViewModel::sidebarVisible() const
{
    const auto *session = activeSession();
    return session && session->snapshot && session->sidebarVisible;
}

QVariantList AppViewModel::repositoryTabs() const
{
    QVariantList tabs;
    for (const auto &session : sessions_) {
        const auto path = pathFromSnapshot(session);
        const auto title = QFileInfo(path).fileName();
        tabs.append(QVariantMap{
            {QStringLiteral("id"), session.id},
            {QStringLiteral("title"), title.isEmpty() ? path : title},
            {QStringLiteral("path"), path},
        });
    }
    return tabs;
}

QVariantList AppViewModel::sidebarRows() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot)
        return {};

    const auto &snapshot = *session->snapshot;
    QVariantList rows;
    auto append = [&](const QString &text, bool heading, bool head) {
        rows.append(QVariantMap{
            {QStringLiteral("label"), text},
            {QStringLiteral("heading"), heading},
            {QStringLiteral("head"), head},
        });
    };

    if (snapshot.head.state == core::HeadState::Detached)
        append(tr("Detached HEAD"), false, true);
    if (snapshot.head.state == core::HeadState::Unborn && !snapshot.head.name.empty())
        append(tr("Unborn: %1").arg(QString::fromUtf8(snapshot.head.name.c_str())), false, true);

    const QStringList headings{tr("Local branches"), tr("Remote branches"), tr("Tags"), tr("Stashes")};
    int previousKind = -1;
    auto addRef = [&](const core::RepositoryRef &ref) {
        const auto kind = static_cast<int>(ref.kind);
        const bool local = ref.kind == core::RefKind::Local;
        const bool tag = ref.kind == core::RefKind::Tag;
        const bool current = local && snapshot.head.state == core::HeadState::Branch && snapshot.head.name == ref.name;
        const auto name = QString::fromStdString(ref.name);
        const bool hidden = local && session->hiddenRefs.contains(name);
        if (hidden && !current && !session->showingHiddenRefs)
            return;
        if (kind != previousKind)
            append(headings[kind], true, false);
        const bool pinned = local && session->pinnedRefs.contains(name);
        QString label = current ? tr("HEAD  %1").arg(name) : name;
        if (pinned)
            label = tr("★ %1").arg(label);
        rows.append(QVariantMap{{"label", label}, {"heading", false}, {"head", current}, {"name", name},
                                {"local", local}, {"remote", ref.kind == core::RefKind::Remote}, {"tag", tag}, {"pinned", pinned}, {"hidden", hidden},
                                {"commit", QString::fromStdString(ref.directId)}});
        previousKind = kind;
    };
    for (const auto &ref : snapshot.refs)
        if (ref.kind == core::RefKind::Local && session->pinnedRefs.contains(QString::fromStdString(ref.name)))
            addRef(ref);
    for (const auto &ref : snapshot.refs)
        if (ref.kind != core::RefKind::Local || !session->pinnedRefs.contains(QString::fromStdString(ref.name)))
            addRef(ref);
    const auto addLocations = [&](const QString &heading, const QString &key, bool submodule) {
        const auto locations = session->tools.value(key).toList();
        if (locations.isEmpty())
            return;
        append(heading, true, false);
        for (const auto &entry : locations) {
            const auto location = entry.toMap();
            const auto path = location.value("path").toString();
            const auto directory = submodule ? location.value("directory").toString() : path;
            const auto label = submodule ? path : QFileInfo(path).fileName();
            const bool available = submodule ? location.value("initialized").toBool()
                : !location.value("prunable").toBool() && location.value("available").toBool();
            rows.append(QVariantMap{{"label", label.isEmpty() ? path : label}, {"location", true},
                                    {"directory", directory}, {"available", available}, {"submodule", submodule},
                                    {"head", location.value("current").toBool()}, {"heading", false}});
        }
    };
    addLocations(tr("Worktrees"), "worktrees", false);
    addLocations(tr("Submodules"), "submodules", true);
    return rows;
}

const core::GraphPage *AppViewModel::activeGraphPage() const
{
    const auto *session = activeSession();
    if (!session || !session->snapshot || !session->snapshot->graph)
        return nullptr;
    const auto &pages = session->snapshot->graph->pages;
    return session->graphPageIndex < pages.size() ? pages[session->graphPageIndex].get() : nullptr;
}

bool AppViewModel::graphReady() const
{
    const auto *session = activeSession();
    return session && session->snapshot && session->snapshot->graph;
}

bool AppViewModel::graphPending() const
{
    const auto *session = activeSession();
    return session && session->graphPending;
}

bool AppViewModel::graphFailed() const
{
    const auto *session = activeSession();
    return graphReady() && session->snapshot->graph->failed;
}

bool AppViewModel::graphCanGoOlder() const
{
    const auto *session = activeSession();
    return graphReady() && session->graphPageIndex + 1 < session->snapshot->graph->pages.size();
}

bool AppViewModel::graphCanGoNewer() const
{
    const auto *session = activeSession();
    return session && session->graphPageIndex > 0;
}

void AppViewModel::showNewerGraphPage()
{
    if (!graphCanGoNewer())
        return;
    --findSession(sessions_, activeId_)->graphPageIndex;
    refreshGraphModel();
    emit graphChanged();
}

void AppViewModel::showOlderGraphPage()
{
    if (!graphCanGoOlder())
        return;
    ++findSession(sessions_, activeId_)->graphPageIndex;
    refreshGraphModel();
    emit graphChanged();
    prefetchActiveGraph();
}

void AppViewModel::prefetchActiveGraph()
{
    if (graphReady() && !graphCanGoOlder())
        requestGraphPage(activeId_);
}

void AppViewModel::requestGraphPage(int id)
{
    auto session = findSession(sessions_, id);
    if (session == sessions_.end() || !session->snapshot || session->graphPending)
        return;
    const auto snapshot = session->snapshot;
    if (snapshot->graph && (snapshot->graph->complete || snapshot->graph->failed))
        return;

    session->graphPending = true;
    const auto generation = session->graphGeneration;
    QMetaObject::invokeMethod(worker_, [this, snapshot, id, generation, executable = graphGitExecutable_] {
        if (QThread::currentThread()->isInterruptionRequested())
            return;
        auto &walk = worker_->walks[id];
        if (!walk) {
            walk = std::make_unique<core::GraphWalk>(*snapshot);
            if (auto order = indexedGraphOrder(*snapshot, executable))
                walk->useIndexedOrder(std::move(order));
        }
        const auto page = walk->nextPage();
        if (page->complete || page->failed)
            worker_->walks.erase(id);

        QMetaObject::invokeMethod(this, [this, page, id, generation] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end() || session->graphGeneration != generation)
                return;

            auto snapshot = std::make_shared<core::RepositorySnapshot>(*session->snapshot);
            const bool firstPage = !snapshot->graph;
            auto window = firstPage ? std::make_shared<core::GraphWindow>()
                : std::make_shared<core::GraphWindow>(*snapshot->graph);
            if (!page->rows.empty())
                window->pages.push_back(page);
            window->complete = page->complete;
            window->failed = page->failed;
            snapshot->graph = std::move(window);
            session->snapshot = std::move(snapshot);
            session->graphPending = false;
            if (id == activeId_) {
                if (firstPage)
                    refreshGraphModel();
                emit graphChanged();
                if (firstPage)
                    prefetchActiveGraph();
            }
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);

    if (id == activeId_)
        emit graphChanged();
}

int AppViewModel::graphLaneCount() const
{
    const auto *page = activeGraphPage();
    return page ? static_cast<int>(page->laneCount) : 0;
}

int AppViewModel::graphFirstRow() const
{
    const auto *page = activeGraphPage();
    return page ? static_cast<int>(page->offset) + 1 : 0;
}

void AppViewModel::refreshGraphModel()
{
    const auto *session = activeSession();
    graphModel_.setPage(activeGraphPage() ? session->snapshot->graph->pages[session->graphPageIndex]
                                         : std::shared_ptr<const core::GraphPage>{});
    emit graphRowsChanged();
    emit selectionChanged();
}

void AppViewModel::refreshCommitDetails()
{
    const auto *session = activeSession();
    changedFiles_.setDetails(session ? session->details : std::shared_ptr<const core::CommitDetails>{});
    emit detailsChanged();
}

int AppViewModel::selectedGraphRow() const
{
    return (searchActive_ ? searchModel_ : graphModel_).indexForCommit(selectedCommit());
}

QString AppViewModel::selectedCommit() const
{
    const auto *session = activeSession();
    return session ? session->selectedCommit : QString();
}

bool AppViewModel::detailsPending() const
{
    const auto *session = activeSession();
    return session && session->detailsPending;
}

QVariantMap AppViewModel::commitDetails() const
{
    const auto *session = activeSession();
    if (!session || !session->details)
        return {};
    const auto &details = *session->details;
    QStringList parents;
    for (const auto &parent : details.parents)
        parents.append(QString::fromLatin1(parent.c_str()));
    return {
        {QStringLiteral("id"), QString::fromLatin1(details.id.c_str())},
        {QStringLiteral("message"), QString::fromUtf8(details.message.c_str()).trimmed()},
        {QStringLiteral("comparisonBase"), QString::fromStdString(details.comparisonBase)},
        {QStringLiteral("author"), QString::fromUtf8(details.author.c_str())},
        {QStringLiteral("email"), QString::fromUtf8(details.email.c_str())},
        {QStringLiteral("date"), QDateTime::fromSecsSinceEpoch(details.authorSeconds, Qt::OffsetFromUTC,
                                                              details.authorOffsetMinutes * 60).toString(Qt::ISODate)},
        {QStringLiteral("parents"), parents},
        {QStringLiteral("filesAvailable"), details.filesAvailable},
        {QStringLiteral("fileCount"), static_cast<int>(details.fileCount)},
    };
}

void AppViewModel::toggleChangedFolder(int row)
{
    changedFiles_.toggleFolder(row);
}

void AppViewModel::openChangedFile(int row)
{
    const auto *session = activeSession();
    const auto *path = changedFiles_.pathAt(row);
    if (!session || !session->details || !path || path->kind == core::ChangeKind::Directory)
        return;

    const auto before = path->kind == core::ChangeKind::Added ? std::string()
        : path->previousPath.empty() ? path->path : path->previousPath;
    const auto after = path->kind == core::ChangeKind::Deleted ? std::string() : path->path;
    diff_.open(session->snapshot->directory, session->details->id, before, after, session->details->comparisonBase);
}

void AppViewModel::selectGraphRow(int row)
{
    const auto id = (searchActive_ ? searchModel_ : graphModel_).commitAt(row);
    if (id.isEmpty())
        return;

    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || session->selectedCommit == id)
        return;
    session->selectedCommit = id;
    emit selectionChanged();
    requestCommitDetails();
}

QString AppViewModel::rangeBase() const
{
    const auto *session = activeSession();
    return session ? session->rangeBase : QString{};
}

void AppViewModel::markRangeBase()
{
    auto session = findSession(sessions_, activeId_);
    if (session == sessions_.end() || session->selectedCommit.isEmpty())
        return;
    session->rangeBase = session->selectedCommit;
    requestCommitDetails();
}

void AppViewModel::compareRange(bool enabled)
{
    const auto *session = activeSession();
    if (!session || session->selectedCommit.isEmpty() || (enabled && session->rangeBase.isEmpty()))
        return;
    requestCommitDetails(enabled ? session->rangeBase : QString{});
}

void AppViewModel::requestCommitDetails(const QString &base)
{
    auto session = findSession(sessions_, activeId_);
    diff_.clear();
    const auto commit = session->selectedCommit.toStdString();
    session->details.reset();
    session->detailsPending = true;
    const auto directory = session->snapshot->directory;
    const int sessionId = session->id;
    const auto generation = session->detailGeneration;
    const unsigned int request = ++*generation;
    QMetaObject::invokeMethod(worker_, [this, directory, commit, base, generation, request, sessionId] {
        if (QThread::currentThread()->isInterruptionRequested() || generation->load() != request)
            return;
        const auto details = core::readCommitDetails(directory, commit, base.toStdString());
        QMetaObject::invokeMethod(this, [this, details, generation, request, sessionId] {
            auto session = findSession(sessions_, sessionId);
            if (session == sessions_.end() || generation->load() != request)
                return;
            session->detailsPending = false;
            session->details = details;
            if (sessionId == activeId_)
                refreshCommitDetails();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);

    refreshCommitDetails();
}


void AppViewModel::clearSearch()
{
    if (!searchActive_)
        return;

    const auto generation = ++searchGeneration_;
    QMetaObject::invokeMethod(worker_, [this, generation] {
        if (searchGeneration_.load() == generation)
            worker_->search.reset();
    }, Qt::QueuedConnection);
    searchActive_ = false;
    searchPending_ = false;
    searchError_.clear();
    searchModel_.resetResults();
    emit searchChanged();
    emit selectionChanged();
}

void AppViewModel::searchHistory(int field, const QString &text)
{
    const auto *session = activeSession();
    if (!session || !session->snapshot || field < 0 || field > 4)
        return;

    const auto term = text.trimmed();
    if (term.isEmpty()) {
        clearSearch();
        return;
    }

    const auto snapshot = session->snapshot;
    const auto generation = ++searchGeneration_;
    searchActive_ = true;
    searchPending_ = false;
    searchError_.clear();
    searchModel_.resetResults();
    core::SearchQuery query{static_cast<core::SearchField>(field), term.toUtf8().toStdString()};
    if (query.field == core::SearchField::Path)
        query.text = QDir::cleanPath(QDir::fromNativeSeparators(term)).toUtf8().toStdString();
    if (query.field == core::SearchField::Date) {
        const auto parts = term.split(QStringLiteral(".."));
        const auto start = QDate::fromString(parts.first(), Qt::ISODate);
        const auto end = QDate::fromString(parts.last(), Qt::ISODate);
        if (parts.size() > 2 || !start.isValid() || !end.isValid() || start > end) {
            searchError_ = tr("Enter YYYY-MM-DD or YYYY-MM-DD..YYYY-MM-DD.");
        } else {
            query.start = QDateTime(start, QTime(0, 0), Qt::UTC).toSecsSinceEpoch();
            query.end = QDateTime(end.addDays(1), QTime(0, 0), Qt::UTC).toSecsSinceEpoch();
        }
    }

    searchPending_ = searchError_.isEmpty();
    QMetaObject::invokeMethod(worker_, [this, snapshot, query, generation, valid = searchPending_] {
        if (searchGeneration_.load() != generation || QThread::currentThread()->isInterruptionRequested())
            return;
        worker_->search.reset();
        if (valid) {
            worker_->search = std::make_unique<core::GraphWalk>(*snapshot, query);
            scanSearch(generation);
        }
    }, Qt::QueuedConnection);
    emit searchChanged();
    emit selectionChanged();
}

void AppViewModel::scanSearch(unsigned int generation)
{
    if (searchGeneration_.load() != generation || QThread::currentThread()->isInterruptionRequested())
        return;

    const auto page = worker_->search->nextPage(96, 512);
    if (page->complete || page->failed)
        worker_->search.reset();

    if (page->rows.empty() && !page->complete && !page->failed) {
        QTimer::singleShot(0, worker_, [this, generation] { scanSearch(generation); });
        return;
    }

    QMetaObject::invokeMethod(this, [this, page, generation] {
        if (searchGeneration_.load() != generation)
            return;
        searchModel_.appendResults(page);
        searchPending_ = !page->complete && !page->failed;
        if (page->failed)
            searchError_ = tr("Some history could not be searched.");
        emit searchChanged();
        const auto selected = selectedCommit().toLatin1().toStdString();
        if (!selected.empty() && std::any_of(page->rows.begin(), page->rows.end(), [&](const core::GraphRow &row) {
                return row.id == selected;
            }))
            emit selectionChanged();
        if (searchPending_)
            QMetaObject::invokeMethod(worker_, [this, generation] { scanSearch(generation); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

} // namespace gitlane
