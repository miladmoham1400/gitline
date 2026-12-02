# Product Specification Coverage

This map uses the original [product and technical spec](product-spec.md). Task status and ownership are recorded in [STATUS.md](../STATUS.md). Task IDs link to the implementation plan.

| Source section | Task coverage |
| --- | --- |
| 1–3. Overview, goals, exclusions, design | Cross-milestone requirements, [GL-001](tasks.md#gl-001), [GL-003](tasks.md#gl-003), [GL-009](tasks.md#gl-009), [GL-011](tasks.md#gl-011), [GL-012](tasks.md#gl-012), [GL-021](tasks.md#gl-021) |
| 4–5. Stack, layers, threading, snapshots | [GL-001](tasks.md#gl-001), [GL-002](tasks.md#gl-002), [GL-004](tasks.md#gl-004), [GL-005](tasks.md#gl-005), [GL-010](tasks.md#gl-010), [GL-011](tasks.md#gl-011), [GL-025](tasks.md#gl-025), [GL-027](tasks.md#gl-027) |
| 6.1–6.2. Repository sessions and Git backends | [GL-004](tasks.md#gl-004), [GL-005](tasks.md#gl-005), [GL-010](tasks.md#gl-010), [GL-011](tasks.md#gl-011), [GL-016](tasks.md#gl-016) |
| 6.3–6.4. Commit graph, diff, and patches | [GL-006](tasks.md#gl-006), [GL-007](tasks.md#gl-007), [GL-008](tasks.md#gl-008), [GL-009](tasks.md#gl-009), [GL-014](tasks.md#gl-014), [GL-018](tasks.md#gl-018) |
| 6.5–6.6. Mutations, undo, conflicts | [GL-011 through GL-022](tasks.md#gl-011), [GL-029](tasks.md#gl-029), [GL-030](tasks.md#gl-030) |
| 6.7–6.8. Hosting and optional AI | [GL-025](tasks.md#gl-025), [GL-026](tasks.md#gl-026), [GL-027](tasks.md#gl-027), [GL-028](tasks.md#gl-028), post-1.0 providers |
| 6.9–6.11. Settings, repository health, UI modules | [GL-003](tasks.md#gl-003), [GL-004](tasks.md#gl-004), [GL-005](tasks.md#gl-005), [GL-007](tasks.md#gl-007), [GL-008](tasks.md#gl-008), [GL-013](tasks.md#gl-013), [GL-016](tasks.md#gl-016), [GL-018 through GL-023](tasks.md#gl-018), [GL-025](tasks.md#gl-025), [GL-026](tasks.md#gl-026), [GL-029](tasks.md#gl-029), [GL-031](tasks.md#gl-031), [GL-032](tasks.md#gl-032), post-1.0 terminal |
| 7–9. Performance, privacy, testing | Cross-milestone requirements, [GL-002](tasks.md#gl-002), [GL-004](tasks.md#gl-004), [GL-006](tasks.md#gl-006), [GL-009](tasks.md#gl-009), [GL-010](tasks.md#gl-010), [GL-012 through GL-016](tasks.md#gl-012), [GL-018](tasks.md#gl-018), [GL-021](tasks.md#gl-021), [GL-025 through GL-028](tasks.md#gl-025), [GL-033](tasks.md#gl-033) |
| 10–11. Packages, releases, milestones, backlog | [GL-003](tasks.md#gl-003), [GL-017](tasks.md#gl-017), [GL-024](tasks.md#gl-024), [GL-032](tasks.md#gl-032), [GL-033](tasks.md#gl-033), M0–M9 sections, post-1.0 backlog |
| 12–13. Risks and open decisions | [GL-001](tasks.md#gl-001), [GL-002](tasks.md#gl-002), [GL-003](tasks.md#gl-003), [GL-006](tasks.md#gl-006), [GL-009](tasks.md#gl-009), [GL-012](tasks.md#gl-012), [GL-017](tasks.md#gl-017), [GL-021](tasks.md#gl-021), [GL-024](tasks.md#gl-024), [decision log](decisions.md) |

## Scope and interpretation

- **AI and repository health.** The source leaves the AI release open and describes repository health both in M8 and as a post-1.0 candidate. GL-001 records both targets and updates the task order if either is deferred.
- **Review comments.** Read support is in the hosting tasks. GL-001 sets the release target for writing review comments. The assigned release needs a dedicated implementation task.
- **Status latency.** GL-010 reconciles the 100 ms status target with the suggested 150 ms watcher debounce and tests the per-fixture latency.
- **Undo.** Queueing and recovery precede local mutations. Local destructive operations have recovery tests. Remote operations document recovery limits because local backup refs cannot guarantee reversal of shared remote changes.
- **Installer size.** The source provides performance budgets and package formats. GL-003 adds a measured size baseline and caps per platform, format, and architecture, and release tasks check them.
- **Estimates and competitive positioning.** The source's part-time dates are estimates. GL-032 uses concrete demos of three differentiators as release evidence.
