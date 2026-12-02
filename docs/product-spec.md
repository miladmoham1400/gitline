# GitLane: Free Git Client — Product & Technical Spec

*Working name: GitLane (placeholder). Status: draft v0.1. Owner: Keivan.*

## 1. Overview

A free, open-source, cross-platform desktop Git client with a fast visual commit graph, hunk/line staging, safe history editing, hosting integration (GitHub/GitLab), and optional local AI. It covers the GitKraken feature set without accounts, paywalls, or Electron overhead.

**One-line pitch:** a native-fast Git GUI that never loses your work and never asks you to log in.

## 2. Goals and Non-goals

### Goals

- Feature parity with GitKraken’s everyday workflow (graph, staging, branching, merge/rebase, stash, tags, conflicts, PRs).
- Fast on huge repos (Linux kernel scale) with low memory use.
- Safe by default: every mutating operation is undoable.
- No account, no telemetry, local-first. AI is optional and can run fully local.
- Small, readable codebase that one person can maintain.

### Non-goals (v1.0)

- General-purpose code editor (only conflict resolution and small file edits).
- Issue trackers beyond GitHub/GitLab issue linking.
- Team features, cloud sync, cloud workspaces, or any server component.
- Plugin marketplace (a simple script hook system may come after 1.0).
- Mobile or web versions.

## 3. Design Principles

1. **Small, fast, readable.** Prefer the boring solution. No abstraction without two real users.
2. **Reads are cheap, writes are careful.** Reading uses an in-process library; mutations go through the real `git` binary for fidelity.
3. **Never lose work.** Operation journal plus backup refs before every destructive action.
4. **UI never blocks.** All Git work runs off the UI thread; the UI renders cached state.
5. **Show, then do.** Preview what an operation will change before running it.

## 4. Tech Stack

| Concern | Choice | Reason |
| --- | --- | --- |
| Language | C++20 | Performance, your existing expertise |
| UI | Qt 6 + QML (Qt Quick) | GPU-rendered, native feel, one codebase for Win/macOS/Linux |
| Build | CMake + vcpkg (or Conan) | Standard, reproducible deps |
| Git reads | libgit2 | Fast in-process history, diff, status, refs |
| Git writes | system `git` CLI via `QProcess` | Hooks, config, credential helpers, LFS, rebase, worktrees all behave exactly like the terminal |
| Secrets | QtKeychain | OS keychain for tokens |
| HTTP | Qt Network | No extra dependency |
| Tests | QtTest + Qt Quick Test, fixture repos | Matches the stack |
| CI | GitHub Actions matrix (Win/macOS/Linux) | Free for open source |
| License | GPLv3 or MIT (decide in M0) | libgit2 is GPLv2 with linking exception; Qt used via dynamic LGPL linking |

**Key decision: hybrid backend.** libgit2 still has gaps (interactive rebase, worktrees, hooks, LFS, some submodule flows). Rather than reimplement them, all mutations shell out to `git`. Reads stay in libgit2 for speed. This is the same direction GitKraken itself took in 12.7.

## 5. Architecture

### 5.1 Layers

```
┌──────────────────────────────────────────────┐
│ UI (QML)  views, dialogs, command palette    │
├──────────────────────────────────────────────┤
│ ViewModels (C++/QObject, QAbstractItemModel) │
├──────────────────────────────────────────────┤
│ Core library (pure C++, no QML dependency)   │
│  RepoSession · Graph · Diff · Ops · Journal  │
│  Conflict · Hosting · AI · Settings          │
├──────────────────────────────────────────────┤
│ Backends:  LibGit2Reader │ GitCli │ HttpApi  │
└──────────────────────────────────────────────┘
```

Rules:

- The **core library has no QML/UI code** so it can be unit-tested headless and reused for a CLI later.
- UI talks only to ViewModels. ViewModels talk only to core services.
- Core services communicate by Qt signals/slots (queued across threads).

### 5.2 Threading model

