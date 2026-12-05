#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace gitlane::core {

enum class Whitespace { Exact, IgnoreAmount, IgnoreAll };
enum class DiffState { Unavailable, Text, Binary, Large };

struct DiffSide
{
    std::string id;
    std::size_t size = 0;
    std::string imageBytes;
};

struct DiffLine
{
    char origin;
    int oldNumber;
    int newNumber;
    std::string text;
};

struct DiffHunk
{
    std::string header;
    std::vector<DiffLine> lines;
};

struct FileDiff
{
    DiffState state = DiffState::Unavailable;
    DiffSide before;
    DiffSide after;
    bool truncated = false;
    std::vector<DiffHunk> hunks;
};

// An empty path represents a missing side of an addition or deletion.
FileDiff readFileDiff(const std::string &directory, const std::string &commitId,
                      const std::string &oldPath, const std::string &newPath, Whitespace whitespace,
                      const std::string &baseId = {});

} // namespace gitlane::core
