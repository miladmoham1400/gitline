#pragma once

#include "git_reader.h"
#include "git_write_queue.h"

#include <QString>

#include <atomic>

namespace gitlane {
namespace core { struct CommitDetails; }

struct RepoSession
{
    int id;
    QString requestedPath;
    bool loading = true;
    bool sidebarVisible = true;
    QString settingsKey;
    WriteTarget writeTarget;
    std::shared_ptr<const core::RepositorySnapshot> snapshot;
    std::size_t graphPageIndex = 0;
    bool graphPending = false;
    unsigned graphGeneration = 0;
    bool statusFailed = false;
    QString selectedCommit;
    bool detailsPending = false;
    std::shared_ptr<const core::CommitDetails> details;
    std::shared_ptr<std::atomic_uint> detailGeneration = std::make_shared<std::atomic_uint>(0);
};

} // namespace gitlane