- **UI thread:** QML and ViewModels only.
- **Reader thread pool:** libgit2 reads (one `git_repository*` handle per thread; handles are not thread-safe).
- **Writer queue (one per repo):** serializes all mutating `git` CLI calls so operations never interleave.
- **Network thread/async:** hosting APIs and AI calls.

### 5.3 State and invalidation

- `RepoSession` owns the repo, caches refs/status/graph window, and exposes immutable snapshots.
- A `QFileSystemWatcher` (debounced \~150 ms) on `.git/` and the worktree triggers targeted refreshes (refs, index, HEAD, status), never a full reload.
- After every write operation, the writer queue emits `repoChanged(scope)` so views refresh only what changed.

## 6. Module Breakdown

### 6.1 `core/repo` — RepoSession

Open/close repos, tab state, watcher, refresh scheduling, repo-level settings. Holds the single source of truth for HEAD, refs, status, and in-progress operation state (merging, rebasing, cherry-picking).

### 6.2 `core/git` — Backends

- `GitReader` (libgit2): log walk, refs, tree/blob access, diff, blame, status, config read.
- `GitCli` (QProcess): command builder, stdout/stderr streaming, progress parsing, cancellation, env/credential handling, `GIT_TERMINAL_PROMPT=0`.
- `GitCapabilities`: detects the installed `git` version and features (worktree, sparse-checkout, LFS) at startup.

### 6.3 `core/graph` — Commit graph engine

- Incremental topological walk with a **windowed model**: load the first \~2,000 rows instantly, stream the rest in the background.
- **Lane assignment** algorithm (column allocation with merge/fork curves), computed in chunks and cached.
- Ref decoration (branches, tags, remotes, HEAD, stash) per commit.
- Search/filter: message, author, SHA, path, date range; filtered graph with ancestry hints.
- Exposed as a `QAbstractListModel` with lazy row loading.

### 6.4 `core/diff` — Diff and patch engine

- Unified/side-by-side models, word-level intra-line highlighting.
- **Patch builder** for hunk- and line-level stage/unstage/discard (builds a partial patch, applies with `git apply --cached`).
- Large-file and binary guards, image diff preview, whitespace options.
- Multi-commit combined diff (range diff view).

### 6.5 `core/ops` — Operations and Undo

Each operation is a small command object: `preview()`, `run()`, `undo()`.

- Commit, amend, reword, fixup, squash, split
- Branch create/rename/delete/checkout, pin/hide
- Merge, rebase (including interactive), cherry-pick, revert, reset (soft/mixed/hard)
- Stash push/pop/apply/drop
- Tags (lightweight/annotated), fetch/pull/push (with force-with-lease)
- Submodules, worktrees, sparse checkout, LFS

**Operation journal:** before any destructive op, record `{op, HEAD, refs snapshot, timestamp}` and create a hidden backup ref under `refs/gitlane/backup/`. Undo restores refs from the journal. Pairs with a visual **reflog timeline** in the UI.

### 6.6 `core/conflict` — Merge conflict resolution

Parses conflicted files into base/ours/theirs, computes a 3-way merge model, supports per-hunk accept (ours/theirs/both) and manual edit, then stages the result. Detects rename conflicts and binary conflicts (pick a side).

### 6.7 `core/hosting` — Hosting providers

Single `HostingProvider` interface with implementations in order: **GitHub, GitLab** (cloud + self-hosted), then Bitbucket and Azure DevOps after 1.0.

- Auth: OAuth device flow or personal access token; stored in OS keychain.
- Features: list/create/view PRs/MRs, status checks, review comments (read first, write later), issue linking, clone from provider, **Launchpad-style** “needs my attention” list.

### 6.8 `core/ai` — Optional AI

- One OpenAI-compatible HTTP client covers Ollama, LM Studio, OpenAI, Anthropic-compatible gateways, etc.
- **Default off.** Local (Ollama) recommended. Nothing is sent without an explicit button press; a preview shows exactly what will be sent.
- Features: commit message from staged diff, explain commit, PR description, split-into-commits suggestions, conflict resolution hints.

