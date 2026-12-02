#pragma once

#include "git_reader.h"

#include <QString>

namespace gitlane {

struct RepoSession
{
    int id;
    QString requestedPath;
    bool loading = true;
    bool sidebarVisible = true;
    QString settingsKey;
    std::shared_ptr<const core::RepositorySnapshot> snapshot;
    std::size_t graphPageIndex = 0;
    bool graphPending = false;
};

} // namespace gitlane
