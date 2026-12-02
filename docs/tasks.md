# GitLane Implementation Tasks

Execute tasks in ID order. [STATUS.md](../STATUS.md) tracks each task's status and owner. If a deferral is approved, update the affected tasks and dependencies in GL-001 to target the appropriate release.

On fixed fixtures and reference hardware, the product targets a cold repository open under 500 ms, graph scrolling at 60 fps, status refresh under 100 ms on a 10,000-file repository, first search results under 1 s, RSS under 400 MB, and app startup under 1 s. GL-009 documents the sampling procedure, fixture version, reference machine, and CI thresholds. Compare package sizes against GL-003 by platform, format, and architecture.

## M0 · Foundation and Design

### GL-001

**Record kickoff decisions**

- Prerequisite — None
- Scope — Resolve the open decisions in docs/decisions.md and record the scope of each release.
- Acceptance — Resolve all ten open items. Record the selected license and any deferred work.

### GL-002

**Set up reproducible builds and CI**

- Prerequisite — [GL-001](#gl-001)
- Scope — Add CMake presets, dependency locking, a Core/ViewModel/QML skeleton, and a CI matrix.
- Acceptance — Build and run smoke tests from a fresh clone on Windows, macOS, and Linux. Document tool versions and installation, run, and test commands in AGENTS.md.

### GL-003

**Establish the UI design and package size baseline**

- Prerequisite — [GL-002](#gl-002)
- Scope — Define color, typography, and spacing tokens and UI states. Sketch the graph and staging views and build a test Release package.
- Acceptance — Capture light and dark themes at small and standard window sizes. Record download and installed size in bytes for each format, using consistent architecture and Qt versions for comparisons. Set initial size limits and keep debug symbols outside the packages.

### GL-004

**Implement Git backends and launch the app shell**

- Prerequisite — [GL-003](#gl-003)
- Scope — Read HEAD with libgit2, implement GitCapabilities, and use asynchronous QProcess with separate arguments and error handling. Add settings and redacted logging.
- Acceptance — Launch the app shell and display HEAD on all three platforms. Cover repositories without commits, Unicode paths, and missing Git.

## M1 · Repository Browsing

### GL-005

**Add repository sessions and a sidebar**

- Prerequisite — [GL-004](#gl-004)
- Scope — Implement RepoSession, immutable snapshots, tabs, refs, and indicators for HEAD and stashes.
- Acceptance — Keep repository data isolated between tabs. Cover detached HEAD, empty repositories, linked worktrees, and invalid repositories.

### GL-006

**Implement the commit graph engine**

- Prerequisite — [GL-005](#gl-005)
- Scope — Implement a windowed topological walk and assign lanes in chunks with continuity across chunk boundaries.
- Acceptance — Display approximately the first 2,000 rows while the remaining history loads. Produce reproducible output for linear, merge, and octopus merge fixtures.

### GL-007

**Build the graph view and commit details**

- Prerequisite — [GL-006](#gl-006)
- Scope — Expose graph data through QAbstractListModel, virtualize GraphView, render lanes in the scene graph, and show selected commits and changed files.
- Acceptance — Scroll long histories without allocating UI items for every row. Support both keyboard and mouse selection.

### GL-008

**Build the diff view**

- Prerequisite — [GL-007](#gl-007)
- Scope — Add inline and side-by-side layouts, word-level changes, whitespace options, large-file handling, and binary and image previews.
- Acceptance — Show additions, deletions, renames, and binary differences correctly. Keep the UI responsive when opening large files.

### GL-009

**Add search and run M1 benchmarks**

- Prerequisite — [GL-008](#gl-008)
- Scope — Filter by message, author, SHA, path, and date. Show ancestry links and add benchmarks.
- Acceptance — Use the documented procedure to measure cold open, frame rate, RSS, startup, and search against the fixture and a pinned Linux kernel checkout. Meet the applicable targets.

## M2 · Local Changes and Commits

### GL-010

**Refresh working tree status by scope**

- Prerequisite — [GL-009](#gl-009)
- Scope — Model index and working tree state. Add a watcher with an approximately 150 ms debounce and resynchronize after external changes.
- Acceptance — Route changes to HEAD, the index, files, and linked worktree Git directories to the correct scopes. Measure processing latency and user-visible latency including debounce separately. Document which metric the 100 ms budget applies to.

### GL-011

**Serialize Git writes**

- Prerequisite — [GL-010](#gl-010)
- Scope — Build a write queue keyed by canonical repository identity. Report progress, support cancellation, refresh state, and return operation results.
- Acceptance — Serialize writes from two tabs on the same repository. Coordinate ref writes across worktrees that share refs. Expose recognizable states for cancellation and partial failure.

### GL-012

**Implement recovery infrastructure**

- Prerequisite — [GL-011](#gl-011)
- Scope — Add previews, a persistent journal, backup refs, and protection for the index, working tree, and untracked files affected by an operation.
- Acceptance — Stop destructive operations if creating the snapshot fails. Test crashes and external changes after an operation. Verify recovery by comparing file contents, index state, and refs.

### GL-013

**Stage files and create commits**

- Prerequisite — [GL-012](#gl-012)
- Scope — Support staging and unstaging entire files, commit and amend, commit templates, and normal Git hook execution.
- Acceptance — Run the stage-to-commit flow in Qt Quick Test. Cover hook failures and files with both staged and unstaged changes while preserving user data.

### GL-014

**Build patches and discard selected changes**

- Prerequisite — [GL-013](#gl-013)
- Scope — Implement patch construction and previews for staging, unstaging, and discarding at file, hunk, and line granularity.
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

**Package and release v0.1**

- Prerequisite — [GL-016](#gl-016)
- Scope — Build packages for the platforms selected in GL-001, smoke-test installation and repository opening, and publish v0.1.
- Acceptance — Install and launch the packages on clean systems. Document Git requirements, download and installed sizes, undo limits, and release changes. Record the tag and release artifacts.

## M4 · History and Conflicts

### GL-018

**Implement core history operations**

- Prerequisite — [GL-017](#gl-017)
- Scope — Add merge, cherry-pick, revert, soft/mixed/hard reset, and range diff.
- Acceptance — Use real Git to test successful operations, failures, conflicts, and recovery where applicable. Add a UI test for the branch-to-merge flow.

### GL-019

**Build the conflict editor**

- Prerequisite — [GL-018](#gl-018)
- Scope — Show base, ours, and theirs in three panes. Support hunk selection, manual editing, and binary and rename conflicts.
- Acceptance — Verify that resolution produces the expected staged changes and that the underlying operation can continue or abort.

### GL-020

**Add standard and interactive rebase**

- Prerequisite — [GL-019](#gl-019)
- Scope — Support standard rebase and an interactive planner for reorder, reword, squash, fixup, continue, and abort.
- Acceptance — Use fixtures to verify commit order, parent links, messages, and post-conflict state. Verify ref-change previews and recovery.

### GL-021

**Complete undo**

- Prerequisite — [GL-020](#gl-020)
- Scope — Add a workflow for interrupted operations, recovery, retention, and detection of external changes.
- Acceptance — Document every destructive local action in a table with its effects and recovery method. Cover each with integration tests and state remote recovery limits explicitly.

## M5 · Everyday Features and v0.5

### GL-022

**Add stash and repository features**

- Prerequisite — [GL-021](#gl-021)
- Scope — Implement stash push, apply, pop, and drop, plus submodules, worktrees, sparse checkout, and LFS.
- Acceptance — Cover dirty states and conflicts. Display an appropriate message and UI state when the installed Git lacks a capability.

### GL-023

**Add productivity tools**

- Prerequisite — [GL-022](#gl-022)
- Scope — Implement Git Flow helpers, blame, file history, command palette, shortcuts, themes, and profiles.
- Acceptance — Run enabled commands from the palette, detect duplicate shortcuts, and restore per-repository settings after restart.

### GL-024

**Package and release v0.5**

- Prerequisite — [GL-023](#gl-023)
- Scope — Test everyday workflows, build release packages, repeat measurements, and publish v0.5.
- Acceptance — Record smoke test results and package size changes from v0.1. Make the release and known issues available.

## M6 · GitHub and GitLab

### GL-025

**Define the hosting provider interface and integrate GitHub**

- Prerequisite — [GL-024](#gl-024)
- Scope — Implement HostingProvider using Qt Network, device flow or PAT authentication with QtKeychain, pull requests, checks, issue linking, and cloning.
- Acceptance — Use mock responses to cover authentication errors, rate limits, and pagination. Store tokens exclusively in the OS keychain.

### GL-026

**Integrate GitLab and show items needing attention**

- Prerequisite — [GL-025](#gl-025)
- Scope — Support hosted and self-hosted GitLab, merge requests and status, an attention list, and reading comments.
- Acceptance — Test a self-hosted endpoint and TLS errors. List, create, and view merge requests in the app. Schedule writing review comments separately according to the product decision.

## M7 · Optional AI

### GL-027

**Set up model connectivity and privacy controls**

- Prerequisite — [GL-026](#gl-026)
- Scope — Add an OpenAI-compatible client with Ollama as the preferred option. Keep AI disabled by default and add a per-repository Never Send setting.
- Acceptance — Verify that no request occurs before explicit user action, that the preview matches the transmitted payload, and that Never Send blocks the request.

### GL-028

**Implement AI workflows**

- Prerequisite — [GL-027](#gl-027)
- Scope — Generate commit messages, explain commits, draft PR descriptions, suggest commit splits, and provide conflict guidance.
- Acceptance — Test with a local model while offline. Apply suggestions in the UI only after user acceptance. Cover errors, cancellation, and large payloads.

## M8 · Additional Capabilities

### GL-029

**Preview rebase conflicts and show the recovery timeline**

- Prerequisite — [GL-028](#gl-028)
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
- Scope — Find large files, scan locally for secrets, and suggest repository maintenance in the selected release.
- Acceptance — Test positive and negative fixtures and verify that secrets stay out of persisted output. Define separate scope and acceptance criteria before adding gc or prune execution.

## M9 · Quality and v1.0

### GL-032

**Polish the UI and improve accessibility**

- Prerequisite — [GL-031](#gl-031)
- Scope — Review onboarding, keyboard navigation and focus, screen readers, contrast, HiDPI, and empty and error states.
- Acceptance — Verify main flows on target platforms and record findings and screenshots. Prepare a video or GIF demonstrating three selected features, plus user and contributor guides.

### GL-033

**Build and publish v1.0**

- Prerequisite — [GL-032](#gl-032)
- Scope — Produce the Windows installer and portable package, signed and notarized macOS DMG, and Linux AppImage and Flatpak according to the agreed matrix. Add a link to the new version.
- Acceptance — Smoke-test the actual packages on clean machines, verify package size and performance budgets, and record hashes and versions. Publish v1.0 after all acceptance criteria pass.

## After v1.0

The product backlog includes an embedded terminal, stacked branches and PRs, Bitbucket and Azure DevOps, script hooks, AI agent session tracking, semantic diff, and Vim navigation. Before starting a feature, create a numbered task with acceptance criteria and dependencies.
