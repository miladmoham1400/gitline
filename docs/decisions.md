# Product and Technical Decisions

## Planning Decisions

- Record turns and handoffs in Git. Use STATUS.md for task status and docs/tasks.md for scope and acceptance criteria.
- Schedule the write queue and minimum recovery infrastructure in M2. Continue with the full undo experience and advanced operations in M4.
- Begin packaging and measuring size in M0. Test actual release artifacts before v0.1.
- Record future changes below with the date, task ID, rationale, and impact on subsequent work.

## GL-001 Kickoff Decisions

1. **Name and branding.** Use GitLane and the application ID `io.github.miladmoham1400.gitlane`. Keep the existing repository URL. Design an original icon and visual identity in GL-003. Complete a name availability review before public distribution.
2. **License.** Use MIT for project-authored code. Plan for dynamically linked LGPL-available Qt modules and record the exact license, notices, corresponding-source provision and applicable relinking or replacement requirements of the components we distribute. Keep the libgit2 license and linking exception with its notices. This favors permissive reuse and gives packaging explicit deliverables.
3. **UI.** Use C++17 with Qt 5.14.2 Quick/QML, a virtualized commit list, and a custom scene-graph item for graph lanes. This gives one UI codebase and supports polished styling and retained rendering. Ship only required Qt modules and QML imports. Avoid Qt 6-only APIs.
4. **Git backend.** Use libgit2 for reads and the system Git CLI through asynchronous QProcess for writes. Repository walks can avoid repeated process startup, while writes preserve Git's behavior for hooks and credentials. Cover the two backends with integration fixtures.
5. **Dependencies.** Use qmake project files with a pinned Qt 5.14.2 SDK. Pin the libgit2 version, using the same versions in local builds and CI. This avoids compiling Qt as part of routine dependency setup.
6. **Platforms and releases.** Build and smoke-test Linux x86_64, Windows x64, and macOS x86_64 under Rosetta 2 on Apple Silicon in CI from M0. Publish the M3 basic workflow and M5 local workflow as Linux x86_64 AppImage and Windows x64 NSIS installer and portable ZIP. For v1.0, add Linux Flatpak and a signed, notarized macOS x86_64 DMG validated on Apple Silicon with Rosetta 2. This concentrates early packaging work and limits the initial macOS validation matrix to Apple Silicon hosts.
7. **AI scope.** v1.0 excludes AI. Existing AI concepts remain in the post-v1.0 backlog without a committed model, provider, or integration. The [task plan](tasks.md#gl-001) records the release exclusions, and [GL-028](tasks.md#gl-028) records the explicit approval requirement for any future publication of AI-generated review comments.
8. **Repository health.** Keep non-AI repository health in v1.0 under GL-031, with its existing inspection and validation requirements. Keep rebase preview, the recovery timeline, and split-commit and autosquash in v1.0.
9. **Package sizes.** Assign GL-003 to measure compressed download bytes and installed bytes on clean machines, by format and architecture. For Flatpak, report runtime and app sizes separately. Set numerical caps from the smallest verified Release build after trimming unused runtime components. Remeasure with the same method for each release.
10. **Git installation.** Require system Git 2.43 or later for Git CLI operations as an initial support floor. Discover Git on PATH or via an explicit executable setting and validate its version and features. Allow supported libgit2 reads if Git is missing or old, and show how to enable disabled Git CLI actions. Support Git LFS as an optional separately detected tool. This keeps Git and LFS out of application packages.

**Toolchain revision (2026-12-02, GL-002).** Replaced Qt 6, CMake, and C++20 with Qt 5.14.2, qmake, and C++17. Pin the Qt 5.14.2 SDK and libgit2, and keep the same versions in local builds and CI.

**macOS compatibility decision (GL-002).** Milad approved x86_64 under Rosetta 2 on Apple Silicon for CI and the corresponding v1.0 packaging target so the project can retain Qt 5.14.2.

**Related release choice.** Ship read-only review comments in v1.0. Schedule writing review comments after v1.1 as a separately scoped task with permissions and error handling. Retain the documented v1.0 exclusions.

## GL-010 Refresh Decision

- **GL-010 status refresh.** File-system notifications use a separate 150 ms debounce. The refresh operation, including the UI update, must finish in under 100 ms under the test conditions defined in [GL-010](tasks.md#gl-010).


**History traversal revision (2026-12-03, GL-009).** Use system Git's indexed `rev-list --date-order` to supply commit IDs when a repository already has a commit-graph index. This keeps parents below children and avoids preparing the entire ancestry before the first page. Git runs on the repository worker with bounded output and network access disabled. Keep libgit2 for commit data, search, and the fallback if the index or Git is unavailable, or the indexed command fails before yielding results. GitLane does not install Git or write the index while opening a repository. An unindexed, multi-tip or deeply diverged repository can still take longer to open.

**Windows milestone verification deferral (2026-12-05).** Milad approved deferring the Windows x64 NSIS and portable ZIP milestone builds and clean-machine tests until feature development ends. GL-017 and GL-024 verify the Linux candidates. GL-034 completes Windows verification and publishes v0.1 and v0.5 with their full package matrix before GL-033. The v1.0 package matrix and clean-machine acceptance criteria remain in GL-033.

**Current delivery scope (2026-12-06).** Milad approved focusing on Linux x86_64. GL-032 uses Linux accessibility and usability evidence. GL-033 releases AppImage and Flatpak independently of GL-034. Windows and macOS package and native accessibility checks are deferred until those platforms return to scope. This supersedes the cross-platform release gate and milestone publication ordering for the current phase.

**Public release name.** Milad selected **localgit** for the Linux v1.0 release. Preserve the existing settings and keychain identifiers for compatibility. Verify public name availability before distribution.

## GL-027 model connectivity

Use the OpenAI-compatible Chat Completions protocol with a user-configured endpoint and model. Support local runtimes and HTTPS gateways through the same bounded asynchronous client. This keeps models and provider SDKs out of the installer and leaves model selection to the operator. Use Ollama with `qwen2.5-coder:1.5b` as the local reference configuration without bundling or defaulting to it. Require application opt-in, a common-directory repository policy, and a single-use review of the exact destination and request body. Credentials are scoped to the endpoint and use the OS keychain. The changes are post-v1.0.

See the [model connectivity workflow](model-connectivity.md).
