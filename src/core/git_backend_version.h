#pragma once

namespace gitlane::core {

struct GitBackendVersion
{
    int major;
    int minor;
    int patch;
};

GitBackendVersion gitBackendVersion();

} // namespace gitlane::core
