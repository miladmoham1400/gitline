# GitLane Project Status

Planning last updated on 2026-12-02.

- Contributor entry point — [AGENTS.md](AGENTS.md)
- Active task — [GL-009](docs/tasks.md#gl-009)
- Current owner — Milad
- Working branch — codex/gl-009
- Next step — Replace eager topological graph preparation with a bounded traversal, then run the enforced large-repository benchmark
- Recorded blocker — The unfiltered graph missed the cold-open and RSS budgets on a 1.2-million-commit fixture. Full pinned Linux v6.12 checkout could not be fetched on the reference host.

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
| [GL-009](docs/tasks.md#gl-009) | BLOCKED |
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

- Date / owner / task / branch — 2026-12-02 / Milad / GL-009 / codex/gl-009
- Completed — Implemented five history filters with incremental results and direct parent links. Added a per-commit CI fixture report, reproducible benchmark tooling, and stripped the staged AppImage libraries to stay within the existing size caps.
- Verified locally — Core, Qt Quick, repository smoke tests and AppImage startup and preview passed. The enforced 12,000-commit fixture passed all budgets. The 1,200,000-commit diagnostic measured 6,420 ms open, 875,072 KiB peak RSS, 12 ms to first search result, and 61.79 FPS. See the [benchmark procedure](docs/history-benchmark.md).
- Remaining — Keep GL-009 active. Remove eager preparation for the unfiltered topological graph, preserving parent/child lane correctness. Recheck the large synthetic case, then use a complete checkout at Linux v6.12 and run the documented benchmark with `--kernel` and `--enforce` on the reference machine. Merge only once acceptance passes.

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
