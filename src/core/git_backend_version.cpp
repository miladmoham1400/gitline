#include "git_backend_version.h"

#include <git2.h>

static_assert(LIBGIT2_VERSION_MAJOR == 1 && LIBGIT2_VERSION_MINOR == 9 && LIBGIT2_VERSION_REVISION == 7,
              "GitLane requires libgit2 1.9.7");

namespace gitlane::core {

GitBackendVersion gitBackendVersion()
{
    GitBackendVersion version{};
    git_libgit2_version(&version.major, &version.minor, &version.patch);
    return version;
}

} // namespace gitlane::core
