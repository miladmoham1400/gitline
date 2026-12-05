#include "repository_refresh.h"

#include "working_status.h"

#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>

#include <utility>

namespace gitlane {
namespace {

QString path(const std::string &value)
{
    return QDir::cleanPath(QString::fromUtf8(value.c_str()));
}

bool below(const QString &item, const QString &directory)
{
    return item == directory || item.startsWith(directory + '/');
}

class RepositoryWatch : public QFileSystemWatcher
{
public:
    RepositoryWatch(const RepositoryRefresh::Snapshot &snapshot,
                    std::function<void(RefreshRequest)> notify, QObject *parent)
        : QFileSystemWatcher(parent), worktree_(snapshot->bare ? QString{} : path(snapshot->directory)),
          git_(path(snapshot->gitDirectory)), common_(path(snapshot->commonDirectory)), notify_(std::move(notify))
    {
        connect(this, &QFileSystemWatcher::fileChanged, this, [this](const QString &file) { changed(file, false); });
        connect(this, &QFileSystemWatcher::directoryChanged, this, [this](const QString &dir) { changed(dir, true); });
        rebuild();
        for (const auto &name : operationNames())
            operationStamps_.insert(name, stamp(QFileInfo(name)));
        auto *poll = new QTimer(this);
        poll->setInterval(500);
        connect(poll, &QTimer::timeout, this, [this] {
            bool operationChanged = false;
            for (const auto &name : operationNames()) {
                const auto now = stamp(QFileInfo(name));
                if (operationStamps_.value(name) != now) {
                    operationStamps_.insert(name, now);
                    operationChanged = true;
                }
            }
            if (operationChanged)
                notify_({Head | Index, false, {}});
            const auto paths = missed_.keys();
            for (const auto &name : paths) {
                const auto previous = missed_.find(name);
                if (previous == missed_.end())
                    continue;
                const QFileInfo info(name);
                const auto now = stamp(info);
                const auto wasDirectory = previous->directory;
                if (now == previous->value)
                    continue;
                previous->value = now;
                changed(name, wasDirectory);
                if (!info.exists())
                    missed_.remove(name);
            }
        });
        poll->start();
    }

private:
    QStringList operationNames() const
    {
        return {git_ + "/MERGE_HEAD", git_ + "/CHERRY_PICK_HEAD", git_ + "/REVERT_HEAD",
                git_ + "/sequencer", git_ + "/rebase-merge", git_ + "/rebase-apply"};
    }

    QStringList metadataNames() const
    {
        return operationNames() + QStringList{git_ + "/HEAD", git_ + "/index", common_ + "/packed-refs",
                common_ + "/config", git_ + "/config.worktree", common_ + "/refs", common_ + "/refs/stash", common_ + "/logs/refs/stash"};
    }

