#include "commit_graph.h"

#include "git_reader_private.h"

#include <algorithm>
#include <cassert>
#include <unordered_map>
#include <utility>

namespace gitlane::core {
namespace {

using detail::oidText;

std::size_t freeLane(std::vector<std::string> &lanes)
{
    const auto empty = std::find(lanes.begin(), lanes.end(), std::string());
    if (empty != lanes.end())
        return static_cast<std::size_t>(empty - lanes.begin());
    lanes.emplace_back();
    return lanes.size() - 1;
}

DecorationKind decorationKind(RefKind kind)
{
    switch (kind) {
    case RefKind::Local: return DecorationKind::Local;
    case RefKind::Remote: return DecorationKind::Remote;
    case RefKind::Tag: return DecorationKind::Tag;
    case RefKind::Stash: return DecorationKind::Stash;
    }
    return DecorationKind::Local;
}

} // namespace

struct GraphWalk::State
{
    detail::Libgit2Session library;
    std::unique_ptr<git_repository, decltype(&git_repository_free)> repository{nullptr, git_repository_free};
    std::unique_ptr<git_revwalk, decltype(&git_revwalk_free)> revwalk{nullptr, git_revwalk_free};
    std::unordered_map<std::string, std::vector<CommitDecoration>> decorations;
    std::vector<std::string> lanes;
    std::size_t offset = 0;
    bool complete = false;
    bool failed = false;

    bool start(const RepositorySnapshot &snapshot)
    {
        if (!library.initialized)
            return false;

        git_repository *rawRepository = nullptr;
        if (git_repository_open(&rawRepository, snapshot.directory.c_str()) != 0)
            return false;
        repository.reset(rawRepository);

        git_revwalk *rawWalk = nullptr;
        if (git_revwalk_new(&rawWalk, repository.get()) != 0)
            return false;
        revwalk.reset(rawWalk);
        if (git_revwalk_sorting(revwalk.get(), GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME) != 0)
            return false;

        std::vector<std::string> tips;
        auto decorate = [&](const std::string &id, DecorationKind kind, const std::string &label) {
            if (id.empty())
                return;
            auto [entry, newTip] = decorations.try_emplace(id);
            if (newTip)
                tips.push_back(id);
            entry->second.push_back({kind, label});
        };
        decorate(snapshot.head.id, DecorationKind::Head, "HEAD");
        for (const auto &ref : snapshot.refs)
            decorate(ref.id, decorationKind(ref.kind), ref.name);

        std::sort(tips.begin(), tips.end());
        for (const auto &tip : tips) {
            git_oid oid{};
            if (git_oid_fromstr(&oid, tip.c_str()) != 0 || git_revwalk_push(revwalk.get(), &oid) != 0)
                return false;
        }
        return true;
    }

    GraphRow row(git_commit *commit)
    {
        GraphRow result;
        result.id = oidText(git_commit_id(commit));
        if (const char *summary = git_commit_summary(commit))
            result.summary = summary;

        const auto lane = std::find(lanes.begin(), lanes.end(), result.id);
        result.incoming = lane != lanes.end();
        result.lane = result.incoming ? static_cast<std::size_t>(lane - lanes.begin()) : freeLane(lanes);

        for (std::size_t i = 0; i < lanes.size(); ++i) {
            if (i != result.lane && !lanes[i].empty())
                result.through.push_back(i);
        }
        lanes[result.lane].clear();

        const auto parentCount = git_commit_parentcount(commit);
        for (unsigned int i = 0; i < parentCount; ++i) {
            const auto *oid = git_commit_parent_id(commit, i);
            auto parent = oidText(oid);
            const auto active = std::find(lanes.begin(), lanes.end(), parent);
            std::size_t target;
            if (active != lanes.end()) {
                target = static_cast<std::size_t>(active - lanes.begin());
            } else {
                target = i == 0 && lanes[result.lane].empty() ? result.lane : freeLane(lanes);
                lanes[target] = std::move(parent);
            }
            result.parentLanes.push_back(target);
        }

        while (!lanes.empty() && lanes.back().empty())
            lanes.pop_back();

        if (const auto entry = decorations.find(result.id); entry != decorations.end())
            result.refs = std::move(entry->second);
        return result;
    }
};

GraphWalk::GraphWalk(const RepositorySnapshot &snapshot) : state_(std::make_unique<State>())
{
    state_->failed = !state_->start(snapshot);
}

GraphWalk::~GraphWalk() = default;

std::shared_ptr<const GraphPage> GraphWalk::nextPage(std::size_t maxRows)
{
    assert(maxRows > 0);
    auto page = std::make_shared<GraphPage>();
    page->offset = state_->offset;
    while (!state_->complete && !state_->failed && page->rows.size() < maxRows) {
        git_oid oid{};
        const int next = git_revwalk_next(&oid, state_->revwalk.get());
        if (next != 0) {
            state_->complete = next == GIT_ITEROVER;
            state_->failed = !state_->complete;
            break;
        }

        git_commit *rawCommit = nullptr;
        if (git_commit_lookup(&rawCommit, state_->repository.get(), &oid) != 0) {
            state_->failed = true;
            break;
        }
        const std::unique_ptr<git_commit, decltype(&git_commit_free)> commit(rawCommit, git_commit_free);
        auto row = state_->row(commit.get());
        page->laneCount = std::max({page->laneCount, row.lane + 1, state_->lanes.size()});
        page->rows.push_back(std::move(row));
    }
    state_->offset += page->rows.size();
    page->complete = state_->complete;
    page->failed = state_->failed;
    return page;
}

} // namespace gitlane::core
