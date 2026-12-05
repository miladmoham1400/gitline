#include "commit_details.h"

#include "git_reader_private.h"

#include <map>
#include <string_view>
#include <utility>

namespace gitlane::core {
namespace {

using detail::oidText;

ChangeKind changeKind(git_delta_t delta)
{
    switch (delta) {
    case GIT_DELTA_ADDED: return ChangeKind::Added;
    case GIT_DELTA_DELETED: return ChangeKind::Deleted;
    case GIT_DELTA_RENAMED: return ChangeKind::Renamed;
    case GIT_DELTA_COPIED: return ChangeKind::Copied;
    case GIT_DELTA_TYPECHANGE: return ChangeKind::TypeChanged;
    default: return ChangeKind::Modified;
    }
}

struct Folder
{
    std::map<std::string, Folder, std::less<>> folders;
    std::map<std::string, ChangedPath, std::less<>> files;
};

void addChange(Folder &root, const git_diff_delta &delta)
{
    const ChangeKind kind = changeKind(delta.status);
    const char *path = kind == ChangeKind::Deleted ? delta.old_file.path : delta.new_file.path;
    if (!path || !*path)
        return;

    Folder *folder = &root;
    std::string_view remainder(path);
    auto slash = remainder.find('/');
    while (slash != std::string_view::npos) {
        folder = &folder->folders[std::string(remainder.substr(0, slash))];
        remainder.remove_prefix(slash + 1);
        slash = remainder.find('/');
    }
    const auto name = std::string(remainder);
    const char *old = (kind == ChangeKind::Renamed || kind == ChangeKind::Copied) ? delta.old_file.path : nullptr;
    folder->files.insert_or_assign(name, ChangedPath{name, path, old ? old : "", kind, 0, 0});
}

void flattenFolder(Folder &folder, const std::string &prefix, int depth, CommitDetails &details)
{
    for (auto &[name, child] : folder.folders) {
        const auto row = details.paths.size();
        const auto path = prefix + name;
        details.paths.push_back({name, path, {}, ChangeKind::Directory, depth, 0});
        flattenFolder(child, path + '/', depth + 1, details);
        details.paths[row].subtreeEnd = details.paths.size();
    }
    for (auto &[name, file] : folder.files) {
        file.depth = depth;
        file.subtreeEnd = details.paths.size() + 1;
        details.paths.push_back(std::move(file));
        ++details.fileCount;
    }
}

void readChangedFiles(git_repository *repository, git_commit *commit, git_commit *comparison, CommitDetails &details)
{
    git_tree *rawTree = nullptr;
    if (git_commit_tree(&rawTree, commit) != 0)
        return;
    const std::unique_ptr<git_tree, decltype(&git_tree_free)> tree(rawTree, git_tree_free);
    std::unique_ptr<git_commit, decltype(&git_commit_free)> parent(nullptr, git_commit_free);
    if (!comparison && git_commit_parentcount(commit) > 0) {
        git_commit *rawParent = nullptr;
        if (git_commit_parent(&rawParent, commit, 0) != 0)
            return;
        parent.reset(rawParent);
        comparison = parent.get();
    } else if (!comparison) {
        const char *header = git_commit_raw_header(commit);
        if (header && std::string_view(header).find("\nparent ") != std::string_view::npos)
            return;
    }
    git_tree *rawBase = nullptr;
    if (comparison && git_commit_tree(&rawBase, comparison) != 0)
        return;
    const std::unique_ptr<git_tree, decltype(&git_tree_free)> base(rawBase, git_tree_free);

    git_diff_options options = GIT_DIFF_OPTIONS_INIT;
    options.flags |= GIT_DIFF_INCLUDE_TYPECHANGE;
    git_diff *rawDiff = nullptr;
    if (git_diff_tree_to_tree(&rawDiff, repository, base.get(), tree.get(), &options) != 0)
        return;
    const std::unique_ptr<git_diff, decltype(&git_diff_free)> diff(rawDiff, git_diff_free);
    git_diff_find_options similarity = GIT_DIFF_FIND_OPTIONS_INIT;
    similarity.flags = GIT_DIFF_FIND_RENAMES;
    if (git_diff_find_similar(diff.get(), &similarity) != 0)
        return;

    Folder root;
    for (std::size_t i = 0; i < git_diff_num_deltas(diff.get()); ++i)
        addChange(root, *git_diff_get_delta(diff.get(), i));
    flattenFolder(root, {}, 0, details);
    details.filesAvailable = true;
}

} // namespace

std::shared_ptr<const CommitDetails> readCommitDetails(const std::string &directory, const std::string &id,
                                                      const std::string &baseId)
{
    detail::Libgit2Session library;
    git_oid oid{};
    if (!library.initialized || id.size() != GIT_OID_SHA1_HEXSIZE || git_oid_fromstr(&oid, id.c_str()) != 0)
        return {};

    git_repository *rawRepository = nullptr;
    if (git_repository_open(&rawRepository, directory.c_str()) != 0)
        return {};
    const std::unique_ptr<git_repository, decltype(&git_repository_free)>
        repository(rawRepository, git_repository_free);

    git_commit *rawCommit = nullptr;
    if (git_commit_lookup(&rawCommit, repository.get(), &oid) != 0)
        return {};
    const std::unique_ptr<git_commit, decltype(&git_commit_free)> commit(rawCommit, git_commit_free);

    auto details = std::make_shared<CommitDetails>();
    details->id = oidText(git_commit_id(commit.get()));
    if (const auto *author = git_commit_author(commit.get())) {
        details->author = author->name ? author->name : "";
        details->email = author->email ? author->email : "";
        details->authorSeconds = author->when.time;
        details->authorOffsetMinutes = author->when.offset;
    }
    if (const char *message = git_commit_message(commit.get()))
        details->message = message;
    for (unsigned int i = 0; i < git_commit_parentcount(commit.get()); ++i)
        details->parents.push_back(oidText(git_commit_parent_id(commit.get(), i)));
    git_commit *rawBase = nullptr;
    if (!baseId.empty() && (baseId.size() != GIT_OID_SHA1_HEXSIZE || git_oid_fromstr(&oid, baseId.c_str()) != 0
        || git_commit_lookup(&rawBase, repository.get(), &oid) != 0))
        return {};
    const std::unique_ptr<git_commit, decltype(&git_commit_free)> base(rawBase, git_commit_free);
    details->comparisonBase = baseId;
    readChangedFiles(repository.get(), commit.get(), base.get(), *details);
    return details;
}

} // namespace gitlane::core
