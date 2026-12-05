#include "git_reader.h"

#include "git_reader_private.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace gitlane::core {
namespace {

using detail::oidText;

RepositoryHead readHead(git_repository *repository)
{
    git_reference *rawHead = nullptr;
    const int result = git_repository_head(&rawHead, repository);
    if (result == GIT_EUNBORNBRANCH) {
        if (git_reference_lookup(&rawHead, repository, "HEAD") != 0)
            return {HeadState::Unborn, {}, {}};

        const std::unique_ptr<git_reference, decltype(&git_reference_free)>
            symbolicHead(rawHead, git_reference_free);
        const char *target = git_reference_symbolic_target(symbolicHead.get());
        constexpr std::string_view prefix("refs/heads/");
        std::string_view name = target ? target : "";
        if (name.substr(0, prefix.size()) == prefix)
            name.remove_prefix(prefix.size());
        return {HeadState::Unborn, std::string(name), {}};
    }
    if (result != 0)
        return {};

    const std::unique_ptr<git_reference, decltype(&git_reference_free)>
        head(rawHead, git_reference_free);
    auto id = oidText(git_reference_target(head.get()));
    if (id.empty())
        return {};
    const bool branch = git_reference_is_branch(head.get());
    RepositoryHead snapshotHead{branch ? HeadState::Branch : HeadState::Detached,
                          branch ? git_reference_shorthand(head.get()) : "", std::move(id)};
    if (branch) {
        git_buf remote = GIT_BUF_INIT;
        git_buf merge = GIT_BUF_INIT;
        const auto *fullName = git_reference_name(head.get());
        if (git_branch_upstream_remote(&remote, repository, fullName) == 0
            && git_branch_upstream_merge(&merge, repository, fullName) == 0) {
            constexpr std::string_view prefix("refs/heads/");
            std::string_view upstream(merge.ptr, merge.size);
            if (upstream.substr(0, prefix.size()) == prefix) {
                snapshotHead.upstreamRemote.assign(remote.ptr, remote.size);
                snapshotHead.upstreamBranch = upstream.substr(prefix.size());
            }
        }
        git_buf_dispose(&remote);
        git_buf_dispose(&merge);
    }
    return snapshotHead;
}

bool readRefs(git_repository *repository, std::vector<RepositoryRef> &refs)
{
    git_reference_iterator *rawIterator = nullptr;
    if (git_reference_iterator_new(&rawIterator, repository) != 0)
        return false;
    const std::unique_ptr<git_reference_iterator, decltype(&git_reference_iterator_free)>
        iterator(rawIterator, git_reference_iterator_free);

    git_reference *rawRef = nullptr;
    int result = 0;
    while ((result = git_reference_next(&rawRef, iterator.get())) == 0) {
        const std::unique_ptr<git_reference, decltype(&git_reference_free)>
            ref(rawRef, git_reference_free);
        if (git_reference_type(ref.get()) == GIT_REFERENCE_SYMBOLIC)
            continue;

        RefKind kind;
        if (git_reference_is_branch(ref.get()))
            kind = RefKind::Local;
        else if (git_reference_is_remote(ref.get()))
            kind = RefKind::Remote;
        else if (git_reference_is_tag(ref.get()))
            kind = RefKind::Tag;
        else
            continue;

        std::string targetId;
        if (kind == RefKind::Tag) {
            git_object *rawTarget = nullptr;
            if (git_reference_peel(&rawTarget, ref.get(), GIT_OBJECT_COMMIT) == 0) {
                const std::unique_ptr<git_object, decltype(&git_object_free)> target(rawTarget, git_object_free);
                targetId = oidText(git_object_id(target.get()));
            }
        } else {
            targetId = oidText(git_reference_target(ref.get()));
        }
        refs.push_back({kind, git_reference_shorthand(ref.get()), std::move(targetId),
                        oidText(git_reference_target(ref.get()))});
    }
    if (result != GIT_ITEROVER)
        return false;

    std::sort(refs.begin(), refs.end(), [](const RepositoryRef &a, const RepositoryRef &b) {
        return a.kind == b.kind ? a.name < b.name : a.kind < b.kind;
    });
    const auto appendStash = [](size_t index, const char *message, const git_oid *oid, void *data) {
        auto &refs = *static_cast<std::vector<RepositoryRef> *>(data);
        std::string name = "stash@{" + std::to_string(index) + "}";
        if (message && *message)
            name += " " + std::string(message);
        refs.push_back({RefKind::Stash, std::move(name), oidText(oid)});
        return 0;
    };
    return git_stash_foreach(repository, appendStash, &refs) == 0;
}

RepositoryOperation operation(git_repository *repository)
{
    switch (git_repository_state(repository)) {
    case GIT_REPOSITORY_STATE_NONE:
        return RepositoryOperation::None;
    case GIT_REPOSITORY_STATE_MERGE:
        return RepositoryOperation::Merge;
    case GIT_REPOSITORY_STATE_REBASE:
    case GIT_REPOSITORY_STATE_REBASE_INTERACTIVE:
    case GIT_REPOSITORY_STATE_REBASE_MERGE:
        return RepositoryOperation::Rebase;
    case GIT_REPOSITORY_STATE_CHERRYPICK:
    case GIT_REPOSITORY_STATE_CHERRYPICK_SEQUENCE:
        return RepositoryOperation::CherryPick;
    case GIT_REPOSITORY_STATE_REVERT:
    case GIT_REPOSITORY_STATE_REVERT_SEQUENCE:
        return RepositoryOperation::Revert;
    default:
        return RepositoryOperation::Other;
    }
}

} // namespace