    void collectTree(const QString &root, QSet<QString> &wanted)
    {
        if (!QFileInfo(root).isDir())
            return;
        wanted.insert(root);
        QDirIterator entries(root, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        while (entries.hasNext()) {
            const auto entry = entries.next();
            const auto info = entries.fileInfo();
            if (info.fileName() == QStringLiteral(".git") || info.isSymLink())
                continue;
            if (info.isDir())
                collectTree(entry, wanted);
            else if (info.isFile())
                wanted.insert(entry);
        }
    }

    void watch(const QStringList &names)
    {
        if (names.isEmpty())
            return;
        for (const auto &name : names)
            observed_.insert(name, stamp(QFileInfo(name)));
        const auto failed = addPaths(names);
        const QSet<QString> unavailable(failed.begin(), failed.end());
        for (const auto &name : names) {
            if (unavailable.contains(name)) {
                const QFileInfo info(name);
                if (!missed_.contains(name))
                    missed_.insert(name, {stamp(info), info.isDir()});
            } else {
                missed_.remove(name);
            }
        }
    }

    void reconcile(const QSet<QString> &wanted, const QSet<QString> &current)
    {
        const auto removed = current - wanted;
        const auto deleted = files() + directories();
        const QSet<QString> registered(deleted.begin(), deleted.end());
        const auto removeRegistered = removed & registered;
        if (!removeRegistered.isEmpty())
            removePaths(removeRegistered.values());
        for (const auto &name : removed) {
            missed_.remove(name);
            observed_.remove(name);
        }
        watch((wanted - current).values());
    }

    QSet<QString> watchedUnder(const QString &root) const
    {
        QSet<QString> watched;
        for (const auto &item : files() + directories() + missed_.keys())
            if (below(item, root))
                watched.insert(item);
        return watched;
    }

    void watchMetadata()
    {
        for (const auto &name : metadataNames()) {
            const QFileInfo info(name);
            const auto existing = watchedUnder(name);
            QSet<QString> wanted;
            if (info.isDir())
                collectTree(name, wanted);
            else if (info.isFile())
                wanted.insert(name);
            reconcile(wanted, existing);
            stamps_.insert(name, stamp(info));
        }
    }

    void rebuild()
    {
        QSet<QString> wanted{git_, common_};
        if (!worktree_.isEmpty())
            collectTree(worktree_, wanted);
        for (const auto &name : metadataNames()) {
            const QFileInfo info(name);
            if (info.isDir())
                collectTree(name, wanted);
            else if (info.isFile())
                wanted.insert(name);
            stamps_.insert(name, stamp(info));
        }
        const auto old = files() + directories() + missed_.keys();
        reconcile(wanted, QSet<QString>(old.begin(), old.end()));
    }

    struct Stamp
    {
        qint64 modified = -1;
        qint64 metadata = -1;
        qint64 size = -1;

        bool operator==(const Stamp &other) const
        {
            return modified == other.modified && metadata == other.metadata && size == other.size;
        }
        bool operator!=(const Stamp &other) const { return !(*this == other); }
    };

    static Stamp stamp(const QFileInfo &info)
    {
        return info.exists() ? Stamp{info.lastModified().toMSecsSinceEpoch(),
                                     info.metadataChangeTime().toMSecsSinceEpoch(), info.size()} : Stamp{};
    }

    unsigned metadataScope(const QString &item) const
    {
        if (item == git_ + "/index")
            return Index;
        if (item == common_ + "/config" || item == git_ + "/config.worktree")
            return Head | Refs;
        if (below(item, common_ + "/refs") || item == common_ + "/packed-refs"
            || item == common_ + "/logs/refs/stash")
            return Head | Refs;
        return Head;
    }

    void changed(const QString &item, bool directory)
    {
        const QFileInfo changedPath(item);
        // Some native backends report access or repeated notifications for the
        // same snapshot. Reading Git status must not schedule another scan.
        const auto current = stamp(changedPath);
        const auto previous = observed_.constFind(item);
        if (item != git_ && item != common_ && previous != observed_.cend() && *previous == current)
            return;
        if (changedPath.exists())
            observed_.insert(item, current);
        else
            observed_.remove(item);

        RefreshRequest request;
        bool metadata = false;
        if (item == git_ || item == common_) {
            metadata = true;
            // Atomic renames may only produce a notification on the parent.
            for (const auto &name : metadataNames()) {
                const QFileInfo info(name);
                if (below(name, item) && stamps_.value(name) != stamp(info))
                    request.scopes |= metadataScope(name);
            }
        } else if (below(item, git_) || below(item, common_)) {
            metadata = true;
            request.scopes = metadataScope(item);
        } else if (!worktree_.isEmpty() && below(item, worktree_)) {
            request.scopes = Worktree;
            request.fullWorktree = directory || QFileInfo(item).fileName() == QStringLiteral(".gitignore")
                || QFileInfo(item).fileName() == QStringLiteral(".gitattributes");
            if (!request.fullWorktree)
                request.paths.insert(QDir(worktree_).relativeFilePath(item));
        }
        if (request.scopes)
            notify_(std::move(request));
        if (metadata) {
            watchMetadata();
        } else if (directory) {
            QSet<QString> wanted;
            collectTree(item, wanted);
            reconcile(wanted, watchedUnder(item));
        } else if (QFileInfo::exists(item) && !files().contains(item) && !missed_.contains(item)) {
            watch({item});
        }
    }

    QString worktree_;
    QString git_;
    QString common_;
    std::function<void(RefreshRequest)> notify_;
    struct MissedWatch
    {
        Stamp value;
        bool directory;
    };
    QHash<QString, Stamp> stamps_;
    QHash<QString, Stamp> observed_;
    QHash<QString, Stamp> operationStamps_;
    QHash<QString, MissedWatch> missed_;
};

RefreshResult scanRepository(const RepositoryRefresh::Snapshot &baseline, const RefreshRequest &request)
{
    RefreshResult result;
    bool resetStatus = request.scopes & Index;
    if (request.scopes & (Head | Refs | Index)) {
        // An external operation can replace the index and its operation marker in the same notification burst.
        result.metadata = core::readRepository(baseline->directory, baseline.get(), request.scopes & (Head | Index),
                                               request.scopes & Refs);
        if (!result.metadata)
            result.failed = true;
        else
            resetStatus |= result.metadata->head.id != baseline->head.id;
    }

    if (!baseline->status || resetStatus || (request.scopes & Worktree)) {
        std::vector<std::string> paths;
        if (!resetStatus && !request.fullWorktree)
            for (const auto &item : request.paths)
                paths.push_back(item.toUtf8().toStdString());
        result.status = core::readWorkingStatus(baseline->directory, baseline->status.get(), paths);
        result.failed |= !result.status;
    }
    return result;
}

} // namespace

void RefreshRequest::merge(const RefreshRequest &other)
{
    scopes |= other.scopes;
    fullWorktree |= other.fullWorktree;
    if (fullWorktree)
        paths.clear();
    else
        paths.unite(other.paths);
}

void RefreshSchedule::notify(qint64 now, const RefreshRequest &request)
{
    pending_.merge(inFlight_);
    pending_.merge(request);
    deadline_ = now + debounceMs;
    ++revision_;
}

bool RefreshSchedule::ready(qint64 now) const
{
    return pending_.scopes && now >= deadline_;
}

RefreshRequest RefreshSchedule::start()
{
    inFlight_.merge(std::exchange(pending_, {}));
    return inFlight_;
}

bool RefreshSchedule::complete(quint64 revision)
{
    if (revision != revision_)
        return false;
    inFlight_ = {};
    return true;
}

struct RepositoryRefresh::Session
{
    Snapshot baseline;
    RefreshSchedule schedule;
    QTimer *timer = nullptr;
    qint64 lastNotification = 0;
    RepositoryWatch *watch = nullptr;
};

RepositoryRefresh::RepositoryRefresh(Apply apply, QObject *parent, Scan scan)
    : QObject(parent), apply_(std::move(apply)), scan_(scan ? std::move(scan) : scanRepository),
      watchWorker_(new QObject), scanWorkers_{new QObject, new QObject}
{
    clock_.start();
    watchWorker_->moveToThread(&watchThread_);
    connect(&watchThread_, &QThread::finished, watchWorker_, &QObject::deleteLater);
    watchThread_.start();
    for (int i = 0; i < 2; ++i) {
        scanWorkers_[i]->moveToThread(&scanThreads_[i]);
        connect(&scanThreads_[i], &QThread::finished, scanWorkers_[i], &QObject::deleteLater);
        scanThreads_[i].start();
    }
}

RepositoryRefresh::~RepositoryRefresh()
{
    watchThread_.quit();
    for (auto &thread : scanThreads_)
        thread.quit();
    watchThread_.wait();
    for (auto &thread : scanThreads_)
        thread.wait();
}

void RepositoryRefresh::add(int id, Snapshot snapshot)
{
    auto session = std::make_unique<Session>();
    session->baseline = snapshot;
    session->timer = new QTimer(this);
    session->timer->setSingleShot(true);
    session->timer->setTimerType(Qt::PreciseTimer);
    connect(session->timer, &QTimer::timeout, this, [this, id] {
        auto &current = *sessions_.at(id);
        const auto now = clock_.elapsed();
        if (current.schedule.ready(now))
            start(id, current);
        else if (current.schedule.deadline() > now)
            current.timer->start(static_cast<int>(current.schedule.deadline() - now));
    });
    sessions_.emplace(id, std::move(session));
    QMetaObject::invokeMethod(watchWorker_, [this, id, snapshot] {
        auto *watch = new RepositoryWatch(snapshot, [this, id](RefreshRequest request) {
            QMetaObject::invokeMethod(this, [this, id, request = std::move(request)] { notify(id, request); },
                                      Qt::QueuedConnection);
        }, watchWorker_);
        QMetaObject::invokeMethod(this, [this, id, watch] {
            const auto found = sessions_.find(id);
            if (found == sessions_.end()) {
                watch->deleteLater();
                return;
            }
            found->second->watch = watch;
            auto &current = *found->second;
            current.schedule.notify(clock_.elapsed(), {All, true, {}});
            current.timer->stop();
            start(id, current, true);
            emit monitoringReady(id);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void RepositoryRefresh::remove(int id)
{
    const auto found = sessions_.find(id);
    if (found == sessions_.end())
        return;
    if (found->second->watch)
        found->second->watch->deleteLater();
    delete found->second->timer;
    sessions_.erase(found);
}

void RepositoryRefresh::notify(int id, const RefreshRequest &request)
{
    const auto found = sessions_.find(id);
    if (found == sessions_.end() || !request.scopes)
        return;
    auto &session = *found->second;
    session.lastNotification = clock_.elapsed();
    session.schedule.notify(session.lastNotification, request);
    session.timer->start(RefreshSchedule::debounceMs);
}

void RepositoryRefresh::gitWriteCompleted(int id, unsigned scopes)
{
    notify(id, {scopes, bool(scopes & Worktree), {}});
}

void RepositoryRefresh::start(int id, Session &session, bool immediate)
{
    const auto now = clock_.elapsed();
    const auto debounce = immediate ? 0 : now - session.lastNotification;
    const auto revision = session.schedule.revision();
    const auto request = session.schedule.start();
    QMetaObject::invokeMethod(scanWorkers_[revision % 2], [this, id, revision, request, baseline = session.baseline, now, debounce] {
        const auto result = scan_(baseline, request);
        QMetaObject::invokeMethod(this, [this, id, revision, request, result, now, debounce] {
            const auto found = sessions_.find(id);
            if (found == sessions_.end() || !found->second->schedule.complete(revision))
                return;
            auto &session = *found->second;
            auto baseline = std::make_shared<core::RepositorySnapshot>(
                result.metadata ? *result.metadata : *session.baseline);
            if (result.status)
                baseline->status = result.status;
            session.baseline = std::move(baseline);
            apply_(id, result);
            emit applied(id, request.scopes, debounce, clock_.elapsed() - now);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

} // namespace gitlane
