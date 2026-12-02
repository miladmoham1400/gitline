# GitLane Project Status

Planning last updated on 2026-12-02.

- Contributor entry point — [AGENTS.md](AGENTS.md)
- Active task — [GL-002](docs/tasks.md#gl-002)
- Current owner — Milad
- Working branch — codex/gl-002
- Next step — Decide whether to accept Rosetta compatibility or adopt a Qt SDK with native arm64 support
- Recorded blocker — Qt 5.14.2 has an Intel-only macOS desktop SDK. Native macOS arm64 acceptance awaits a release architecture or Qt toolchain decision.

## Task Status

TODO means work has not started. IN_PROGRESS means work is underway. BLOCKED means the active task has a documented blocker. DONE means completion has supporting acceptance evidence. At most one task can be IN_PROGRESS or BLOCKED at a time.

| Task | Status |
| --- | --- |
| [GL-001](docs/tasks.md#gl-001) | DONE |
| [GL-002](docs/tasks.md#gl-002) | BLOCKED |
| [GL-003](docs/tasks.md#gl-003) | TODO |
| [GL-004](docs/tasks.md#gl-004) | TODO |
| [GL-005](docs/tasks.md#gl-005) | TODO |
| [GL-006](docs/tasks.md#gl-006) | TODO |
| [GL-007](docs/tasks.md#gl-007) | TODO |
| [GL-008](docs/tasks.md#gl-008) | TODO |
| [GL-009](docs/tasks.md#gl-009) | TODO |
| [GL-010](docs/tasks.md#gl-010) | TODO |
| [GL-011](docs/tasks.md#gl-011) | TODO |
| [GL-012](docs/tasks.md#gl-012) | TODO |
| [GL-013](docs/tasks.md#gl-013) | TODO |
| [GL-014](docs/tasks.md#gl-014) | TODO |
| [GL-015](docs/tasks.md#gl-015) | TODO |
| [GL-016](docs/tasks.md#gl-016) | TODO |
| [GL-017](docs/tasks.md#gl-017) | TODO |
| [GL-018](docs/tasks.md#gl-018) | TODO |
| [GL-019](docs/tasks.md#gl-019) | TODO |
| [GL-020](docs/tasks.md#gl-020) | TODO |
| [GL-021](docs/tasks.md#gl-021) | TODO |
| [GL-022](docs/tasks.md#gl-022) | TODO |
| [GL-023](docs/tasks.md#gl-023) | TODO |
| [GL-024](docs/tasks.md#gl-024) | TODO |
| [GL-025](docs/tasks.md#gl-025) | TODO |
| [GL-026](docs/tasks.md#gl-026) | TODO |
| [GL-027](docs/tasks.md#gl-027) | TODO |
| [GL-028](docs/tasks.md#gl-028) | TODO |
| [GL-029](docs/tasks.md#gl-029) | TODO |
| [GL-030](docs/tasks.md#gl-030) | TODO |
| [GL-031](docs/tasks.md#gl-031) | TODO |
| [GL-032](docs/tasks.md#gl-032) | TODO |
| [GL-033](docs/tasks.md#gl-033) | TODO |

## Latest Handoff

- Date / owner / task / branch — 2026-12-02 / Milad / GL-002 / codex/gl-002
- Progress — Added the qmake C++17 Core, QObject ViewModel, QML shell, pinned Qt and libgit2 setup, QtTest and Qt Quick Test smoke targets, and a GitHub Actions matrix. Setup and test commands are in AGENTS.md.
- Verified on Linux x86_64 — Built with qmake 3.1, Qt 5.14.2, and libgit2 1.9.7. The QtTest, Qt Quick Test, and application smoke runs passed. The workflow passed actionlint.
- Verified from fresh checkouts — [GitHub Actions run 46891086718](https://github.com/miladmoham1400/gitline/actions/runs/46891086718) passed on Linux x86_64, Windows x64, and Apple Silicon under Rosetta. The tested implementation commit is ea35e8b.
- Next step — Decide whether to accept Rosetta compatibility or adopt a Qt SDK with native arm64 support. Native macOS arm64 remains an open acceptance criterion. Resume GL-002 after the decision.

## Next Handoff Template

- Date / owner / task ID / branch
- Changes and files
- Verification commands and actual results
- Commit ID or link to changes, if available
- Remaining work or blocker
- First executable step for the next contributor
