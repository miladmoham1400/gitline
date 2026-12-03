#pragma once

#include "git_reader.h"

#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QString>
#include <QThread>

#include <functional>
#include <map>

class QTimer;

namespace gitlane {

enum RefreshScope : unsigned { Head = 1u, Refs = 2u, Index = 4u, Worktree = 8u, All = 15u };

struct RefreshRequest
{
    unsigned scopes = 0;
    bool fullWorktree = false;
    QSet<QString> paths;

    void merge(const RefreshRequest &other);
};

class RefreshSchedule
{
public:
    static constexpr int debounceMs = 150;
    void notify(qint64 now, const RefreshRequest &request);
    bool ready(qint64 now) const;
    RefreshRequest start();
    bool complete(quint64 revision);
    qint64 deadline() const { return deadline_; }
    quint64 revision() const { return revision_; }

private:
    RefreshRequest pending_;
    RefreshRequest inFlight_;
    qint64 deadline_ = 0;
    quint64 revision_ = 0;
};

struct RefreshResult
{
    std::shared_ptr<const core::RepositorySnapshot> metadata;
    std::shared_ptr<const core::WorkingTreeStatus> status;
    bool failed = false;
};

class RepositoryRefresh : public QObject
{
    Q_OBJECT

public:
    using Snapshot = std::shared_ptr<const core::RepositorySnapshot>;
    using Scan = std::function<RefreshResult(const Snapshot &, const RefreshRequest &)>;
    using Apply = std::function<void(int, const RefreshResult &)>;

    explicit RepositoryRefresh(Apply apply, QObject *parent = nullptr, Scan scan = {});
    ~RepositoryRefresh() override;
    void add(int id, Snapshot snapshot);
    void remove(int id);
    void notify(int id, const RefreshRequest &request);
    void gitWriteCompleted(int id, unsigned scopes);

signals:
    void applied(int id, unsigned scopes, qint64 debounceMs, qint64 executionMs);
    void monitoringReady(int id);

private:
    struct Session;
    void start(int id, Session &session, bool immediate = false);

    Apply apply_;
    Scan scan_;
    QElapsedTimer clock_;
    QThread watchThread_;
    QThread scanThreads_[2];
    QObject *watchWorker_;
    QObject *scanWorkers_[2];
    std::map<int, std::unique_ptr<Session>> sessions_;
};

} // namespace gitlane
