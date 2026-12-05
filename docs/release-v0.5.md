# GitLane v0.5 Linux release candidate

Version `0.5.0` is the local workflow milestone. The Linux x86_64 candidate was built from source revision `2512ec6d4f2d29593cdc11f0148ecffea5810f93`. GL-034 owns Windows NSIS and portable ZIP verification and publication of the complete milestone.

## Release notes

- **History and branches.** Merge, cherry-pick, revert, soft/mixed/hard reset, range diffs, and standard or interactive rebase. The interactive planner supports reordering, rewording, squash, and fixup.
- **Conflict resolution and recovery.** Three-way text resolution, manual edits, binary side selection, and recognized rename groups. The Recovery panel reviews local journals, detects external state changes, and resumes interrupted restores after approval.
- **Repository tools.** Stash push/apply/pop/drop, linked worktree management, submodule initialization and updates, cone-mode sparse checkout, and optional Git LFS pattern management and cache fetch.
- **Productivity.** Git Flow helpers, rename-following file history, line blame, a keyboard command palette, custom shortcuts, themes, and profiles with per-worktree overrides.

Install system Git **2.43 or later** for Git commands, hooks, and remote operations. Git LFS features also require a separate Git LFS installation. The AppImage bundles the Qt and libgit2 runtimes. See the [productivity workflow](productivity.md) and [repository tools](repository-tools.md) for entry points.

## Linux artifact and size

| Measurement | Linux v0.1 | Linux v0.5 | Change | Cap |
| --- | ---: | ---: | ---: | ---: |
| AppImage download bytes | 23,194,104 | 23,403,000 | +208,896 (+0.90%) | 25,165,824 |
| Extracted payload bytes | 61,333,242 | 61,820,666 | +487,424 (+0.79%) | 68,157,440 |

Both artifacts use the [same AppImage measurement procedure](package-size.md). The v0.1 reference is the [verified Linux candidate](release-v0.1.md).

- File — `GitLane-0.5.0-linux-x86_64.AppImage`
- SHA-256 — `507b5d93e68a44de121bf040aa87feea7d1cabc4f9d662aaa58abd97c9e23da2`
- Local artifact and reports — `build/gl024/package/`, including `SHA256SUMS.linux` and `size-report.txt`

## Verification

- **Release build.** Ubuntu 26.04.1 x86_64 with GCC 15.2, Qt 5.14.2, and libgit2 1.9.7. All 45 Core and 38 Qt Quick checks passed. The Core run exercised real Git fixtures, optional Git LFS 3.7.1, and all 10,000-file refresh scenarios within the 100 ms execution budget.
- **Packaged startup and repositories.** The exact AppImage printed `GitLane 0.5.0` and passed offscreen and Xvfb/xcb startup and repository smoke in isolated Ubuntu Base 24.04.5 x86_64 userspace with Git 2.43.0 and without the Qt or libgit2 SDK. Smoke covered unborn and detached HEAD, Unicode paths, linked worktrees, unavailable Git, paged history, and shallow history. The compact light staging preview rendered under Xvfb.
- **Packaged everyday workflows.** In the same SDK-free Ubuntu 24.04 environment under Xvfb/xcb, used the keyboard palette to navigate, staged and committed a file, stashed and applied a change, and undid the stash application. Native Git and file contents confirmed the expected index, commit, stash, and working tree. Opened File History and Blame, changed the high-contrast preference, and verified the profile persisted after a normal app restart. Local evidence is under `build/gl024/clean-results/`.
- **Package inspection.** Verified SHA-256, extracted the exact AppImage, measured its regular-file payload directly, and compared the seven included notices against the collected originals. The application executable contains no build SDK runpath.

To reproduce, check out the candidate source revision and build Release using [AGENTS.md](../AGENTS.md). Collect Linux notices and package with the same pinned runtime and compression settings:

    python3 tools/collect-release-notices.py linux build/linux-notices
    tools/package-appimage.sh build/bin/gitlane build/package build/linux-notices
    mv build/package/GitLane-x86_64.AppImage build/package/GitLane-0.5.0-linux-x86_64.AppImage

Run `--version`, `--smoke`, and `tests/smoke_repository.py` against the AppImage in a clean Ubuntu 24.04 environment with Git and the runtime libraries from the build workflow. Use `APPIMAGE_EXTRACT_AND_RUN=1` where FUSE is unavailable. Test both offscreen and XCB under Xvfb. If rebuilding, record the checksum and smoke results for that exact file.

## Known issues and release follow-up

- Windows milestone packages and publication remain pending under [GL-034](tasks.md#gl-034). Use the same candidate source revision for the Windows builds. Review the existing same-name Git client before public distribution, as recorded in the [v0.1 release gate](release-v0.1.md).
- Rebase supports a linear replay of up to 128 commits with one common base. Some path layouts or large snapshots are refused before protected writes. See [rebase limits](rebase.md), [conflict limits](conflict-editor.md), and the [recovery contract](recovery.md).
- Undo applies to protected local state. Fetched refs and remote publications remain outside that recovery scope. See [remote behavior](remotes.md).
- Qt emitted a non-fatal tab-focus diagnostic during the Xvfb workflow. The tested keyboard and mouse actions completed.
