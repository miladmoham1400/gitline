#include "working_status.h"

#include "git_reader_private.h"

#include <utility>

namespace gitlane::core {
namespace {

WorkingFileStatus decode(unsigned status)
{
    WorkingFileStatus result;
    for (const auto &flag : {std::pair{GIT_STATUS_INDEX_NEW, Added},
                             std::pair{GIT_STATUS_INDEX_MODIFIED, Modified},
                             std::pair{GIT_STATUS_INDEX_DELETED, Deleted},
                             std::pair{GIT_STATUS_INDEX_RENAMED, Renamed},
                             std::pair{GIT_STATUS_INDEX_TYPECHANGE, TypeChanged}})
        if (status & flag.first)
            result.staged |= flag.second;
    for (const auto &flag : {std::pair{GIT_STATUS_WT_NEW, Added},
                             std::pair{GIT_STATUS_WT_MODIFIED, Modified},
                             std::pair{GIT_STATUS_WT_DELETED, Deleted},
                             std::pair{GIT_STATUS_WT_RENAMED, Renamed},
                             std::pair{GIT_STATUS_WT_TYPECHANGE, TypeChanged}})
        if (status & flag.first)
            result.unstaged |= flag.second;
    if (status & GIT_STATUS_CONFLICTED) {
        result.staged |= Conflicted;
        result.unstaged |= Conflicted;
    }
    return result;
}

int collect(const char *path, unsigned status, void *target)
{
    const auto decoded = decode(status);
    if (decoded.staged || decoded.unstaged)
        static_cast<WorkingTreeStatus *>(target)->files.insert_or_assign(path, decoded);
    return 0;
}

} // namespace

std::shared_ptr<const WorkingTreeStatus> readWorkingStatus(
    const std::string &directory, const WorkingTreeStatus *baseline,
    const std::vector<std::string> &paths)
{
    detail::Libgit2Session session;
    git_repository *raw = nullptr;
    if (!session.initialized || git_repository_open(&raw, directory.c_str()) != 0)
        return {};
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repository(raw, git_repository_free);
    auto result = std::make_shared<WorkingTreeStatus>();
    if (git_repository_is_bare(repository.get()))
        return result;

    git_status_options options = GIT_STATUS_OPTIONS_INIT;
    options.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED | GIT_STATUS_OPT_RECURSE_UNTRACKED_DIRS;
    if (baseline && !paths.empty()) {
        result->files = baseline->files;
        auto limited = options;
        limited.flags |= GIT_STATUS_OPT_DISABLE_PATHSPEC_MATCH;
        std::vector<char *> pathspec;
        pathspec.reserve(paths.size());
        for (const auto &path : paths) {
            result->files.erase(path);
            pathspec.push_back(const_cast<char *>(path.c_str()));
        }
        limited.pathspec = {pathspec.data(), pathspec.size()};
        if (git_status_foreach_ext(repository.get(), &limited, collect, result.get()) == 0)
            return result;
        result->files.clear();
    }
    if (git_status_foreach_ext(repository.get(), &options, collect, result.get()) != 0)
        return {};
    return result;
}

} // namespace gitlane::core
