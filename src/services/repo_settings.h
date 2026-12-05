#pragma once

#include <QString>
#include <QStringList>

namespace gitlane {

// Keys represent individual worktree paths, including linked worktrees.
bool repositorySidebarVisible(const QString &key);
void saveRepositorySidebarVisible(const QString &key, bool visible);

QStringList repositoryRefPreference(const QString &key, const QString &name);
void saveRepositoryRefPreference(const QString &key, const QString &name, const QStringList &values);

} // namespace gitlane
