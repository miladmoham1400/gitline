#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gitlane::core {

enum StatusChange : unsigned {
    Added = 1u << 0,
    Modified = 1u << 1,
    Deleted = 1u << 2,
    Renamed = 1u << 3,
    TypeChanged = 1u << 4,
    Conflicted = 1u << 5
};

struct WorkingFileStatus
{
    unsigned staged = 0;
    unsigned unstaged = 0;
};

struct WorkingTreeStatus
{
    std::map<std::string, WorkingFileStatus> files;
};

std::shared_ptr<const WorkingTreeStatus> readWorkingStatus(
    const std::string &directory, const WorkingTreeStatus *baseline = nullptr,
    const std::vector<std::string> &paths = {});

} // namespace gitlane::core
