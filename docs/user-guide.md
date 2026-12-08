# GitLane User Guide

## Open a repository

Choose **Enter repository path** on the empty screen to browse and open a folder. You can also type or paste a local path in the top bar and press Enter or **Open repository**. With an empty path field, **Open repository** opens the folder picker. Each repository or linked worktree opens in its own tab. Use **Remote → Clone** to create a local checkout. If a location cannot be opened, choose **Try another path** and check that the folder contains a readable Git repository.

## Inspect and stage changes

Choose **History** to view the commit graph. When the history list has focus, use the arrow keys, Page Up, Page Down, Home, and End. Select a commit and file to inspect its diff. Select **Changes** to inspect staged and unstaged files. Choose **Review** beside a file to select a hunk or individual lines, then choose the corresponding stage or unstage action. Enter a commit message and confirm **Commit staged files**.

## Rewrite and recover history

Use a commit's **Actions** menu or the refs sidebar to preview a history operation. The rebase planner can predict the first likely conflict and suggest an autosquash order. Use **Recovery** to inspect recent reference changes and available local snapshots. A journal entry must pass validation before restore becomes available. See the [history guide](history-operations.md).

## Navigate with the keyboard

Use Tab and Shift+Tab to move between controls and Enter or Space to activate buttons. The command palette opens with Ctrl+Shift+P by default. Use Up and Down to choose a command, Enter to run it, or Escape to close the palette. **Preferences** provides named profiles, shortcut overrides, and a high-contrast theme.

## Work with hosting and repository health

Open **GitHub** or **GitLab** to inspect pull or merge requests. Use **Attention** to combine requests from your connected accounts. Use **Repository tools → Health** to check local files and branches. The health panel also provides storage figures for planning maintenance. See [GitHub](github-hosting.md), [GitLab](gitlab-hosting.md), and [repository health](repository-health.md).
