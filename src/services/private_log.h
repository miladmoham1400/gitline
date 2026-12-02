#pragma once

#include <QDebug>

namespace gitlane {

// Only fixed diagnostic messages are accepted. Paths, process output, command
// arguments, environments and settings contents cannot enter this API.
enum class GitLogEvent { ProcessUnavailable, RepositoryUnavailable, SettingsInvalid };

inline void logGitEvent(GitLogEvent event)
{
    switch (event) {
    case GitLogEvent::ProcessUnavailable:
        qInfo("GitLane: Git process unavailable");
        break;
    case GitLogEvent::RepositoryUnavailable:
        qInfo("GitLane: repository HEAD unavailable");
        break;
    case GitLogEvent::SettingsInvalid:
        qInfo("GitLane: Git settings could not be read");
        break;
    }
}

} // namespace gitlane
