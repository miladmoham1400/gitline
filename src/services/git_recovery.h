#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QVector>
#include <QStringList>

namespace gitlane {

enum RecoveryMetadata : unsigned { StashMetadata = 1u, SparseMetadata = 2u };

inline constexpr qint64 RecoverySnapshotLimit = 16 * 1024 * 1024;

struct WriteTarget;
struct RecoverySpec;

struct RecoveryPreview
{
    QString id;
    QString summary;
    QString phase;
    QByteArray observedState;
    QStringList paths;
    QStringList refs;
    QString utc;
    unsigned scopes = 0;
    QString state;
    QStringList differences;
    QString ref;
    QString before;
    QString after;
    QString restoredUtc;
};

class GitRecovery
{
public:
    explicit GitRecovery(const WriteTarget &target);

    QString prepare(const QString &summary, unsigned scopes, const RecoverySpec &spec) const;
    bool seal(const QString &id) const;
    RecoveryPreview inspect(const QString &id) const;
    QStringList entries() const;
    QVector<RecoveryPreview> catalog() const;
    QVector<RecoveryPreview> timeline() const;
    int prune(const QDateTime &now) const;
    bool markUnused(const QString &id) const;
    bool restore(const QString &id, const QByteArray &observedState, unsigned &affected) const;
    QString lockPath() const;
    QString worktreePath(const QString &relative) const;

private:
    QJsonObject load(const QString &id) const;
    bool save(const QString &id, const QJsonObject &record) const;
    QJsonObject capture(unsigned scopes, const QStringList &paths, const QStringList &refs, bool branchConfig = false, bool historyState = false, bool rebaseState = false, unsigned metadata = 0, const QByteArray &ownLock = {}) const;

    const WriteTarget &target_;
};

} // namespace gitlane
