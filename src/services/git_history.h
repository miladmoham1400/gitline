#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace gitlane {

struct WritePlan;

struct ConflictFinish
{
    QString operation;
    bool abort;
};
struct WriteTarget;

enum class HistoryAction { Merge, CherryPick, Revert, ResetSoft, ResetMixed, ResetHard };

struct HistoryRequest
{
    HistoryAction action;
    QString commit;
    QString sourceRef;
};

struct RebaseCommit
{
    QString id;
    QString subject;
    QString message;
};

struct RebasePrediction
{
    QString state;
    QString commit;
    QStringList paths;
};

struct RebasePreview
{
    QString branch;
    QString head;
    QString upstream;
    QString onto;
    QString base;
    QString error;
    RebasePrediction prediction;
    QVector<RebaseCommit> commits; // Oldest first.
};

struct RebaseItem
{
    QString id;
    QString action;
    QString message;
};

struct RebaseRequest
{
    QString upstream;
    QString onto;
    QString base;
    bool interactive = false;
    QVector<RebaseItem> items;
};

struct SplitPreview
{
    QString branch;
    QString head;
    QString commit;
    QString subject;
    QString error;
    QStringList paths;
    QVector<RebaseCommit> descendants; // Oldest first.
};

struct SplitRequest
{
    QString commit;
    QStringList firstPaths;
    QString firstMessage;
    QString secondMessage;
};

SplitPreview readSplitPreview(const WriteTarget &target, const QString &commit);
bool prepareSplitWrite(const WriteTarget &target, WritePlan &plan);
bool writeCommitSplit(const WriteTarget &target, const WritePlan &plan);
QVector<RebaseItem> suggestAutosquash(const QVector<RebaseCommit> &commits);

RebasePreview readRebasePreview(const WriteTarget &target, const QString &upstream);
RebasePrediction predictRebase(const WriteTarget &target, const RebasePreview &preview, const QStringList &order);
bool prepareFastForward(const WriteTarget &target, WritePlan &plan);
bool prepareRebaseWrite(const WriteTarget &target, const QString &executable, WritePlan &plan);
// The sequence editor is invoked by Git for the initial interactive command.
int writeRebaseSequence(const QString &todoPath);

// Resolve the affected paths while holding the repository write lane.
bool prepareConflictFinish(const WriteTarget &target, const QString &executable, WritePlan &plan);
bool prepareHistoryWrite(const WriteTarget &target, const QString &executable, WritePlan &plan);

} // namespace gitlane
