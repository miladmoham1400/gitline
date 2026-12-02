# GitLane Project Status

Planning last updated on 2026-12-02.

- Contributor entry point — [AGENTS.md](AGENTS.md)
- Active task — [GL-008](docs/tasks.md#gl-008)
- Current owner — Milad
- Working branch — codex/gl-008
- Next step — Implement and verify file comparison in the selected commit
- Recorded blocker — None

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
| [GL-008](docs/tasks.md#gl-008) | IN_PROGRESS |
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

- Date / owner / task / branch — 2026-12-02 / Milad / GL-007 / codex/gl-007
- Completed — Backed paged history with a QAbstractListModel and rendered visible lanes with a scene-graph QQuickItem. Added mouse and keyboard selection, asynchronous commit metadata, and a collapsible tree of changed files. Merge details compare against the first parent. Root details compare against an empty tree.
- Verified — [CI run 46917593934](https://github.com/miladmoham1400/gitline/actions/runs/46917593934) passed on Linux, Windows, and macOS under Rosetta. UI tests cover mouse and keyboard selection and fewer than 100 instantiated items at both ends of a 2,048-row page. Core tests cover selected metadata, root commits, rename, and file-tree expansion. Local visual checks exercised the OpenGL scene graph and Qt software backend. The Linux AppImage stayed within the size caps and passed clean startup. Tested implementation commit 07df732.
- Next step — Create the GL-008 branch from updated main. Use the selected commit and per-file current/previous paths to add inline and side-by-side diffs.

## Next Handoff Template

- Date / owner / task ID / branch
- Changes and files
- Verification commands and actual results
- Commit ID or link to changes, if available
- Remaining work or blocker
- First executable step for the next contributor
