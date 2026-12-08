# GitLane Project Status

Planning last updated on 2026-12-08.

- Contributor entry point — [AGENTS.md](AGENTS.md)
- Active task — None
- Current owner — Unassigned
- Working branch — main
- Next step — Start only the next agreed task from updated main. GL-035 is eligible because v1.1 is published.
- Deferred release work — Windows and macOS delivery are deferred. [GL-034](docs/tasks.md#gl-034) tracks the Windows milestones.

## Task Status

TODO means work has not started. IN_PROGRESS means work is underway. BLOCKED means the active task has a documented blocker. DONE means completion has supporting acceptance evidence. At most one task can be IN_PROGRESS or BLOCKED at a time.

| Task | Status |
| --- | --- |
| [GL-001](docs/tasks.md#gl-001) | DONE |
| [GL-002](docs/tasks.md#gl-002) | DONE |
| [GL-003](docs/tasks.md#gl-003) | DONE |
| [GL-004](docs/tasks.md#gl-004) | DONE |
| [GL-005](docs/tasks.md#gl-005) | DONE |
| [GL-006](docs/tasks.md#gl-006) | DONE |
| [GL-007](docs/tasks.md#gl-007) | DONE |
| [GL-008](docs/tasks.md#gl-008) | DONE |
| [GL-009](docs/tasks.md#gl-009) | DONE |
| [GL-010](docs/tasks.md#gl-010) | DONE |
| [GL-011](docs/tasks.md#gl-011) | DONE |
| [GL-012](docs/tasks.md#gl-012) | DONE |
| [GL-013](docs/tasks.md#gl-013) | DONE |
| [GL-014](docs/tasks.md#gl-014) | DONE |
| [GL-015](docs/tasks.md#gl-015) | DONE |
| [GL-016](docs/tasks.md#gl-016) | DONE |
| [GL-017](docs/tasks.md#gl-017) | DONE |
| [GL-018](docs/tasks.md#gl-018) | DONE |
| [GL-019](docs/tasks.md#gl-019) | DONE |
| [GL-020](docs/tasks.md#gl-020) | DONE |
| [GL-021](docs/tasks.md#gl-021) | DONE |
| [GL-022](docs/tasks.md#gl-022) | DONE |
| [GL-023](docs/tasks.md#gl-023) | DONE |
| [GL-024](docs/tasks.md#gl-024) | DONE |
| [GL-025](docs/tasks.md#gl-025) | DONE |
| [GL-026](docs/tasks.md#gl-026) | DONE |
| [GL-027](docs/tasks.md#gl-027) | DONE |
| [GL-028](docs/tasks.md#gl-028) | DONE |
| [GL-029](docs/tasks.md#gl-029) | DONE |
| [GL-030](docs/tasks.md#gl-030) | DONE |
| [GL-031](docs/tasks.md#gl-031) | DONE |
| [GL-032](docs/tasks.md#gl-032) | DONE |
| [GL-034](docs/tasks.md#gl-034) | TODO |
| [GL-033](docs/tasks.md#gl-033) | DONE |
| [GL-035](docs/tasks.md#gl-035) | TODO |
| [GL-036](docs/tasks.md#gl-036) | DONE |
| [GL-037](docs/tasks.md#gl-037) | DONE |
| [GL-038](docs/tasks.md#gl-038) | DONE |
| [GL-039](docs/tasks.md#gl-039) | DONE |

## Latest Handoff

- Date / owner / task / branch — 2026-12-08 / Milad / GL-039 / codex/gl-039
- Completed — Published [localgit v1.1.1 for Linux x86_64](https://github.com/miladmoham1400/gitline/releases/tag/v1.1.1) with Debian, AppImage, Flatpak, and checksums. The release includes the local repository folder-picker fix from GL-038.
- Verified — The stable Debian package upgraded from v1.1.0 in SDK-free Ubuntu 24.04. Real clicks opened two repositories through both controls. Debian, AppImage, and Flatpak repository smoke passed, and the public asset checksums and downloads were verified. See the [v1.1.1 verification report](docs/release-v1.1.1.md).
- Next step — Continue from updated main when the next task is agreed.

## Previous GL-038 Handoff

- Date / owner / task / branch — 2026-12-08 / Milad / GL-038 / codex/gl-038
- Completed — Added an in-app folder picker to the empty workspace button and Open repository when the path field is empty. Typed paths, Enter, and local file URLs use the same local repository opening flow. The chooser also accepts paths directly and returns keyboard focus on cancellation.
- Verified — 58 Core and 66 Qt Quick passes. Upgraded the public v1.1.0 .deb to the development .deb on SDK-free Ubuntu 24.04. Clicked both buttons in the installed application under X11, opened two fixture repositories, and verified both tabs and commit histories. The Debian install, repository smoke, and removal checks also passed.
- Artifact — The local build is `build/gl038/package/localgit_1.1.1~dev_amd64.deb` (17,424,260 bytes). Its Debian version sorts above 1.1.0 and below a future 1.1.1 release.
- Next step — Continue from updated main when the next task is agreed.

## Previous GL-037 Handoff

- Date / owner / task / branch — 2026-12-08 / Milad / GL-037 / codex/gl-037
- Completed — Published [localgit v1.1.0 for Linux x86_64](https://github.com/miladmoham1400/gitline/releases/tag/v1.1.0) with AppImage, Flatpak, amd64 Debian packages, and SHA-256 checksums. The release points to the exact previously published corresponding-source archives for its bundled dependencies.
- Verified — 57 Core and 65 Qt Quick passes. The .deb installed, launched, opened repositories, and removed cleanly in isolated SDK-free Ubuntu 24.04 while preserving an unrelated home file. AppImage repository smoke passed in the same environment. Flatpak repository smoke passed in Freedesktop Platform 25.08. All three public package downloads and the checksum manifest were verified.
- Sizes — Debian 17,419,652 bytes, AppImage 23,632,376 bytes, Flatpak 20,386,184 bytes. See the [v1.1 verification report](docs/release-v1.1.md).
- Next step — Start only the next agreed task from updated main. GL-035 can now be scheduled. Windows and macOS package delivery remain deferred.

## Previous GL-028 Handoff

- Date / owner / task / branch — 2026-12-08 / Milad / GL-028 / codex/gl-028
- Completed — Added independently reviewed staged commit-message drafts, commit explanations, pull and merge request description drafts, commit split suggestions, and text conflict guidance. Applying a suggestion changes an editable draft, split plan, or guidance display only. Git mutations and hosting publication keep their existing controls.
- Verified — Linux Release build, 57 Core passes, 65 Qt Quick passes, application and repository smoke. Tested disabled and revoked consent, exact request bodies, cancellation, input limits, invalid model split output, and separate UI publication confirmation. All five workflows returned results from llama.cpp with SmolLM2 in an isolated loopback-only network namespace. The real model's split output passed validation.
- Scope — Development-only changes. No runtime or model weights are bundled. [Model workflows and offline verification](docs/model-connectivity.md#model-assisted-git-workflows).
- Next step — Start only the next agreed task from main. The review-comment publication milestone still requires a published v1.1 release.

## Previous GL-027 Handoff

- Date / owner / task / branch — 2026-12-08 / Milad / GL-027 / codex/gl-027
- Completed — Added an opt-in model connection for local Chat Completions runtimes and HTTPS gateways. Repository privacy defaults to Never Send and applies to all linked worktrees. A model request needs a single-use review of the exact destination and body. Endpoint credentials live in the OS keychain. See the [model connectivity workflow](docs/model-connectivity.md).
- Verified — Linux Release build, 56 Core passes, 62 Qt Quick passes, application and repository smoke, and the isolated GitLab TLS fixture. A loopback model fixture checked byte-for-byte review, disabled and revoked access, stale approvals, and redirect handling. A separate disposable OS keychain fixture checked key storage, endpoint isolation, and deletion. The development AppImage passed startup smoke and is 23,607,800 bytes.
- Scope — Development builds report `1.1.0-dev`. The published v1.0 release is unchanged. The connection test sends a synthetic prompt. Workflow prompts and a real offline model test belong to GL-028.
- Next step — Begin only the next agreed task from updated main.

## Previous GL-036 Handoff

- Date / owner / task / branch — 2026-12-08 / Milad / GL-036 / codex/gl-036
- Completed — Added independently reviewed repack, retention-preserving garbage collection, and backed-up loose-object pruning under **Repository tools → Health → Maintenance**. Operations use the common-directory write queue and check for linked worktrees and writer conflicts.
- Verified — Linux Release build, full Core and Qt Quick suites, application and repository smoke, and the isolated maintenance workflow using Git 2.43.0. Checked live refs, index and reflog reachability, the object-age floor, a stale preview, queued cancellation, backup failure, and restoration after an injected post-prune integrity failure.
- Scope — Prune removes only reviewed unreachable loose objects older than 30 days. Reflogs and packed unreachable objects are retained. External writers must be stopped before confirmation. See the [maintenance and recovery guide](docs/repository-health.md#reviewed-maintenance).
- Next step — Begin only the next agreed task from updated main. The published v1.0 tag remains the previous release.

## Previous GL-033 Handoff

- Date / owner / task / branch — 2026-12-08 / Milad / GL-033 / codex/gl-033
- Completed — Published [localgit v1.0.0 for Linux x86_64](https://github.com/miladmoham1400/gitline/releases/tag/v1.0.0) with AppImage, Flatpak, matching source archives, and SHA-256 checksums. The existing repository and history are public with Milad's approval.
- Verified — The final AppImage passed startup, repository smoke, and an X11 write/recovery walkthrough on SDK-free Ubuntu 24.04. The CI-built Flatpak passed in Freedesktop Platform 25.08, including Git HTTPS, authenticated loopback SSH, keychain service connectivity, and the same X11 walkthrough. Package downloads are 23,566,840 and 20,294,312 bytes, respectively. All history and refresh performance budgets passed, including the 1,311,256-commit Linux v6.12 history. The [release verification report](docs/release-v1.0.md) records package sizes, runtime details, and validation evidence.
- Next step — Start only the next agreed task from an updated main. Keep Windows and macOS packaging deferred.

## Previous GL-032 Handoff

- Date / owner / task / branch — 2026-12-06 / Milad / GL-032 / codex/gl-032
- Completed — Improved onboarding and error recovery, keyboard focus, accessible roles and actions, native scaling, and compact history layout. Added the README demo, contributor architecture summary, user guide, and six screenshots in the [accessibility audit](docs/accessibility-audit.md).
- Verified — Linux Release build, 54 passing Core checks, 58 passing Qt Quick checks, 200% accessibility checks, application and repository smoke. Linux AT-SPI exposed initial path focus, a heading, the invalid-path alert, command search focus, and focus restoration after Escape. The AppImage staged a hunk, committed it, and exposed a verified recovery snapshot in a clean Ubuntu 24.04 X11 session. AppImage download is 23,566,840 bytes.
- Scope decision — Milad approved Linux-only delivery for the current phase. Native Windows and macOS checks move to future platform work. The Linux package and audit satisfy the updated GL-032 acceptance criteria.
- Next step — Start GL-033 and verify the Linux x86_64 AppImage and Flatpak for v1.0.

## Previous GL-031 Handoff

- Date / owner / task / branch — 2026-12-06 / Milad / GL-031 / codex/gl-031
- Completed — Added an explicit local scan in **Repository tools → Health** for large files, possible secrets, and stale local branches. The maintenance panel inventories objects and packs and supports retention and backup planning. Inspection is read-only. [GL-036](docs/tasks.md#gl-036) defines separate requirements for maintenance execution. See the [repository health workflow](docs/repository-health.md) for coverage and limits.
- Verified — Linux Release build, 54 passing Core checks, 54 passing Qt Quick checks, and application and repository smoke. The health fixture covered committed, staged, and working-copy findings, negative examples, and old and recent branches. Result data excluded the synthetic secret values. Repository metadata and application configuration file inventories were unchanged. The focused health fixture also passed on Ubuntu 24.04 with Git 2.43.0.
- Packaging — The AppImage passed startup and repository smoke on SDK-free Ubuntu 24.04. Download size is 23,566,840 bytes, up 20,480 bytes from GL-030. Extracted size is 62,268,674 bytes. Both remain below the release caps. The test artifact remains in `build/gl031/package/`. Windows and macOS were not verified locally.
- Next step — Start GL-032 for UI and accessibility polish, release evidence, and contributor documentation.

## Previous GL-030 Handoff

- Date / owner / task / branch — 2026-12-06 / Milad / GL-030 / codex/gl-030
- Completed — The [split planner](docs/history-operations.md#split-a-commit-by-file) partitions whole-file changes into two commits, previews descendant order, and uses the recovery-protected queue for a guarded branch move. The [autosquash planner](docs/history-operations.md#preview-autosquash) proposes order and actions for matching fixup and squash commits before applying them through interactive rebase.
- Verified — Linux Release build, 53 passing Core checks, 51 passing Qt Quick checks, and application and repository smoke. Split fixtures checked root and older commits, final tree equality, staged and unstaged bytes, stale-HEAD rejection, preview cancellation, and undo. Autosquash fixtures checked suggestions, final tree equality, and abort after a real conflict. Focused fixtures also passed on Ubuntu 24.04 with Git 2.43.0.
- Packaging — The AppImage passed startup and repository smoke on SDK-free Ubuntu 24.04. Download size is 23,546,360 bytes, up 12,288 from GL-029. Extracted size is 62,215,426 bytes. The local artifact remains in `build/gl030/package/`. Windows and macOS were not verified locally.
- Next step — Start GL-031 for local repository health checks. Use the existing repository worker for read-only inspection and the protected write queue for any approved mutations.

## Previous GL-029 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-029 / codex/gl-029
- Completed — The [rebase planner](docs/history-operations.md#predicting-rebase-conflicts) simulates the original or revised commit order in a temporary bare repository and displays the first predicted conflict and affected paths. The [recovery timeline](docs/recovery.md#recovery-timeline) combines read-only HEAD and branch reflog events with verifiable journal snapshots and completed restores.
- Verified — Linux Release build, 51 passing Core checks, 47 passing Qt Quick checks, application and repository smoke, and the standalone GitLab HTTPS regression. The real rebase fixture confirmed the predicted conflict. The linked-worktree fixture also checked refs, source objects, reflog, byte-identical index, and staged, unstaged, and untracked content. The recovery fixtures confirmed read-only event handling, snapshot availability, stale restore rejection, and interrupted recovery. Focused rebase and recovery tests also passed on Ubuntu 24.04 with Git 2.43.0.
- Packaging — The AppImage passed startup and repository smoke on SDK-free Ubuntu 24.04. Download size is 23,534,072 bytes, up 12,288 from GL-026. Extracted size is 62,186,754 bytes. Both remain below the release caps. The test artifact remains in `build/gl029/package/`. Windows and macOS were not verified locally.
- Next step — Start GL-030 for commit splitting and autosquash. Keep the existing rebase validation and isolated conflict prediction intact.

## Previous GL-026 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-026 / codex/gl-026
- Completed — Added hosted and self-managed GitLab, project browsing, merge requests and confirmation, pipeline and commit statuses, read-only discussions, issue links, and clone. The Attention panel combines account-specific GitHub and GitLab pages and routes items back to the provider. Credentials are scoped to a canonical HTTPS instance, including its port and installation path. See the [GitLab hosting guide](docs/gitlab-hosting.md).
- Verified — Linux Release build, 50 passing Core checks, 46 passing Qt Quick checks, application and repository smoke. The standalone HTTPS fixture verified authenticated list, create, and detail requests on a self-hosted route, rejection of an untrusted certificate and a mismatched hostname, refusal of redirects, and origin and path isolation. It used a synthetic token and no production writes. The optional public GitHub smoke hit its unauthenticated rate limit, while mocked GitHub regressions passed. Windows and macOS hosting were not verified locally.
- Packaging — The AppImage passed startup and repository smoke on SDK-free Ubuntu 24.04 with Git 2.43.0. Download size is 23,521,784 bytes, up 28,672 bytes from GL-025. Extracted size is 62,158,082 bytes. Both remain below the release caps. The test artifact remains in `build/gl026/package/`.
- Next step — Start GL-029 for rebase conflict previews and the recovery timeline. Review-comment publishing is scheduled separately as GL-035 after v1.1.

## Previous GL-025 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-025 / codex/gl-025
- Completed — Added an asynchronous hosting provider and the GitHub panel for PAT sign-in, paged pull requests, explicit creation confirmation, checks, legacy statuses, read-only review comments, issue links, and clone through the Git queue. The [GitHub hosting guide](docs/github-hosting.md) records token permissions, secure storage, and the system curl fallback for incompatible Qt TLS backends.
- Verified — Linux Release build, 48 passing Core checks plus a separately passing optional Git LFS check, 42 passing Qt Quick checks, application and repository smoke, and an HTTPS GET to a public GitHub repository without credentials. A synthetic value passed write, read, and delete in an isolated Linux Secret Service session. Mock responses covered authentication, rate limiting, and pagination. Private access and pull request publication were exercised through fixtures. No production token was used.
- Packaging — The AppImage passed startup and repository smoke on SDK-free Ubuntu 24.04 with Git 2.43.0. Download size is 23,493,112 bytes, up 90,112 bytes (+0.39%) from GL-024. Extracted size is 62,088,450 bytes. Both are below the release caps. The test artifact remains in `build/gl025/package/`. Windows and macOS hosting were not verified locally.
- Next step — Start GL-026. Add GitLab, including self-hosted endpoints, then implement the cross-provider attention list. Reuse the hosting provider contract and resolve GitLab-specific origin and credential scoping before enabling authenticated requests.

## Previous GL-024 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-024 / codex/gl-024
- Completed — Built the v0.5.0 Linux x86_64 AppImage from `2512ec6d4f2d29593cdc11f0148ecffea5810f93`. The [release notes](docs/release-v0.5.md) record the exact artifact hash, size comparison, known issues, and clean-system evidence. The candidate and checksum manifest are under `build/gl024/package/`.
- Verified — 45 Core checks and 38 Qt Quick checks passed. The exact AppImage passed startup and repository smoke on SDK-free Ubuntu 24.04 with Git 2.43 in both offscreen and Xvfb/xcb. Packaged GUI checks exercised stage, commit, stash, undo, file inspection, and profile persistence. Download and extracted sizes stayed within the package caps.
- Next step — Start GL-025. GL-034 retains Windows verification and publication. Reuse the recorded candidate revision for companion packages.

## Previous GL-023 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-023 / codex/gl-023
- Completed — Added a keyboard command palette with fuzzy matching and contextual actions, three themes, named profiles, shortcut validation, and JSON overrides per canonical worktree. Added rename-following file history, libgit2 line blame, and reviewed Git Flow start and finish helpers. See the [productivity workflow](docs/productivity.md).
- Verified — Linux Release build, 45 Core checks, 38 Qt Quick checks, application and repository smoke, and an AppImage smoke at 23,403,000 download bytes and 61,820,666 extracted bytes. Real fixtures verified persisted overrides, duplicate bindings, file rename and author attribution, Git Flow review, and merge undo. The focused fixtures also passed on Ubuntu 24.04 with Git 2.43.0. All 10,000-file refresh scenarios remained under 100 ms execution time.
- Next step — Start GL-024. Build and verify the Linux v0.5 candidate and record measurements against the Linux v0.1 candidate.

## Previous GL-022 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-022 / codex/gl-022
- Completed — Added stash push, apply, pop, and drop with exact stack recovery; worktree list, open, add, lock, and unlock; submodule listing, open, and nonrecursive initialization or update; cone-mode sparse checkout; and LFS pattern tracking, untracking, and cache fetch. The sidebar lists worktrees and submodules. See [repository tools](docs/repository-tools.md) for capability states and safeguards.
- Verified — Linux Release build, 42 Core checks, 34 Qt Quick checks, application and repository smoke, and an AppImage smoke at 23,353,848 download bytes and 61,705,978 extracted bytes. Real fixtures verified stash conflicts and undo, sparse checkout and worktree isolation, submodule dirty-state refusal, and LFS cache fetch and attribute undo. Stash, worktrees, sparse checkout, and submodules also passed on Ubuntu 24.04 with Git 2.43.0. All 10,000-file refresh scenarios remained under 100 ms execution time.
- Next step — Start GL-023. Reuse the ViewModel's operation entry points when wiring repository tools into the keyboard command palette.

## Previous GL-021 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-021 / codex/gl-021
- Completed — Added a worktree-scoped Recovery panel with journal inspection, fresh confirmation for interrupted restores, external-change detection, and explicit cleanup. Cleanup keeps the 20 newest finished records and removes older eligible records after 30 days. Local fast-forward pull has a protected undo snapshot, and fetch and remote publication remain outside local recovery. See the [recovery workflow and action coverage](docs/recovery.md).
- Verified — Linux Release build, 38 Core checks, 31 Qt Quick checks, application and repository smoke, and an AppImage smoke at 23,304,696 download bytes and 61,579,002 extracted bytes. Real Git fixtures cover stale approval, resume after a partial restore, worktree-isolated cleanup, and local pull undo. The focused recovery fixtures also passed on Ubuntu 24.04 with Git 2.43.0. All 10,000-file refresh scenarios remained under 100 ms execution time.
- Next step — Start GL-022. Use the existing write queue and recovery workflow when adding protected stash and repository actions.

## Previous GL-020 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-020 / codex/gl-020
- Completed — Added a sidebar drag-to-rebase preview, standard replay, and an interactive planner for reorder, reword, squash, and fixup. GitLane verifies both refs before rewriting. The conflict editor can continue or abort a supported rebase. Protected undo records include the native rebase state. See the [rebase workflow and limits](docs/rebase.md).
- Verified — Linux Release build, 34 Core checks, 28 Qt Quick checks, application and repository smoke, and an AppImage smoke at 23,276,024 download bytes and 61,517,562 extracted bytes. The packaged sequence editor ran headlessly. Real Git fixtures checked commit order, parent links, message contents, stale upstream rejection, the final-conflict continuation case, and recovery through continue and abort. The focused fixtures also passed on Ubuntu 24.04 with Git 2.43.0. All 10,000-file refresh scenarios remained under 100 ms execution time.
- Next step — Start GL-021. Use the existing journal inspection and protected undo APIs to complete the interrupted operation workflow, retention, and recovery coverage.

## Previous GL-019 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-019 / codex/gl-019
- Completed — Added an editor for Base, Ours, and Theirs with per-hunk choices, manual text edits, binary side selection, and grouped rename resolution. Conflict staging and native continuation or abort use the protected write queue. See the [editor workflow and limits](docs/conflict-editor.md).
- Verified — Linux Release build, 32 Core checks, 25 Qt Quick checks, application and repository smoke, and an AppImage smoke at 23,243,256 download bytes and 61,447,930 extracted bytes. Real fixtures covered CRLF hunks, stale edits, exact binary objects, rename grouping, merge continue and abort, abort undo, and single cherry-pick and revert lifecycle. The focused fixtures also passed on Ubuntu 24.04 with Git 2.43.0. All 10,000-file refresh scenarios remained under 100 ms execution time.
- Next step — Start GL-020. The [conflict editor](docs/conflict-editor.md) already stages conflict resolutions. Rebase lifecycle controls belong to GL-020.

## Previous GL-018 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-018 / codex/gl-018
- Completed — Added protected merge, cherry-pick, revert, soft/mixed/hard reset, and range diff. The sidebar drag opens a confirmation preview for the checked-out branch. Undo restores the recorded HEAD, ref, index, working files, and operation markers where applicable. See the [history operations workflow](docs/history-operations.md).
- Verified — Linux Release build, 27 Core checks, 22 Qt Quick checks, application and repository smoke tests, and an AppImage smoke at 23,210,488 download bytes and 61,370,106 extracted bytes. Real Git fixtures covered merge success and conflicts, cherry-pick, revert, each reset mode, stale and dirty rejection, and recovery. The focused history fixture also passed on Ubuntu 24.04 with Git 2.43.0.
- Next step — Start GL-019. Use the existing Git operation state and protected history write scopes to build the conflict editor.

## Previous GL-017 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-017 / codex/gl-017
- Completed — Added v0.1.0 version metadata, Linux and Windows license collection, Windows NSIS and portable ZIP packaging and smoke scripts, and the [release checklist and measurements](docs/release-v0.1.md).
- Verified locally — Linux Release build, 26 Core checks, 19 Qt Quick checks, and AppImage launch and repository opening in isolated Ubuntu Base 24.04.5 userspace without the SDK, using offscreen and Xvfb/xcb. The AppImage is in `build/gl017/package/`. NSIS compiled against a fixture payload on Linux.
- Windows verification deferred — [Run 47504995967](https://github.com/miladmoham1400/gitline/actions/runs/47504995967) could not start runners. Windows artifacts, installed and extracted sizes, and clean Windows smoke results are pending. The tag and release are pending.
- Next step — Start GL-018. GL-034 owns the clean Windows checks and publication before the v1.0 release. The v0.1 candidate source revision is `11ef867`.

## Previous GL-016 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-016 / codex/gl-016
- Completed — Added clone, remote-tracking fetch, fast-forward-only pull, branch push, explicit expected-OID force-push leases, progress, and sanitized remote errors. Git uses configured authentication and writes through the queue. The Remote panel explains why local undo cannot reverse a remote publication.
- Verified locally — Real bare-remote fixtures verified clone, refusal of an existing destination, fetch, pull, push, stale-lease rejection without remote mutation, a fresh explicit lease, and refusal to merge diverged history. Credential helper and trace suppression checks passed. The minimum-size keyboard test covered the clone form. Linux passed 26 Core checks, 19 Qt Quick checks, repository smoke, and all 10,000-file refresh scenarios. The local AppImage started at 23,157,240 download bytes and 61,194,648 extracted bytes.
- CI availability — [Run 47502160275](https://github.com/miladmoham1400/gitline/actions/runs/47502160275) did not start any job. GitHub reported failed account payments or the spending limit. GL-016 acceptance was verified locally and main has no required status checks. Windows and macOS verification remains pending until Actions access is restored.
- Next step — Start [GL-017](docs/tasks.md#gl-017) from updated main on its own branch when taking the next turn. The [remote workflow](docs/remotes.md) documents synchronization and lease behavior.

## Previous GL-015 Handoff

- Date / owner / task / branch — 2026-12-05 / Milad / GL-015 / codex/gl-015
- Completed — Added local branch creation, rename, safe deletion, and switching, worktree-local pinning and hiding, and lightweight and annotated tag management. Ref writes use the queue, guard stale targets, and support journal undo. Branch recovery also restores local branch configuration and rejects ref changes that would affect another worktree's checked-out branch.
- Verified locally — Real Git fixtures covered clean checkout, refusal of overlapping dirty edits, preservation of a compatible untracked file, branch rename and HEAD/config restoration, branch deletion undo, exact annotated tag object recovery, and refusal to undo a branch checked out in another worktree. The minimum-size keyboard test created a branch through the sidebar. Local Linux passed 24 Core checks, 18 Qt Quick checks, repository smoke, and the 10,000-file refresh benchmark. AppImage startup passed at 23,140,856 download bytes and 61,153,688 extracted bytes.
- CI availability — [Run 47500661442](https://github.com/miladmoham1400/gitline/actions/runs/47500661442) did not start any job. GitHub reported failed account payments or the spending limit. GL-015's task acceptance was verified locally and main has no required status checks. Windows and macOS verification remains pending until billing access is restored.
- Next step — Start [GL-016](docs/tasks.md#gl-016) from updated main on its own branch. The [branch and tag workflow](docs/refs.md) documents the UI and recovery limits.

## Previous GL-014 Handoff

- Date / owner / task / branch — 2026-12-04 / Milad / GL-014 / codex/gl-014
- Completed — Added review and whole-file, hunk, and line selection for stage, unstage, and discard in Changes. Git applies tracked index changes with cached patches and guards previews against stale file or index state. Discard requires a review and uses the existing recovery journal.
- Verified — Core fixtures covered CRLF, missing final newline, single-line and hunk application, independent rename endpoints, binary and size limits, stale worktree and index edits, and malformed or invalid selections. File, hunk, and line discard were all undone in fixtures. Qt Quick exercised Review → discard → Undo at 680 × 580. Local core, Qt Quick, repository smoke, and the 10,000-file refresh benchmark passed.
- CI and package — [Run 47296592595](https://github.com/miladmoham1400/gitline/actions/runs/47296592595) verified cross-platform checks. The local AppImage started at 23,124,472 download bytes and 61,104,536 extracted bytes.
- Next step — Start [GL-015](docs/tasks.md#gl-015) from updated main on its own branch. The [patch workflow](docs/patches.md) documents the review UI, limits, and recovery.

## Previous GL-013 Handoff

- Date / owner / task / branch — 2026-12-04 / Milad / GL-013 / codex/gl-013
- Completed — Connected whole-file stage and unstage, commit, amending, and template-backed per-tab drafts to the Changes panel. Commands use Git hooks and the recovery queue. Conflict index snapshots retain each stage so an undo can restore it independently of the resolved worktree file.
- Verified — The live Qt Quick fixture used keyboard activation at 680 × 580 and exercised stage, unstage, hook rejection, commit, and amend with a real repository. It verified that rejection preserves the draft and both file versions, and that commits include only staged content. Core tests covered unborn HEAD and conflict-stage undo. The clean local build passed 21 core and 17 Qt Quick checks.
- CI and package — [Run 47293557216](https://github.com/miladmoham1400/gitline/actions/runs/47293557216) verified the cross-platform acceptance checks. The local AppImage started at 23,095,800 download bytes and 61,047,192 extracted bytes.
- Next step — Start [GL-014](docs/tasks.md#gl-014) from updated main on its own branch. Use the [staging workflow](docs/staging.md) as the whole-file baseline.

## Previous GL-012 Handoff

- Date / owner / task / branch — 2026-12-04 / Milad / GL-012 / codex/gl-012
- Completed — Added an operation preview, a persistent per-worktree journal, hidden backup refs, raw index snapshots with staged-object protection, and bounded snapshots of declared worktree paths. Protected plans stop when recovery preparation fails. Undo checks current state before changing it, and interrupted operations require a fresh reviewed fingerprint.
- Verified — Integration tests blocked an unsafe path and an occupied index lock, ran a real destructive reset in a disposable repository, checked commit and index-tree backup refs, rejected external file and ref edits, and restored the index byte-for-byte, the exact file contents, and HEAD. A subprocess exited abruptly after preparation and the restarted queue required a fresh confirmation before restoring it.
- CI and package — [Run 47291329861](https://github.com/miladmoham1400/gitline/actions/runs/47291329861) ran the cross-platform acceptance checks. Local core, Qt Quick, repository smoke, and AppImage smoke passed. The AppImage measured 23,087,608 download bytes and 61,022,616 extracted bytes.
- Next step — Start [GL-013](docs/tasks.md#gl-013) from updated main on its own branch and use the [recovery contract](docs/recovery.md) for protected writes. GL-013 implementation has not started.

## Previous GL-011 Handoff

- Date / owner / task / branch — 2026-12-04 / Milad / GL-011 / codex/gl-011
- Completed — Added an off-UI-thread FIFO queue keyed by the canonical common Git directory. Linked worktrees share a lane. The queue publishes operation progress, completion, queued and cooperative cancellation, and partial failure. The ViewModel routes possible mutations to existing scoped refresh. The preview, run, and undo contract defaults to requiring recovery and keeps destructive plans and undo gated until GL-012.
- Verified — Queue tests covered canonical aliases, unrelated repositories running independently, shared refs, pending and active cancellation, partial failure, and launch failure. A real Git integration created a shared ref in both tab snapshots and staged a file only in the target worktree. Local core, Qt Quick, repository smoke, and all eight 10,000-file refresh scenarios passed. The AppImage smoke passed at 23,058,936 download bytes and 60,948,888 extracted bytes.
- CI — [Run 47289384792](https://github.com/miladmoham1400/gitline/actions/runs/47289384792) verified the write queue and refresh checks. See the [operation contract](docs/write-queue.md) for cancellation boundaries and recovery gating.
- Next step — Start [GL-012](docs/tasks.md#gl-012) from updated main on its own branch. No GL-012 implementation began in this turn.

## Previous GL-010 Handoff

- Date / owner / task / branch — 2026-12-03 / Milad / GL-010 / codex/gl-010
- Completed — Added live staged and unstaged status, independent worktree/HEAD/refs/index refresh scopes, path-based application updates, and a per-worktree 150 ms trailing debounce. Git scans run off the UI thread, and superseded results are discarded. The write completion hook is ready for the GL-011 queue.
- Verified — A deterministic debounce test, an actual out-of-order worker race, a UI heartbeat, and worktree integration tests passed. The 10,000-file reference workload passed all eight scenarios. Execution ranged from 1 to 62 ms locally and 1 to 34 ms in [CI run 47052300895](https://github.com/miladmoham1400/gitline/actions/runs/47052300895). The measured UI heartbeat gap stayed at or below 14 ms and the debounce was measured separately. See the [benchmark procedure](docs/refresh-benchmark.md).
- Package and regression — Core and Qt Quick checks, repository smoke, and the GL-009 fixed history benchmark passed locally. The local AppImage started successfully at 23,042,552 bytes downloaded and 60,903,832 bytes extracted, within the existing caps.
- Next step — Start [GL-011](docs/tasks.md#gl-011) from updated main on its own branch. No GL-011 implementation began in this turn.

## Previous GL-009 Handoff

- Date / owner / task / branch — 2026-12-03 / Milad / GL-009 / codex/gl-009
- Completed — Added an indexed child-before-parent walk and a fast native single-tip linear prefix. Retained the libgit2 fallback and the existing lane renderer. Added indexed tests for linear, merge, and octopus histories.
- Verified locally — Three 1,200,000-commit samples with an index measured medians of 388 ms open, 189,380 KiB combined peak RSS, 17 ms first search result, and 61.84 FPS. The same fixture without an index measured 145 ms open, 141,256 KiB combined peak RSS, 22 ms search, and 61.84 FPS. The fixed 12,000-commit fixture passed all enforced budgets.
- Verified in CI — [Run 47045692778](https://github.com/miladmoham1400/gitline/actions/runs/47045692778) benchmarked Linux v6.12 at `adc218676eef25575469234709c2d87185ca223a` with 1,311,256 commits and a complete commit history. The indexed workload passed all budgets: 454 ms cold open, 61.84 FPS, 13 ms first search result, and 202,812 KiB combined peak RSS. Standalone startup was 46 ms. The earlier [run 47045402528](https://github.com/miladmoham1400/gitline/actions/runs/47045402528) passed Linux, Windows, and macOS.
- Package — Local AppImage smoke passed at 23,009,784 bytes downloaded and 60,834,200 bytes extracted, within the existing caps.
- Next step — Start [GL-010](docs/tasks.md#gl-010) from updated main on a new branch. No GL-010 implementation began in this turn.

## Previous Handoff

- Date / owner / task / branch — 2026-12-02 / Milad / GL-008 / codex/gl-008
- Completed — Opened per-file commit comparisons from the changed-files tree. Added inline and side-by-side layouts, word highlighting, syntax coloring, and three whitespace modes. Binary and oversized previews show blob IDs and sizes. Supported images are decoded under byte and pixel limits off the UI thread.
- Verified — [CI run 46958344523](https://github.com/miladmoham1400/gitline/actions/runs/46958344523) passed on Linux, Windows, and macOS under Rosetta at a0d23a1. The follow-up 4823b90 changed only the split QML layout. [Run 46958510599](https://github.com/miladmoham1400/gitline/actions/runs/46958510599) passed on Linux and Windows, with its macOS job awaiting a runner at handoff. A local 580 px render showed both split columns. Tests cover additions, deletions, renames, whitespace, binary images, large-file handling, and stale-result rejection. The final Linux AppImage passed clean startup and both size caps.
- Next step — Create the GL-009 branch from updated main. Add history search and capture documented performance measurements on the fixed fixture and pinned kernel checkout.

## Next Handoff Template

- Date / owner / task ID / branch
- Changes and files
- Verification commands and actual results
- Commit ID or link to changes, if available
- Remaining work or blocker
- First executable step for the next contributor
