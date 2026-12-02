#include "app_view_model.h"

#include "commit_graph.h"
#include "git_backend_version.h"
#include "git_capabilities.h"
#include "git_settings.h"
#include "private_log.h"
#include "repo_settings.h"

#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QVariantMap>

#include <algorithm>
#include <unordered_map>
#include <utility>

namespace gitlane {
namespace {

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

} // namespace

class RepositoryWorker : public QObject
{
public:
    std::unordered_map<int, std::unique_ptr<core::GraphWalk>> walks;
};

AppViewModel::AppViewModel(QObject *parent) : QObject(parent), worker_(new RepositoryWorker)
{
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    workerThread_.start();
}

AppViewModel::~AppViewModel()
{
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
    for (const auto &path : repositoryPaths)
        openRepository(path);

    QMetaObject::invokeMethod(worker_, [this, gitOverride] {
        if (QThread::currentThread()->isInterruptionRequested())
            return;
        auto *probe = new GitProbe(worker_);
        connect(probe, &GitProbe::detected, probe, [this, probe](const GitCapabilities &capabilities) {
            const bool available = capabilities.cliAvailable;
            QMetaObject::invokeMethod(this, [this, available] {
                gitAvailable_ = available;
                gitProbeDone_ = true;
                emit startupChanged();
            }, Qt::QueuedConnection);
            probe->deleteLater();
        });
        probe->start(gitOverride.isEmpty() ? configuredGitExecutable() : gitOverride);
    }, Qt::QueuedConnection);
}

void AppViewModel::openRepository(const QString &path)
{
    if (path.trimmed().isEmpty())
        return;

    const QString absolute = QDir::cleanPath(QDir(path).absolutePath());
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
    sessions_.push_back({id, absolute, true, true, {}, {}});
    activeId_ = id;
    emit tabsChanged();
    emit startupChanged();
    emit graphRowsChanged();
    emit graphChanged();

    QMetaObject::invokeMethod(worker_, [this, id, absolute] {
        if (QThread::currentThread()->isInterruptionRequested())
            return;
        auto snapshot = core::readRepository(absolute.toUtf8().toStdString());
        QString settingsKey;
        bool sidebarVisible = true;
        if (snapshot) {
            const QFileInfo directory(QString::fromUtf8(snapshot->directory.c_str()));
            settingsKey = directory.canonicalFilePath();
            if (settingsKey.isEmpty())
                settingsKey = directory.absoluteFilePath();
            sidebarVisible = repositorySidebarVisible(settingsKey);
        } else {
            logGitEvent(GitLogEvent::RepositoryUnavailable);
        }
        QMetaObject::invokeMethod(this, [this, id, snapshot = std::move(snapshot), settingsKey, sidebarVisible] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end())
                return;
            const auto priorPath = pathFromSnapshot(*session);
            session->snapshot = snapshot;
            session->loading = false;
            session->settingsKey = settingsKey;
            session->sidebarVisible = sidebarVisible;
            if (priorPath != pathFromSnapshot(*session))
                emit tabsChanged();
            emit startupChanged();
            if (snapshot)
                requestGraphPage(id);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AppViewModel::activateRepository(int id)
{
    if (id == activeId_ || findSession(sessions_, id) == sessions_.end())
        return;
    activeId_ = id;
    emit startupChanged();
    emit graphRowsChanged();
    emit graphChanged();
    prefetchActiveGraph();
}

void AppViewModel::closeRepository(int id)
{
    const auto session = findSession(sessions_, id);
    if (session == sessions_.end())
        return;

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
        emit graphRowsChanged();
        emit graphChanged();
        prefetchActiveGraph();
    }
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
    for (const auto &ref : snapshot.refs) {
        const auto kind = static_cast<int>(ref.kind);
        if (kind != previousKind)
            append(headings[kind], true, false);
        const bool current = ref.kind == core::RefKind::Local && snapshot.head.state == core::HeadState::Branch
            && snapshot.head.name == ref.name;
        const QString label = QString::fromUtf8(ref.name.c_str());
        append(current ? tr("HEAD  %1").arg(label) : label, false, current);
        previousKind = kind;
    }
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
    emit graphRowsChanged();
    emit graphChanged();
}

void AppViewModel::showOlderGraphPage()
{
    if (!graphCanGoOlder())
        return;
    ++findSession(sessions_, activeId_)->graphPageIndex;
    emit graphRowsChanged();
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
    QMetaObject::invokeMethod(worker_, [this, snapshot, id] {
        if (QThread::currentThread()->isInterruptionRequested())
            return;
        auto &walk = worker_->walks[id];
        if (!walk)
            walk = std::make_unique<core::GraphWalk>(*snapshot);
        const auto page = walk->nextPage();
        if (page->complete || page->failed)
            worker_->walks.erase(id);

        QMetaObject::invokeMethod(this, [this, page, id] {
            auto session = findSession(sessions_, id);
            if (session == sessions_.end())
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
                    emit graphRowsChanged();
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

QVariantList AppViewModel::graphRows() const
{
    const auto *page = activeGraphPage();
    if (!page)
        return {};

    QVariantList rows;
    rows.reserve(static_cast<int>(page->rows.size()));
    for (const auto &row : page->rows) {
        QVariantList through;
        for (const auto lane : row.through)
            through.append(static_cast<int>(lane));
        QVariantList parents;
        for (const auto lane : row.parentLanes)
            parents.append(static_cast<int>(lane));
        QVariantList refs;
        for (const auto &ref : row.refs) {
            refs.append(QVariantMap{
                {QStringLiteral("label"), QString::fromUtf8(ref.label.c_str())},
                {QStringLiteral("kind"), static_cast<int>(ref.kind)},
            });
        }
        rows.append(QVariantMap{
            {QStringLiteral("id"), QString::fromLatin1(row.id.c_str())},
            {QStringLiteral("summary"), QString::fromUtf8(row.summary.c_str())},
            {QStringLiteral("lane"), static_cast<int>(row.lane)},
            {QStringLiteral("incoming"), row.incoming},
            {QStringLiteral("through"), through},
            {QStringLiteral("parents"), parents},
            {QStringLiteral("refs"), refs},
        });
    }
    return rows;
}

} // namespace gitlane
