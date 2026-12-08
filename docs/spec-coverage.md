# Product Specification Coverage

This map uses the original [product and technical spec](product-spec.md). Task status and ownership are recorded in [STATUS.md](../STATUS.md). Task IDs link to the implementation plan.

| Source section | Task coverage |
| --- | --- |
| 1–3. Overview, goals, exclusions, design | Cross-milestone requirements, [GL-001](tasks.md#gl-001), [GL-003](tasks.md#gl-003), [GL-009](tasks.md#gl-009), [GL-011](tasks.md#gl-011), [GL-012](tasks.md#gl-012), [GL-021](tasks.md#gl-021) |
| 4–5. Stack, layers, threading, snapshots | [GL-001](tasks.md#gl-001), [GL-002](tasks.md#gl-002), [GL-004](tasks.md#gl-004), [GL-005](tasks.md#gl-005), [GL-010](tasks.md#gl-010), [GL-011](tasks.md#gl-011), [GL-025](tasks.md#gl-025), [GL-027](tasks.md#gl-027) |
| 6.1–6.2. Repository sessions and Git backends | [GL-004](tasks.md#gl-004), [GL-005](tasks.md#gl-005), [GL-010](tasks.md#gl-010), [GL-011](tasks.md#gl-011), [GL-016](tasks.md#gl-016) |
| 6.3–6.4. Commit graph, diff, and patches | [GL-006](tasks.md#gl-006), [GL-007](tasks.md#gl-007), [GL-008](tasks.md#gl-008), [GL-009](tasks.md#gl-009), [GL-014](tasks.md#gl-014), [GL-018](tasks.md#gl-018) |
| 6.5–6.6. Mutations, undo, conflicts | [GL-011 through GL-022](tasks.md#gl-011), [GL-029](tasks.md#gl-029), [GL-030](tasks.md#gl-030) |
| 6.7–6.8. Hosting and optional AI | [GL-025](tasks.md#gl-025), [GL-026](tasks.md#gl-026), post-v1.0 [GL-027](tasks.md#gl-027) and [GL-028](tasks.md#gl-028), post-v1.0 providers |
| 6.9–6.11. Settings, repository health, UI modules | [GL-003](tasks.md#gl-003), [GL-004](tasks.md#gl-004), [GL-005](tasks.md#gl-005), [GL-007](tasks.md#gl-007), [GL-008](tasks.md#gl-008), [GL-013](tasks.md#gl-013), [GL-016](tasks.md#gl-016), [GL-018 through GL-023](tasks.md#gl-018), [GL-025](tasks.md#gl-025), [GL-026](tasks.md#gl-026), [GL-029](tasks.md#gl-029), [GL-031](tasks.md#gl-031), [GL-032](tasks.md#gl-032), post-1.0 terminal |
| 7–9. Performance, privacy, testing | Cross-milestone requirements, [GL-002](tasks.md#gl-002), [GL-004](tasks.md#gl-004), [GL-006](tasks.md#gl-006), [GL-009](tasks.md#gl-009), [GL-010](tasks.md#gl-010), [GL-012 through GL-016](tasks.md#gl-012), [GL-018](tasks.md#gl-018), [GL-021](tasks.md#gl-021), [GL-025](tasks.md#gl-025), [GL-026](tasks.md#gl-026), post-v1.0 [GL-027](tasks.md#gl-027) and [GL-028](tasks.md#gl-028), [GL-033](tasks.md#gl-033) |
| 10–11. Packages, releases, milestones, backlog | [GL-003](tasks.md#gl-003), [GL-017](tasks.md#gl-017), [GL-024](tasks.md#gl-024), [GL-032](tasks.md#gl-032), [GL-033](tasks.md#gl-033), [GL-034](tasks.md#gl-034), [GL-037](tasks.md#gl-037), M0–M9 sections, post-1.0 backlog |
| 12–13. Risks and kickoff decisions | [GL-001](tasks.md#gl-001), [GL-002](tasks.md#gl-002), [GL-003](tasks.md#gl-003), [GL-006](tasks.md#gl-006), [GL-009](tasks.md#gl-009), [GL-012](tasks.md#gl-012), [GL-017](tasks.md#gl-017), [GL-021](tasks.md#gl-021), [GL-024](tasks.md#gl-024), [decision log](decisions.md) |

## Scope and interpretation

- **AI scope, resolved in GL-001.** v1.0 excludes AI functionality, model and provider selection or integration, AI-powered repository health analysis, automated code review, and any dependencies, configuration, or infrastructure solely for future AI. Specified AI capabilities remain in the post-v1.0 backlog, with v1.0 independent of those tasks. Non-AI repository inspection and validation, including GL-031, retain their existing scope and acceptance criteria.
- **Review comments.** Read support is in the hosting tasks. Read support ships in v1.0. Writing review comments is scheduled in [GL-035](tasks.md#gl-035) for after v1.1. Any future AI-powered review must generate and publish comments in separate operations. Each publication to GitHub or another remote requires explicit user approval, and automatic publication is prohibited.
- **Status latency, resolved in GL-010.** File-system notifications use a trailing 150 ms debounce. On the fixed 10,000-file fixture, execution from refresh start through application of the UI model update takes less than 100 ms, measured separately from debounce and excluding the debounce interval from the execution budget. Git operations and expensive scanning remain off the UI thread. Automated scenarios cover coalescing, scope routing, UI responsiveness, eventual latest state, and rejection of stale results.
- **Toolchain, resolved in GL-002.** Use Qt 5.14.2 with qmake and C++17, replacing Qt 6, CMake, and C++20. Pin the Qt 5.14.2 SDK and libgit2, use the same versions locally and in CI, and avoid Qt 6-only APIs. The approved macOS target uses the x86_64 Qt SDK under Rosetta 2 on Apple Silicon for CI and v1.0 package validation.
- **Undo.** Queueing and recovery precede local mutations. Local destructive operations have recovery tests. Remote operations document recovery limits because local backup refs cannot guarantee reversal of shared remote changes.
- **Installer size.** The source provides performance budgets and package formats. GL-003 adds a measured size baseline and caps per platform, format, and architecture, and release tasks check them.
- **Estimates and competitive positioning.** The source's part-time dates are estimates. GL-032 uses concrete demos of three differentiators as release evidence.

- **Current delivery scope.** GL-032 and GL-033 target Linux x86_64. GL-017 and GL-024 retain the verified Linux candidates. GL-034 is deferred until Windows delivery resumes. Native Windows and macOS checks remain documented for future delivery.
- **Repository maintenance.** GL-031 covers local health inspection and maintenance planning in v1.0. [GL-036](tasks.md#gl-036) defines separate execution and recovery requirements after v1.0.
