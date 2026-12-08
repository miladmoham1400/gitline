# GitLane Implementation Tasks

Execute tasks in document order within each release phase, subject to their prerequisites. Stable task IDs can appear out of numeric order when work is deferred. [STATUS.md](../STATUS.md) tracks each task's status and owner. If a deferral is approved, update the affected tasks and dependencies in GL-001 to target the appropriate release. [Specification coverage](spec-coverage.md) maps the source sections to tasks and records open scope decisions.

On fixed fixtures and reference hardware, the product targets a cold repository open under 500 ms, graph scrolling at 60 fps, status refresh under 100 ms from execution start through UI update on a 10,000-file repository, excluding the separate 150 ms file-system debounce, first search results under 1 s, RSS under 400 MB, and app startup under 1 s. GL-009 documents the sampling procedure, fixture version, reference machine, and CI thresholds. Compare package sizes against GL-003 by platform, format, and architecture.

## Requirements across milestones

- Keep the client local-first and usable without an application account. In v1.0, use service credentials only for user-selected hosting features. Include no telemetry in v1.
- Keep Git and network operations off the UI thread, and refresh affected snapshots without reloading the full application state. Verify responsiveness for long or failed operations.
- Extend generated fixtures and CI coverage as features land. Include history, merges, octopus merges, renames, conflicts, submodules, and large histories. Use real Git integration tests for mutations and compare refs and trees.
- Preserve the v1 exclusions in the spec. Limit editing to conflict resolution and small edits, issue integration to hosting links, and the product to desktop. Leave team/cloud features, server components, and a plugin marketplace outside v1.

## M0 · Foundation and Design

### GL-001

**Record kickoff decisions**

- Prerequisite — None
- Scope — Document the kickoff decisions in docs/decisions.md and record the scope of each release, including the v1.0 exclusions in the product spec, the review-comment write phase, and any approved deferrals. Record a provisional installed footprint target only if it can be justified, otherwise assign the baseline and cap to GL-003.
- Acceptance — Record the approved v1.0 AI exclusion and resolve the remaining kickoff items. Record the selected license, dependency distribution requirements, and any deferred work. Add the approved LICENSE file. Verify that GL-027 and GL-028 are post-v1.0 and are not release prerequisites. The v1.0 scope excludes AI model or provider selection, integrations, AI-powered repository health analysis, automated code review, and dependencies, configuration, or infrastructure added solely for future AI. Preserve all non-AI inspection and validation requirements. Keep GL-031 and its non-AI inspection and validation in v1.0. If AI-powered review comments are added after v1.0, generating a comment and publishing it must remain separate operations, and publishing to GitHub or another remote must always require explicit user approval; automatic publication is prohibited.

### GL-002

**Set up reproducible builds and CI**

