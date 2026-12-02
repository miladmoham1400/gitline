#include "git_reader.h"

#include <git2.h>

#include <array>
#include <memory>
#include <string_view>

namespace gitlane::core {
namespace {

class Libgit2Session
{
public:
    Libgit2Session() : initialized(git_libgit2_init() >= 0) {}
    ~Libgit2Session() { if (initialized) git_libgit2_shutdown(); }

    const bool initialized;
};

} // namespace

RepositoryHead readHead(const std::string &utf8Path)
{
    Libgit2Session session;
    if (!session.initialized)
        return {};

    git_repository *rawRepository = nullptr;
    if (git_repository_open(&rawRepository, utf8Path.c_str()) != 0)
        return {};

    const std::unique_ptr<git_repository, decltype(&git_repository_free)>
        repository(rawRepository, git_repository_free);
    git_reference *rawHead = nullptr;
    const int result = git_repository_head(&rawHead, repository.get());
    if (result == GIT_EUNBORNBRANCH) {
        if (git_reference_lookup(&rawHead, repository.get(), "HEAD") != 0)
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
    const auto *oid = git_reference_target(head.get());
    if (!oid)
        return {};

    std::array<char, GIT_OID_MAX_HEXSIZE + 1> hex{};
    git_oid_tostr(hex.data(), hex.size(), oid);
    const bool branch = git_reference_is_branch(head.get());
    return {branch ? HeadState::Branch : HeadState::Detached,
            branch ? git_reference_shorthand(head.get()) : "", hex.data()};
}

} // namespace gitlane::core
