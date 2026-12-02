#pragma once

#include <QString>

namespace gitlane {

// Keys represent individual worktree paths, including linked worktrees.
bool repositorySidebarVisible(const QString &key);
void saveRepositorySidebarVisible(const QString &key, bool visible);

} // namespace gitlane
