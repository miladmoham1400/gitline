#include "commit_graph.h"

#include "git_reader_private.h"

#include <algorithm>
#include <cassert>
#include <iterator>
#include <string_view>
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

char asciiLower(char value)
{
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
}

bool containsText(const char *text, const std::string &wanted)
{
    if (!text)
        return false;
    const std::string_view input(text);
    return std::search(input.begin(), input.end(), wanted.begin(), wanted.end(), [](char a, char b) {
        return asciiLower(a) == asciiLower(b);
    }) != input.end();
}

std::string pathIdentity(git_commit *commit, const std::string &path)
{
    git_tree *raw = nullptr;
    if (git_commit_tree(&raw, commit) != 0)
        return {};
    const std::unique_ptr<git_tree, decltype(&git_tree_free)> tree(raw, git_tree_free);
    git_tree_entry *entry = nullptr;
    if (git_tree_entry_bypath(&entry, tree.get(), path.c_str()) != 0)
        return {};
    const std::unique_ptr<git_tree_entry, decltype(&git_tree_entry_free)> item(entry, git_tree_entry_free);
    return oidText(git_tree_entry_id(item.get())) + ':' + std::to_string(git_tree_entry_filemode(item.get()));
}

bool matches(git_commit *commit, const SearchQuery &query)
{
    switch (query.field) {
    case SearchField::Message:
        return containsText(git_commit_message(commit), query.text);
    case SearchField::Author: {
        const auto *author = git_commit_author(commit);
        return author && (containsText(author->name, query.text) || containsText(author->email, query.text));
    }
    case SearchField::Sha: {
        const auto id = oidText(git_commit_id(commit));
        return id.size() >= query.text.size() && std::equal(query.text.begin(), query.text.end(), id.begin(),
            [](char a, char b) { return asciiLower(a) == b; });
    }
    case SearchField::Date:
        return git_commit_time(commit) >= query.start && git_commit_time(commit) < query.end;
    case SearchField::Path: {
        const auto current = pathIdentity(commit, query.text);
        if (!git_commit_parentcount(commit)) {
            const char *header = git_commit_raw_header(commit);
            return !current.empty() && (!header || std::string_view(header).find("\nparent ") == std::string_view::npos);
        }
        git_commit *parent = nullptr;
        if (git_commit_parent(&parent, commit, 0) != 0)
            return false;
        const std::unique_ptr<git_commit, decltype(&git_commit_free)> base(parent, git_commit_free);
        return current != pathIdentity(base.get(), query.text);
    }
    }
    return false;
}

} // namespace

struct GraphWalk::State
{
    detail::Libgit2Session library;
    std::unique_ptr<git_repository, decltype(&git_repository_free)> repository{nullptr, git_repository_free};
    std::unique_ptr<git_revwalk, decltype(&git_revwalk_free)> revwalk{nullptr, git_revwalk_free};
    std::unordered_map<std::string, std::vector<CommitDecoration>> decorations;
    std::vector<std::string> lanes;
    std::optional<SearchQuery> search;
    std::size_t offset = 0;
    NextCommit indexedOrder;
    std::vector<std::string> tips;
    std::optional<git_oid> linearTip;
    std::size_t linearPrefix = 0;

    int next(git_oid &oid)
    {
        if (indexedOrder) {
            std::string id;
            const auto result = indexedOrder(id);
            if (result == 0)
                return GIT_ITEROVER;
            if (result > 0)
                return git_oid_fromstr(&oid, id.c_str());
            if (offset > 0)
                return -1;
            indexedOrder = {};
        }
        if (linearTip) {
            oid = *linearTip;
            return 0;
        }
        if (!revwalk) {
            if (!startWalk())
                return -1;
            // A sole tip and its single-parent prefix always precede the rest.
            // Resume the exact walk after those already emitted commits.
            for (std::size_t i = 0; i < linearPrefix; ++i)
                if (git_revwalk_next(&oid, revwalk.get()) != 0)
                    return -1;
        }
        return git_revwalk_next(&oid, revwalk.get());
    }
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
        if (search && !snapshot.head.id.empty()) {
            // libgit2 prepends tips; submit HEAD last to examine it first.
            const auto head = std::find(tips.begin(), tips.end(), snapshot.head.id);
            std::rotate(head, std::next(head), tips.end());
        }
        if (!search && tips.size() == 1) {
            linearTip.emplace();
            return git_oid_fromstr(&*linearTip, tips.front().c_str()) == 0;
        }
        return true;
    }

    bool startWalk()
    {
        git_revwalk *rawWalk = nullptr;
        if (git_revwalk_new(&rawWalk, repository.get()) != 0)
            return false;
        revwalk.reset(rawWalk);
        // Sorted libgit2 walks prepare the entire ancestry on their first step.
        if (!search && git_revwalk_sorting(revwalk.get(), GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME) != 0)
            return false;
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

        if (const auto entry = decorations.find(result.id); entry != decorations.end())
            result.refs = std::move(entry->second);
        if (search) {
            for (unsigned int i = 0; i < git_commit_parentcount(commit); ++i)
                result.ancestry.push_back(oidText(git_commit_parent_id(commit, i)));
            return result;
        }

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

        return result;
    }
};

GraphWalk::GraphWalk(const RepositorySnapshot &snapshot, std::optional<SearchQuery> search) : state_(std::make_unique<State>())
{
    state_->search = std::move(search);
    state_->failed = !state_->start(snapshot);
}

GraphWalk::~GraphWalk() = default;

void GraphWalk::useIndexedOrder(NextCommit next)
{
    assert(state_->offset == 0 && !state_->search);
    state_->indexedOrder = std::move(next);
}

std::shared_ptr<const GraphPage> GraphWalk::nextPage(std::size_t maxRows, std::size_t scanLimit)
{
    assert(maxRows > 0);
    auto page = std::make_shared<GraphPage>();
    page->offset = state_->offset;
    for (std::size_t scanned = 0; (!scanLimit || scanned < scanLimit) && !state_->complete && !state_->failed
         && page->rows.size() < maxRows; ++scanned) {
        git_oid oid{};
        const int next = state_->next(oid);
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
        if (state_->linearTip) {
            ++state_->linearPrefix;
            const auto parents = git_commit_parentcount(commit.get());
            state_->linearTip.reset();
            if (parents == 1)
                state_->linearTip = *git_commit_parent_id(commit.get(), 0);
            else if (parents == 0)
                state_->complete = true;
        }
        if (state_->search && !matches(commit.get(), *state_->search))
            continue;
        auto row = state_->row(commit.get());
        page->laneCount = std::max({page->laneCount, row.lane + 1, state_->lanes.size()});
        page->rows.push_back(std::move(row));
        if (state_->search && state_->search->field == SearchField::Sha
            && state_->search->text.size() == GIT_OID_SHA1_HEXSIZE)
            state_->complete = true;
    }
    state_->offset += page->rows.size();
    page->complete = state_->complete;
    page->failed = state_->failed;
    return page;
}

} // namespace gitlane::core
