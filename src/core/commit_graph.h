#pragma once

#include "git_reader.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace gitlane::core {

inline constexpr std::size_t graphPageSize = 2048;

enum class DecorationKind { Head, Local, Remote, Tag, Stash };

struct CommitDecoration
{
    DecorationKind kind;
    std::string label;
};

struct GraphRow
{
    std::string id;
    std::string summary;
    std::size_t lane = 0;
    bool incoming = false;
    std::vector<std::size_t> through;
    // Targets are in Git parent order. The first target carries the first-parent edge.
    std::vector<std::size_t> parentLanes;
    std::vector<CommitDecoration> refs;
};

struct GraphPage
{
    std::size_t offset = 0;
    std::size_t laneCount = 0;
    std::vector<GraphRow> rows;
    bool complete = false;
    bool failed = false;
};

struct GraphWindow
{
    std::vector<std::shared_ptr<const GraphPage>> pages;
    bool complete = false;
    bool failed = false;
};

// Keep this cursor on one worker thread from construction through destruction.
class GraphWalk
{
public:
    explicit GraphWalk(const RepositorySnapshot &snapshot);
    ~GraphWalk();

    std::shared_ptr<const GraphPage> nextPage(std::size_t maxRows = graphPageSize);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace gitlane::core
