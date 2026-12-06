# localgit

localgit is a desktop Git client for working with local repositories, reviewing changes, and inspecting or managing history. It uses Qt Quick and libgit2 with system Git for command-line workflows.

![Desktop demo showing a branch and merge in the commit graph, selection of a hunk for staging, and a reviewed recovery snapshot.](docs/design/accessibility/workflow.gif)

The demo follows the commit graph, hunk staging, and recovery snapshot review.

- Open several repositories or worktrees in separate tabs and search their histories by message, author, commit ID, path, or date.
- Review inline or side-by-side diffs and stage whole files, hunks, or selected lines.
- Preview a rebase, inspect likely conflicts, split commits by file, and recover supported local operations.
- Inspect repository health locally, or use the GitHub and GitLab panels to work with remote change requests.

[User guide](docs/user-guide.md) · [Build instructions](AGENTS.md#build-and-test-gitlane) · [Contributing](CONTRIBUTING.md) · [Project status](STATUS.md)
