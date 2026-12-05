# GitLane v0.1 release candidate

Planned tag `v0.1.0`. The basic desktop workflow includes repository tabs, a keyboard-navigable commit graph and history search, inline and side-by-side diffs, file and partial staging, commit and amend, branch and tag management, and clone, fetch, fast-forward pull, and push.

GitLane reads existing repositories through its bundled libgit2 SDK. Install **system Git 2.43 or later** for Git commands, hooks, and remote operations. GitLane uses the configured system Git and its credential helpers. Remote pushes cannot be reversed by GitLane's local undo. Local journal undo applies to supported protected operations as long as the affected state still matches. Some filesystem layouts and oversized snapshots are refused before protected operations start. See the [recovery contract](recovery.md).

## Build and verification

Follow the pinned Release build in [AGENTS.md](../AGENTS.md). On Linux x86_64, collect Linux notices with `python3 tools/collect-release-notices.py linux build/linux-notices`, then build with `tools/package-appimage.sh build/bin/gitlane build/package build/linux-notices`. Run the resulting AppImage on Ubuntu 24.04 with the documented runtime libraries and Git installed, without the Qt or libgit2 SDK. Verify startup, `--version`, and `tests/smoke_repository.py`. Use `APPIMAGE_EXTRACT_AND_RUN=1` when FUSE is unavailable.

On Windows x64, use the Qt 5.14.2 MSVC SDK and Visual Studio 2022 x64 Native Tools. Install NSIS 3.11 and run the Windows packaging steps in [the build workflow](../.github/workflows/build.yml). Reuse `tools/smoke-windows-package.py` on a clean Windows x64 user account with the supported Git installed and without Qt or the build SDK. It verifies silent installation, the portable ZIP, opening fixture repositories, and preservation of an unrelated file by the uninstaller. Record the installer download and installed bytes, and the ZIP download and extracted bytes, separately.

The Windows installer is per-user. The portable ZIP runs without an installer. Both use dynamically loaded runtime libraries and include the same app payload and notices.

## Release gate

- Verify the three packaged artifacts against the same source revision, record the size report and SHA-256 for each, and check that all contain the required notices.
- Confirm recipients have access to corresponding source. Before any public distribution, review the name. A separate [GitLane desktop Git client](https://github.com/Siomkin/GitLane) uses the same name.
- Merge the verified release preparation, create the annotated `v0.1.0` tag on that revision, and attach the three exact smoke-tested packages and SHA-256 manifest to the repository release. Record the release URL and artifact sizes in the handoff.

The release remains unpublished while Windows installation evidence and artifacts are missing.
