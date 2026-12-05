#pragma once

#include <QString>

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

// Resolve the affected paths while holding the repository write lane.
bool prepareConflictFinish(const WriteTarget &target, WritePlan &plan);
bool prepareHistoryWrite(const WriteTarget &target, const QString &executable, WritePlan &plan);

} // namespace gitlane
