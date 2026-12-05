#pragma once

#include <QString>
#include <QVariantMap>

namespace gitlane {

struct WritePlan;
struct WriteTarget;

struct RepositoryAction
{
    QString action;
    QString value;
    QString option;
    bool flag = false;
};

QVariantMap readRepositoryTools(const WriteTarget &target, const QString &executable, bool worktree, bool sparse);
bool prepareRepositoryAction(const WriteTarget &target, const QString &executable, WritePlan &plan);
bool repositoryActionNeedsRecovery(const QString &action);

} // namespace gitlane
