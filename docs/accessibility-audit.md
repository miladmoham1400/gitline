# GL-032 Accessibility Audit

## Verified on Linux

The x86_64 AppImage ran under X11 on a clean Ubuntu 24.04 environment with Git 2.43.0. A synthetic repository was used to open a local folder, navigate a commit graph, stage a selected hunk, commit the staged changes, and inspect the resulting recovery snapshot. The application also opened at 680 × 580 logical pixels, with a second capture at 200% scale. Changes to the header keep the commit history title and HEAD label separate at that size.

| Check | Evidence |
| --- | --- |
| First launch, repository path focus and keyboard activation | [Empty workspace](design/accessibility/onboarding.png) |
| Invalid location and retry action | [Error state](design/accessibility/invalid-path.png) |
| Graph and commit details | [Commit graph](design/accessibility/graph.png) |
| Selectable hunk and distinct keyboard focus | [Patch selection](design/accessibility/patch-selection.png) |
| Verified completed journal and restore action | [Recovery timeline](design/accessibility/recovery.png) |
| Minimum window at 200% scale in the light theme | [HiDPI history](design/accessibility/hidpi-history.png) |

The Qt Quick suite checks the editable repository path role, accessible button actions and selection, password-field protection semantics, keyboard activation, and contrast. The Linux AT-SPI bridge separately exposed the editable path with initial focus, the onboarding heading and invalid-path alert, and the command palette with focus restored after Escape. The AT-SPI check exercised the native accessibility tree. Spoken output was not assessed.

The measured ratios below are the minima for the shared text roles and tested surfaces. The check uses the WCAG thresholds as benchmarks for those color pairs. [Text contrast](https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html) · [Non-text contrast](https://www.w3.org/WAI/WCAG22/Understanding/non-text-contrast.html)

| Theme | Text | Focus ring |
| --- | ---: | ---: |
| Dark | 6.25:1 | 7.62:1 |
| Light | 5.71:1 | 7.31:1 |
| High contrast | 6.81:1 | 7.59:1 |

## Deferred Windows and macOS checks

When these platforms return to scope, run the pinned Release build, Core and Quick suites, and repository smoke on the candidate revision. With a native screen reader, repeat onboarding, invalid-path recovery, palette focus restoration, history selection, hunk staging, and journal review. Check minimum window size, system scaling at 100% and 200% or the nearest available equivalents, dark/light/high-contrast themes, and loading and empty states. Save screenshots and record the screen reader, OS build, scaling, and any failures.

| Platform | Assistive technology | Result |
| --- | --- | --- |
| Windows x64 | Narrator or NVDA | Deferred |
| macOS Apple Silicon with Rosetta 2 | VoiceOver | Deferred |
