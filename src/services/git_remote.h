#pragma once

#include "git_write_queue.h"

namespace gitlane {

enum class RemoteAction { Fetch, Pull, Push, ForcePush };

WritePlan remotePlan(RemoteAction action, const QString &remote, const QString &branch,
                     const ExpectedWriteHead &source, const QString &lease = {});
bool validCloneSource(const QString &source);
WritePlan clonePlan(const QString &source, const QString &destination);

} // namespace gitlane
