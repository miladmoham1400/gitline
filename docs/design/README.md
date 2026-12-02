# GitLane design reference

The GL-003 preview uses a sample repository. Start the regular shell without arguments for the empty workspace. The preview does not open a repository or perform Git operations. The sample lane drawing is a visual reference for the production graph in GL-007.

## Layout

- **Standard, 1280 × 800.** Branches and refs on the left, commit lanes and messages in the center, and staged and unstaged files on the right. Dates and short SHAs remain visible. Selecting Changes opens the full staging view and diff.
- **Compact, 760 × 620.** History and Changes share one workspace. The sidebar is hidden in the prototype. The current branch remains visible above the content. The viewport and file list leave room for the commit input and action.
- **Visual identity.** The original GitLane mark is a branching line on a violet tile. No external fonts or image dependencies are shipped.

| | Standard | Compact |
| --- | --- | --- |
| Dark | [History and staging overview](dark-standard.png) | [History](dark-compact.png) |
| Light | [History and staging overview](light-standard.png) | [Staging and diff](light-compact.png) |

## Tokens

[Theme.qml](../../src/app/Theme.qml) is the source of truth for the shell. Use the system UI font and a system monospace font for SHAs and code. Use 12 px for secondary labels, 14 px for body text, and 21 px for workspace headings. Default panel padding is 20 px, spacing is 12 px, and component corner radius is 8 px. Compact staging uses 16 px padding and 8 px spacing.

| Token | Dark | Light | Role |
| --- | --- | --- | --- |
| Canvas | `#10121a` | `#f5f6fa` | Work area |
| Surface | `#181b26` | `#ffffff` | Panels and rows |
| Raised | `#222638` | `#f0f0f8` | Controls and headers |
| Border | `#30364a` | `#d9dce8` | Dividers and control outline |
| Main text | `#f0f1f8` | `#202437` | Titles and primary content |
| Secondary text | `#a8b1c9` | `#515c72` | Metadata and labels |
| Accent | `#b2a1ff` | `#5544bd` | Main lane, selection, and keyboard focus |
| Selection fill | `#30264d` | `#eeeaff` | Selected rows and tabs |
| Added | `#6ce0ad` | `#137053` | Added lines and secondary lane |
| Modified | `#f2bc71` | `#875007` | Modified paths |
| Error/removed | `#ff9aae` | `#a1324a` | Errors and removed lines |

## States

- **Empty.** Show an empty workspace with a readable explanation. Repository selection belongs to GL-005.
- **Loading.** Keep the shell visible and communicate that metadata is being read.
- **Error.** Keep the shell usable and explain the missing or inaccessible repository.
- **Ready.** Use separated lists for staged and unstaged files. Preserve the selected row when the theme changes. File status uses both text and color. The preview keeps Commit disabled because it uses sample data.
- **Keyboard focus.** Theme and workspace buttons expose accessible names and actions, show a focus border, and respond to Space and Enter.

## Capture the reference

Run an X11 session or Xvfb on Linux with the software Qt Quick backend. Use the built Release binary with `--design-preview` and `--capture-design <png>`. Add `--light` for the light theme, `--compact` for 760 × 620, and `--staging` to capture the expanded staging view.
