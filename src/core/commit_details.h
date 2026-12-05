#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gitlane::core {

enum class ChangeKind { Directory, Added, Deleted, Modified, Renamed, Copied, TypeChanged };

struct ChangedPath
{
    std::string name;
    std::string path;
    std::string previousPath;
    ChangeKind kind;
    int depth;
    std::size_t subtreeEnd;
};

struct CommitDetails
{
    std::string id;
    std::string comparisonBase;
    std::string author;
    std::string email;
    std::string message;
    std::vector<std::string> parents;
    std::int64_t authorSeconds = 0;
    int authorOffsetMinutes = 0;
    bool filesAvailable = false;
    std::size_t fileCount = 0;
    std::vector<ChangedPath> paths;
};

std::shared_ptr<const CommitDetails> readCommitDetails(const std::string &directory, const std::string &id,
                                                      const std::string &baseId = {});

} // namespace gitlane::core
