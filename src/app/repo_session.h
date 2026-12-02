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
};

} // namespace gitlane
