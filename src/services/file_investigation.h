#pragma once

#include <QVariantMap>

namespace gitlane {

struct WriteTarget;
bool validInvestigationPath(const QString &path);
QVariantMap investigateFile(const WriteTarget &target, const QString &git, const QString &mode,
                            const QString &revision, const QString &path);

} // namespace gitlane