### 6.9 `core/settings`

JSON settings in the platform config dir, per-repo overrides, themes, keybindings, profiles. No cloud, no account.

### 6.10 `core/health` (post-1.0 candidate)

Large-file finder, secret scanner (regex plus entropy), gc/prune assistant, stale-branch finder.

### 6.11 UI modules (QML)

| Module | Responsibility |
| --- | --- |
| `GraphView` | Virtualized commit graph; custom `QQuickItem` with scene-graph geometry for lanes (Canvas only as a throwaway prototype) |
| `Sidebar` | Local/remote branches, tags, stashes, submodules, worktrees; drag-and-drop to merge/rebase |
| `CommitDetail` | Metadata, changed-files tree, diff |
| `StagingPanel` | Unstaged/staged lists, hunk/line staging, commit box, amend toggle |
| `DiffView` | Inline and side-by-side, syntax highlight, word diff |
| `ConflictEditor` | 3-pane merge UI |
| `RebasePlanner` | Interactive rebase list with drag reorder and **conflict preview** |
| `ReflogTimeline` | Visual undo history |
| `CommandPalette` | Fuzzy search over every action; keyboard-first |
| `Terminal` | Embedded terminal (post-1.0) |
| `Settings`, `CloneDialog`, `PRView`, `Onboarding` | Standard dialogs |

## 7. Performance Budgets

Measured on a mid-range laptop against the Linux kernel repo (\~1.2M commits):

| Metric | Target |
| --- | --- |
| Cold open, first graph rows visible | < 500 ms |
| Scroll graph | 60 fps, no stalls |
| Status refresh after file change | < 100 ms on 10k-file repo |
| Search commits by message | first results < 1 s, streaming |
| Memory (huge repo open) | < 400 MB |
| App startup (no repo) | < 1 s |

Budgets are enforced by a benchmark suite run in CI on a fixed fixture repo.

## 8. Security and Privacy

- Tokens only in OS keychain; never written to logs or settings files.
- Git credentials delegated to the user’s configured credential helper.
- No telemetry. Optional, opt-in crash reports only (decide post-1.0).
- AI requests only on explicit action, with a visible payload preview and a per-repo “never send” toggle.
- Redact secrets in logs; never execute repo-provided scripts except via normal Git hooks the user already trusts.

## 9. Testing Strategy

- **Fixture repos** generated by scripts (linear, many merges, octopus, renames, conflicts, submodules, huge history).
- **Unit tests:** lane assignment (golden-file outputs), patch builder, conflict parser, journal/undo.
- **Integration tests:** each operation run against the real `git` CLI in a temp repo, then verified by comparing refs/tree to expected.
- **UI tests:** Qt Quick Test for critical flows (stage → commit, branch → merge).
- **Safety tests:** every destructive op must be undoable; CI fails if one isn’t.
- **Benchmarks:** the performance budgets above, tracked per commit.

## 10. Packaging and Release

- Windows: installer (WiX or NSIS) + portable zip.
- macOS: signed/notarized `.dmg` (universal or arm64+x64).
- Linux: AppImage + Flatpak (deb/rpm later).
- Auto-update check is a plain “new version available” link (no background updater in v1).
- Docs: README with GIF demo, short user guide, CONTRIBUTING with architecture summary.

## 11. Milestones

Estimates assume roughly part-time solo work (10–15 h/week). Scale accordingly.

### M0: Foundation (1–2 weeks)

- Repo, CMake/vcpkg setup, CI matrix, license, name decision.
- Qt/QML app shell, theme, logging, settings skeleton.
- libgit2 + `git` CLI wrappers with a smoke test.
- **Exit:** app opens on all three OSes and prints HEAD of a repo.

### M1: Read-only viewer (3–4 weeks)