- Prerequisite — [GL-001](#gl-001)
- Scope — Add qmake project files, pinned dependency versions, a Core/ViewModel/QML skeleton, and a GitHub Actions CI matrix. Use C++17 with the pinned Qt 5.14.2 toolchain and libgit2. Keep Core free of UI and QML dependencies, route UI access through C++ QObject/ViewModels, and use queued signals for cross-thread communication. Configure QtTest and Qt Quick Test.
- Acceptance — Build and run smoke tests from a fresh clone on Windows x64, Linux x86_64, and macOS on Apple Silicon using the x86_64 Qt SDK and Rosetta 2. Pin the Qt 5.14.2 SDK and the libgit2 version. Document tool versions and installation, run, and test commands in AGENTS.md.

### GL-003

**Establish the UI design and package size baseline**

- Prerequisite — [GL-002](#gl-002)
- Scope — Define color, typography, and spacing tokens and UI states. Sketch the graph and staging views and build a test Release package. Use original branding and assets. Review the packaged runtime contents and remove unused modules, plugins, and assets while preserving clean-machine startup.
- Acceptance — Capture light and dark themes at small and standard window sizes. Record download and installed size in bytes for each format, using consistent architecture and Qt versions for comparisons. Set initial per-artifact size limits from the smallest verified build. For Flatpak, track app and runtime sizes separately. Keep debug symbols outside the packages.

### GL-004

**Implement Git backends and launch the app shell**

- Prerequisite — [GL-003](#gl-003)
- Scope — Read HEAD with libgit2, implement GitCapabilities, and use asynchronous QProcess with separate arguments and error handling. Stream stdout and stderr, parse progress, and handle cancellation and environment settings. Use non-interactive Git credential behavior with configured credential helpers, including GIT_TERMINAL_PROMPT=0 where applicable. Detect system Git on PATH or via an explicit executable setting. Require Git 2.43 or later for Git CLI operations and detect worktree, sparse checkout, and optional Git LFS capabilities. Keep libgit2 browsing available when Git CLI actions are unavailable. Set up JSON settings in the platform configuration directory and redacted logging. Keep Git work off the UI thread, give each active reader thread its own libgit2 repository handle, and implement or extend the reader for refs, history, trees, blobs, diffs, blame, status, and config in the corresponding feature tasks. Exercise normal Git hooks only through Git.
- Acceptance — Launch the app shell and display HEAD on all three platforms. Cover repositories without commits, Unicode paths, and missing Git.

## M1 · Repository Browsing

### GL-005

**Add repository sessions and a sidebar**

- Prerequisite — [GL-004](#gl-004)
- Scope — Implement RepoSession, immutable snapshots, tabs, refs, and indicators for HEAD and stashes. Implement open and close, tab state, per-repository settings, and cached refs, status, and graph windows. Expose one authoritative snapshot for HEAD, refs, status, and in-progress merge, rebase, and cherry-pick state as those operations become available. Add submodule and worktree sidebar sections in GL-022.
- Acceptance — Keep repository data isolated between tabs. Cover detached HEAD, empty repositories, linked worktrees, and invalid repositories.

### GL-006

**Implement the commit graph engine**

- Prerequisite — [GL-005](#gl-005)
- Scope — Implement a windowed topological walk and assign lanes in chunks with continuity across chunk boundaries. Cache lane assignments, decorate commits with local and remote refs, tags, HEAD, and stash, and render forks and merges.
- Acceptance — Display approximately the first 2,000 rows while the remaining history loads. Produce golden-file lane output for generated linear, merge, and octopus merge fixtures.

### GL-007

**Build the graph view and commit details**

- Prerequisite — [GL-006](#gl-006)
- Scope — Expose graph data through QAbstractListModel, virtualize GraphView, render lanes in the scene graph, using a custom QQuickItem, and show selected commit metadata and a tree of changed files.
- Acceptance — Scroll long histories without allocating UI items for every row. Support both keyboard and mouse selection.

### GL-008

**Build the diff view**

- Prerequisite — [GL-007](#gl-007)
- Scope — Add inline and side-by-side layouts, word-level changes, whitespace options, syntax highlighting, large-file handling, and binary and image previews.
- Acceptance — Show additions, deletions, renames, and binary differences correctly. Keep the UI responsive when opening large files.

### GL-009

**Add search and run M1 benchmarks**

- Prerequisite — [GL-008](#gl-008)
- Scope — Filter by message, author, SHA, path, and date. Show ancestry links in filtered graphs and stream results. Generate a fixed fixture and track benchmark results per commit in CI, using a fixed reference environment for time-sensitive gates.
- Acceptance — Use the documented procedure to measure cold open, frame rate, RSS, startup, and search against the fixture and a pinned Linux kernel checkout. Meet the applicable targets.

## M2 · Local Changes and Commits

### GL-010

**Refresh working tree status by scope**

- Prerequisite — [GL-009](#gl-009)
- Scope — Model index and working-tree state. Apply a trailing 150 ms debounce to file-system notifications and coalesce bursts by merging affected scopes. Keep Git operations and expensive scans off the UI thread. Refresh only affected HEAD, ref, index, or worktree state, including scoped refresh after Git writes. Discard superseded results so an older refresh cannot overwrite newer repository state.
- Acceptance — Use an automated clock or scheduler test to verify that an isolated notification waits 150 ms and that notifications less than 150 ms apart reset the interval and trigger one refresh after the final notification. Verify that distinct bursts can each refresh.
- Acceptance — On the pinned CI reference configuration from GL-009, generate a repository with 10,000 tracked files in nested directories and a mix of clean, staged, and unstaged state. Exercise single-file edits, rapid edits across directories, index-only changes, HEAD or ref changes, a Git write completion, and file or Git-directory changes in a linked worktree. Record the fixture, machine, cache conditions, and timings per scenario.
- Acceptance — For each representative scenario, measure elapsed time from refresh start after debounce through application of the updated model state on the UI thread. Each measured refresh must complete in less than 100 ms. Report notification debounce and execution latency separately, and exclude the 150 ms debounce interval from the 100 ms execution budget. Measure responsiveness with a UI heartbeat or input probe during refresh, and use a controllably blocked worker in an automated test to confirm UI processing continues while scanning is in progress.
- Acceptance — Assert one refresh for a settled event burst, correct scope routing, eventual display of the latest repository state, and no UI update from a superseded result. Force an older job to finish after a newer one in an automated race test.


### GL-011

**Serialize Git writes**

- Prerequisite — [GL-010](#gl-010)
- Scope — Build a write queue keyed by canonical repository identity. Report progress, support cancellation, refresh state, and return operation results. Define the preview, run, and undo operation contract. Send scoped repository-change events after writes.
- Acceptance — Serialize writes from two tabs on the same repository. Coordinate ref writes across worktrees that share refs. Expose recognizable states for cancellation and partial failure.

### GL-012

**Implement recovery infrastructure**

- Prerequisite — [GL-011](#gl-011)
- Scope — Add previews, a persistent journal, backup refs, and protection for the index, working tree, and untracked files affected by an operation. Before destructive writes, persist the operation, HEAD, affected refs, and timestamp and create recovery refs under refs/gitlane/backup/. Describe the expected changes in the preview.
- Acceptance — Stop destructive operations if creating the snapshot fails. Test crashes and external changes after an operation. Verify recovery by comparing file contents, index state, and refs.

### GL-013

**Stage files and create commits**

- Prerequisite — [GL-012](#gl-012)
- Scope — Support staging and unstaging entire files, commit and amend, commit templates, and normal Git hook execution. Build the staging panel with separate staged and unstaged lists, a commit message box, and an amend toggle.
- Acceptance — Run the stage-to-commit flow in Qt Quick Test. Cover hook failures and files with both staged and unstaged changes while preserving user data.

### GL-014

**Build patches and discard selected changes**

- Prerequisite — [GL-013](#gl-013)
- Scope — Implement patch construction and previews for staging, unstaging, and discarding at file, hunk, and line granularity. Apply partial index changes through Git, using git apply --cached where appropriate, and guard against unsafe binary or oversized selections.
- Acceptance — Test line endings, renames, missing trailing newlines, and concurrent edits using fixtures. Verify recovery from discard at each level and rejection of invalid patches without partial changes.

## M3 · Branches and v0.1

### GL-015

**Manage branches and tags**

- Prerequisite — [GL-014](#gl-014)
- Scope — Add branch creation, renaming, deletion, checkout, pinning, and hiding. Support lightweight and annotated tags.
- Acceptance — Test clean and dirty repositories. Verify that ref deletion and updates can be recovered through the journal.

### GL-016

**Support remote operations**

- Prerequisite — [GL-015](#gl-015)
- Scope — Implement clone, fetch, pull, and push with progress, configured credential helpers, and an explicit lease for force pushes.
- Acceptance — Test fetch, pull, and push against a local remote. Reject stale leases, keep credentials out of logs, and explain remote undo limits in the UI.

### GL-017

**Package and verify the Linux v0.1 candidate**

- Prerequisite — [GL-016](#gl-016)
- Scope — Build the Linux x86_64 AppImage and prepare Windows packaging scripts. Defer Windows package builds, clean-machine verification, and complete v0.1 publication to GL-034.
- Acceptance — Launch the AppImage and open fixture repositories in a clean Linux environment. Record the candidate revision, artifact hash, download and extracted sizes, Git requirements, undo limits, and release notes.

## M4 · History and Conflicts

### GL-018

**Implement core history operations**

- Prerequisite — [GL-017](#gl-017)
- Scope — Add merge, cherry-pick, revert, soft/mixed/hard reset, and range diff.
- Acceptance — Use real Git to test successful operations, failures, conflicts, and recovery where applicable. Add a UI test for the branch-to-merge flow, including a preview for dragging a branch onto a merge target in the sidebar.

### GL-019

**Build the conflict editor**

- Prerequisite — [GL-018](#gl-018)
- Scope — Show base, ours, and theirs in three panes. Build the three-way merge model. Support accepting ours, theirs, or both per hunk, manual editing, picking a side for binary conflicts, and resolution of rename conflicts.
- Acceptance — Verify that resolution produces the expected staged changes and that the underlying operation can continue or abort.

### GL-020

**Add standard and interactive rebase**

- Prerequisite — [GL-019](#gl-019)
- Scope — Support standard rebase and an interactive planner for drag reorder, reword, squash, fixup, continue, and abort. Support drag-and-drop from the sidebar with an explicit rebase preview before execution.
- Acceptance — Use fixtures to verify commit order, parent links, messages, and post-conflict state. Verify ref-change previews and recovery.

### GL-021

**Complete undo**

- Prerequisite — [GL-020](#gl-020)
- Scope — Add a workflow for interrupted operations, recovery, retention, and detection of external changes.
- Acceptance — Document every destructive local action in a table with its effects and recovery method. Cover each with integration tests against real Git in temporary repositories. Compare resulting refs and trees to expectations and fail CI for a destructive action with broken recovery. State remote recovery limits explicitly.

## M5 · Everyday Features and v0.5

### GL-022

**Add stash and repository features**

- Prerequisite — [GL-021](#gl-021)
- Scope — Implement stash push, apply, pop, and drop, plus submodules, worktrees, sparse checkout, and LFS. Surface worktrees and submodules in the sidebar and use generated fixtures for submodule and linked worktree behavior.
- Acceptance — Cover dirty states and conflicts. Display an appropriate message and UI state when the installed Git lacks a capability.

### GL-023

**Add productivity tools**

- Prerequisite — [GL-022](#gl-022)
- Scope — Implement Git Flow helpers, blame, file history, keyboard-first command palette with fuzzy search over available actions, shortcuts, themes, and profiles. Persist settings and per-repository overrides as JSON in the platform configuration directory.
- Acceptance — Run enabled commands from the palette, detect duplicate shortcuts, and restore per-repository settings after restart.

### GL-024

**Package and verify the Linux v0.5 candidate**

- Prerequisite — [GL-023](#gl-023)
- Scope — Test everyday workflows, build and verify the Linux x86_64 AppImage, and prepare the release notes. Defer Windows packages and complete publication to GL-034.
- Acceptance — Record smoke test results, size changes from the Linux v0.1 candidate, the candidate revision and hash, and known issues.

## M6 · GitHub and GitLab

### GL-025

**Define the hosting provider interface and integrate GitHub**

- Prerequisite — [GL-024](#gl-024)
- Scope — Implement HostingProvider using Qt Network, device flow or PAT authentication with QtKeychain, PR listing, creation, details, status checks, read-only review comments, issue linking, and provider-driven cloning. Use async networking off the UI execution path.
- Acceptance — Use mock responses to cover authentication errors, rate limits, and pagination. Store tokens exclusively in the OS keychain.

### GL-026

**Integrate GitLab and show items needing attention**

- Prerequisite — [GL-025](#gl-025)
- Scope — Support hosted and self-hosted GitLab, merge requests and status, issue linking, provider-driven cloning, and read-only review comments. Build the shared attention list across supported providers.
- Acceptance — Test a self-hosted endpoint and TLS errors. List, create, and view merge requests in the app. Keep review comments read-only in v1.0. Schedule review-comment writing under [GL-035](#gl-035) after v1.1.

## M8 · Additional Capabilities

### GL-029

**Preview rebase conflicts and show the recovery timeline**

- Prerequisite — [GL-026](#gl-026)
- Scope — Generate previews in a temporary environment and clean it up. Show the reflog and undo actions in a timeline.
- Acceptance — Predict conflicts in the fixture. Verify that previewing preserves the user's refs, index, and working tree and that the timeline reports recovery availability accurately.

### GL-030

**Split commits and support autosquash**

- Prerequisite — [GL-029](#gl-029)
- Scope — Select changes to split and preview the resulting order and history.
- Acceptance — Verify that the final tree matches the original commit and that aborting restores the initial state.

### GL-031

**Add repository health checks**

- Prerequisite — [GL-030](#gl-030)
- Scope — Find large files, detect secrets locally using regex and entropy checks, find stale branches, and assist with gc and prune planning in the selected release.
- Acceptance — Test positive and negative fixtures and verify that secrets stay out of persisted output. Keep gc and prune execution in [GL-036](#gl-036).

## M9 · Quality and v1.0

### GL-032

**Polish the UI and improve accessibility**

- Prerequisite — [GL-031](#gl-031)
- Scope — Review onboarding, keyboard navigation and focus, screen readers, contrast, HiDPI, and empty and error states.
- Acceptance — Verify main flows, keyboard navigation, the native accessibility tree, and scaling on Linux x86_64. Record findings and screenshots. Update README with a demo GIF highlighting at least three differentiators. Add a short user guide and CONTRIBUTING with an architecture summary.

### GL-034

**Verify Windows milestone packages and publish v0.1 and v0.5**

- Prerequisites — [GL-017](#gl-017), [GL-024](#gl-024), and [GL-032](#gl-032)
- Scheduling — Deferred until Windows delivery resumes. GL-033 proceeds independently.
- Scope — When Windows delivery resumes, build Windows x64 NSIS and portable ZIP packages for the recorded v0.1 and v0.5 candidate revisions. Use the corresponding verified Linux AppImage for each milestone.
- Acceptance — For each milestone, install the NSIS package and extract the ZIP on clean Windows x64 without development SDKs. Launch both forms, verify repository opening, and confirm uninstall preserves unrelated files. Record hashes, download and installed or extracted sizes, and runtime notices. Compare both milestones against the packaging budgets and document the size changes. Review naming and distribution requirements before public distribution. Tag and publish each complete milestone with its verified artifacts, notes, and checksum manifest.

### GL-033

**Build and publish v1.0**

- Prerequisite — [GL-032](#gl-032)
- Scope — Produce Linux x86_64 AppImage and Flatpak packages. Before public distribution, review name availability and verify the actual packages include required third-party notices and meet the selected Qt and libgit2 distribution terms. Show version availability through a plain release link. Keep a background updater out of the v1 release.
- Acceptance — Smoke-test both packages on clean Linux installations, verify package size and performance budgets, and record hashes and versions. Run the release bug bash and verify the feature and performance criteria. Publish and publicly announce the tagged v1.0 after all acceptance criteria pass.

## After v1.0

### GL-027

**Set up model connectivity and privacy controls**

- Prerequisite — [GL-033](#gl-033)
- Scope — In a post-v1.0 release, evaluate and select a compatible model and integration, then implement the approved client. Preserve support for a local model. Keep AI disabled by default and add a per-repository Never Send setting. Support configurable compatible endpoints for local runtimes and gateways. Run requests asynchronously and keep any API credentials in the OS keychain.
- Acceptance — Verify that no request occurs before explicit user action, that the preview matches the transmitted payload, and that Never Send blocks the request.

### GL-028

**Implement AI workflows**

- Prerequisite — [GL-027](#gl-027)
- Scope — Generate commit messages from staged diffs, explain commits, draft PR descriptions, suggest commit splits, and provide conflict guidance.
- Acceptance — Test with a local model while offline. Apply suggestions in the UI only after user acceptance. Cover errors, cancellation, and large payloads. If a later task introduces AI-powered review comments, generation and publication must be separate operations. Test that publication to GitHub or any other remote requires explicit user approval for the comment and that generation, retries, or background processing cannot publish it automatically.

### GL-036

**Execute reviewed repository maintenance**

- Prerequisites — [GL-031](#gl-031) and a published v1.0 release.
- Scope — Implement separately confirmed local repack, garbage collection, and pruning through the protected Git write queue. Define minimum object and reflog retention and check linked worktrees and concurrent writers before execution.
- Acceptance — Verify on isolated repositories that reachable objects and protected history survive. Require explicit review of what can be removed and a verified backup before irreversible pruning. Cover cancellation, operation conflicts, and failure recovery.


### GL-037

**Build and publish Linux v1.1 with a Debian package**

- Prerequisites — [GL-028](#gl-028) and [GL-036](#gl-036).
- Scope — Build Linux x86_64 AppImage, Flatpak, and .deb artifacts. Reuse the allowlisted Linux payload for the .deb and declare its host dependencies. Keep model runtimes and weights separate.
- Acceptance — Verify AppImage and Flatpak launches and repository smoke. Install and remove the .deb on SDK-free Ubuntu 24.04, verify launch and repository smoke, and check that uninstall preserves user files. Record package sizes and hashes. Publish the tagged release with notes, installers, and corresponding-source access.

### GL-038

**Repair the local repository opening workflow**

- Prerequisite — [GL-037](#gl-037).
- Scope — Provide folder browsing from the empty workspace and from Open repository with no typed path. Keep direct path entry and keyboard submission. Normalize typed home paths and local file URLs.
- Acceptance — Verify mouse and keyboard interaction, cancel and retry, and opening a repository with spaces or non-ASCII text in its path. Verify the repaired Linux Debian package on a clean Ubuntu install.

### GL-039

**Publish the Linux v1.1.1 repository-opening patch**

- Prerequisites — [GL-037](#gl-037) and [GL-038](#gl-038).
- Scope — Build the patched Linux x86_64 Debian, AppImage, and Flatpak downloads and publish v1.1.1.
- Acceptance — Verify version, installation and repository opening, checksums, and public download availability.

## After v1.1

### GL-035

**Add explicit publishing for hosting review comments**

- Prerequisites — [GL-026](#gl-026) and a published v1.1 release.
- Scope — Add manual drafting and publishing of GitHub and GitLab review comments. Preserve the existing read-only experience before this milestone. Keep drafts and transmission separate.
- Acceptance — Verify that each publication requires explicit user approval for the exact provider, repository, request, location, and text. Verify that navigation, generation, retries, and background operations cannot publish a draft.

The product backlog includes an embedded terminal, stacked branches and PRs, Bitbucket and Azure DevOps, script hooks, AI agent session tracking, semantic or syntax-aware diff, and Vim navigation. Revisit opt-in crash reporting after v1.0. Linux deb and rpm packages follow the initial Linux formats. Before starting a feature, create a numbered task with acceptance criteria and dependencies.
