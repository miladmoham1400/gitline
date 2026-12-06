# Contributing to GitLane

Read [AGENTS.md](AGENTS.md) for toolchain setup, the branch workflow, and test commands. [STATUS.md](STATUS.md) names the active owner and the next ready task. Coordinate a handoff before taking over work. This repository uses one task branch at a time.

## Architecture

| Layer | Responsibility |
| --- | --- |
| `src/app` | Qt Quick views, ViewModels, repository sessions, virtualized history, and application state. |
| `src/core` | libgit2 repository inspection, commit graph, diffs, and repository snapshots. |
| `src/services` | Worker-side Git CLI integration, protected mutations, recovery, local repository tools, and hosting. |
| `tests/core`, `tests/quick` | Repository fixtures and tests for service behavior, ViewModels, keyboard navigation, and QML. |

Keep Git and network work off the UI thread. Keep mutations in the protected write queue and verify refs, index, and worktree behavior independently. Keep credentials and sensitive diagnostics out of logs, fixtures, and screenshots.

Build with the pinned Qt SDK, run the Core and Qt Quick suites, and run application and repository smoke tests. For visible changes, exercise a minimum-size window, keyboard focus, and empty and error states. See the [accessibility audit](docs/accessibility-audit.md) for platform evidence and checks.