- RepoSession, refs, sidebar, tabs.
- Commit graph engine and `GraphView` (windowed, virtualized).
- Commit detail and diff view (inline + side-by-side).
- Search/filter basics.
- **Exit:** browse the Linux kernel smoothly; budgets for open/scroll met.

### M2: Working tree and commit (3 weeks)

- Status model, file watcher.
- Stage/unstage/discard at file, hunk, and line level.
- Commit, amend, commit templates, hooks pass-through.
- **Exit:** do daily commits entirely in the app.

### M3: Branches and remotes → **v0.1 release** (3 weeks)

- Checkout, create/rename/delete branches, tags.
- Clone, fetch, pull, push (force-with-lease), credential flow.
- Writer queue, progress UI, cancellation.
- **Exit:** replace your terminal for the basic loop. Publish v0.1.

### M4: History editing and conflicts (4–5 weeks)

- Merge, cherry-pick, revert, reset.
- Rebase and interactive rebase planner.
- Conflict editor (3-way).
- **Operation journal and undo** (this is the trust-building milestone).
- **Exit:** every destructive op is undoable; conflict flows tested.

### M5: Everyday extras → **v0.5 release** (3–4 weeks)

- Stash, submodules, worktrees, sparse checkout, LFS.
- Git Flow helper, blame and file history.
- Command palette, keybindings, themes.
- **Exit:** feature parity with GitKraken’s core local workflow.

### M6: Hosting integration (3–4 weeks)

- Provider interface, GitHub then GitLab, keychain auth.
- PR/MR list, create, view, status; issue linking; clone from provider.
- Launchpad-style attention list.
- **Exit:** open and review a PR without leaving the app.

### M7: AI (2 weeks)

- OpenAI-compatible client, Ollama default, payload preview.
- Commit message, explain commit, PR description.
- **Exit:** works fully offline with a local model.

### M8: Differentiators (3–4 weeks)

- Rebase **conflict preview**, reflog timeline UI.
- Split-commit UI, fixup/autosquash suggestions.
- Repo health tools (large files, secrets).
- **Exit:** at least three features GitKraken lacks, demoed in the README.

### M9: Polish and **v1.0** (3–4 weeks)

- Packaging for all platforms, onboarding, docs, accessibility pass.
- Performance and bug-bash against budgets.
- **Exit:** tagged 1.0, public announcement.

**Total:** about 28–35 weeks part-time. A usable daily-driver exists at M3 (\~11 weeks).

### Post-1.0 backlog

Embedded terminal, stacked branches/PRs, Bitbucket and Azure DevOps, plugin/script hooks, agent-session tracking (Claude Code, Codex, etc.), semantic/syntax-aware diff, Vim-style navigation.

## 12. Risks and Mitigations

| Risk | Mitigation |
| --- | --- |
| Graph layout too slow on huge repos | Windowed model, chunked lane computation, benchmark from M1 |
| libgit2 feature gaps | Hybrid backend; use `git` CLI for all writes |
| Cross-platform path, line-ending, and credential bugs | Windows/macOS/Linux CI from M0 |
| Data loss from a bug in an operation | Journal and backup refs before destructive ops; safety tests in CI |
| Scope creep (the biggest risk) | Strict milestone exit criteria; non-goals list; ship v0.1 early |
| Burnout on a solo project | Release at M3 and M5 to get feedback and contributors |
| Legal confusion with GitKraken | Own name, logo, and assets; no copied code or UI assets; features and ideas only |

## 13. Decisions to Confirm Before M0

1. **License:** GPLv3 (keeps forks open) or MIT (maximum adoption).
2. **Name and branding** (must not resemble GitKraken).
3. **QML vs Qt Widgets:** QML recommended for the graph and modern UI; confirm you’re comfortable with it.
4. **Hybrid backend:** libgit2 reads plus `git` CLI writes (recommended) vs. CLI-only for simplicity.
5. **Minimum platforms for v0.1:** all three, or Linux plus one first.
6. **AI in 1.0** or deferred to 1.1 to protect scope.
