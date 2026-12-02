#pragma once

#include <git2.h>

#include <array>
#include <string>

namespace gitlane::core::detail {

class Libgit2Session
{
public:
    Libgit2Session() : initialized(git_libgit2_init() >= 0) {}
    ~Libgit2Session() { if (initialized) git_libgit2_shutdown(); }

    Libgit2Session(const Libgit2Session &) = delete;
    Libgit2Session &operator=(const Libgit2Session &) = delete;

    const bool initialized;
};

inline std::string oidText(const git_oid *oid)
{
    if (!oid)
        return {};
    std::array<char, GIT_OID_MAX_HEXSIZE + 1> hex{};
    git_oid_tostr(hex.data(), hex.size(), oid);
    return hex.data();
}

} // namespace gitlane::core::detail