std::shared_ptr<const RepositorySnapshot> readRepository(
    const std::string &utf8Path, const RepositorySnapshot *previous, bool refreshHead, bool refreshRefs)
{
    detail::Libgit2Session session;
    if (!session.initialized)
        return {};

    git_repository *rawRepository = nullptr;
    if (git_repository_open(&rawRepository, utf8Path.c_str()) != 0)
        return {};

    const std::unique_ptr<git_repository, decltype(&git_repository_free)>
        repository(rawRepository, git_repository_free);
    auto snapshot = previous ? std::make_shared<RepositorySnapshot>(*previous)
                             : std::make_shared<RepositorySnapshot>();
    if (refreshHead) {
        snapshot->head = readHead(repository.get());
        if (snapshot->head.state == HeadState::Unavailable)
            return {};
        snapshot->operation = operation(repository.get());
    }
    if (refreshRefs) {
        snapshot->refs.clear();
        if (!readRefs(repository.get(), snapshot->refs))
            return {};
        git_strarray remotes{};
        snapshot->remotes.clear();
        if (git_remote_list(&remotes, repository.get()) == 0)
            for (std::size_t i = 0; i < remotes.count; ++i)
                snapshot->remotes.emplace_back(remotes.strings[i]);
        git_strarray_dispose(&remotes);
    }

    const char *workDirectory = git_repository_workdir(repository.get());
    snapshot->directory = workDirectory ? workDirectory : git_repository_path(repository.get());
    snapshot->gitDirectory = git_repository_path(repository.get());
    snapshot->commonDirectory = git_repository_commondir(repository.get());
    snapshot->bare = git_repository_is_bare(repository.get());
    return snapshot;
}

bool hasRemote(const std::string &directory, const std::string &name)
{
    detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!lib.initialized || git_repository_open(&raw, directory.c_str()) != 0)
        return false;
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repository(raw, git_repository_free);
    git_remote *remote = nullptr;
    if (git_remote_lookup(&remote, raw, name.c_str()) != 0)
        return false;
    git_remote_free(remote);
    return true;
}

bool validLocalRefName(const std::string &name, bool tag)
{
    detail::Libgit2Session lib;
    if (!lib.initialized || name.empty() || name.front() == '-' || name.find('\0') != std::string::npos
        || (!tag && name == "HEAD"))
        return false;
    int valid = 0;
    const auto full = (tag ? "refs/tags/" : "refs/heads/") + name;
    return git_reference_name_is_valid(&valid, full.c_str()) == 0 && valid;
}

std::string readCommitTemplatePath(const std::string &directory)
{
    detail::Libgit2Session session;
    git_repository *raw = nullptr;
    if (!session.initialized || git_repository_open(&raw, directory.c_str()) != 0)
        return {};
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repository(raw, git_repository_free);
    git_config *configRaw = nullptr;
    if (git_repository_config_snapshot(&configRaw, raw) != 0)
        return {};
    const std::unique_ptr<git_config, decltype(&git_config_free)> config(configRaw, git_config_free);
    git_buf path = GIT_BUF_INIT;
    const auto result = git_config_get_path(&path, config.get(), "commit.template") == 0
        ? std::string(path.ptr, path.size) : std::string{};
    git_buf_dispose(&path);
    return result;
}

std::string readCommitMessage(const std::string &directory, const std::string &id)
{
    detail::Libgit2Session session;
    git_repository *raw = nullptr;
    git_oid oid{};
    if (!session.initialized || git_oid_fromstr(&oid, id.c_str()) != 0
        || git_repository_open(&raw, directory.c_str()) != 0)
        return {};
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repository(raw, git_repository_free);
    git_commit *commitRaw = nullptr;
    if (git_commit_lookup(&commitRaw, raw, &oid) != 0)
        return {};
    const std::unique_ptr<git_commit, decltype(&git_commit_free)> commit(commitRaw, git_commit_free);
    const auto *message = git_commit_message(commit.get());
    return message ? message : "";
}

} // namespace gitlane::core
