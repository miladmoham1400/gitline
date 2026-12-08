#pragma once

#include <QStringList>
#include <QVariantMap>

namespace gitlane {

struct WriteTarget;
struct WritePlan;

struct MaintenanceReview
{
    QString action;
    qint64 cutoff = 0;
    QStringList objects;
    QString error;
};

enum class PruneOutcome { Succeeded, Failed, Restored, RecoveryRequired };

MaintenanceReview reviewMaintenance(const WriteTarget &target, const QString &git,
                                    const QString &action, qint64 cutoff = 0);
bool matchesMaintenanceReview(const WriteTarget &target, const QString &git, const MaintenanceReview &review);
void prepareMaintenanceSteps(WritePlan &plan);
PruneOutcome pruneReviewedObjects(const WriteTarget &target, const QString &git,
                                  const MaintenanceReview &review, QString &backupDirectory);

} // namespace gitlane
