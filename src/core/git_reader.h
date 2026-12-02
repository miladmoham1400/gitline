#pragma once

#include <string>

namespace gitlane::core {

enum class HeadState { Branch, Detached, Unborn, Unavailable };

struct RepositoryHead
{
    HeadState state = HeadState::Unavailable;
    std::string name;
    std::string id;
};

// Each call owns its repository and references on the calling thread.
RepositoryHead readHead(const std::string &utf8Path);

} // namespace gitlane::core
