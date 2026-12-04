#pragma once

namespace gitlane {

enum RefreshScope : unsigned { Head = 1u, Refs = 2u, Index = 4u, Worktree = 8u, All = 15u };

} // namespace gitlane
