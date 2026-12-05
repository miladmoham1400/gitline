# Productivity tools

## Commands and shortcuts

Open **Commands** or press **Ctrl+Shift+P** with the default bindings. Type any ordered part of a command name or its keywords, use the arrow keys to select a result, and press Enter. The palette lists enabled actions for the current repository. Commands that need a file, branch, remote, or confirmation open the corresponding workflow. Escape closes the palette.

Open **Preferences** from the palette or use **Ctrl+,**. Select **Application** to modify the active profile or **This worktree** for isolated overrides. To change a shortcut, select its command and enter a single combination such as `Ctrl+Shift+P` or `F4`. Save an empty value to disable it, or use **Inherit shortcut** to remove a worktree override. GitLane rejects duplicate assignments. If switching profiles introduces a duplicate with an existing worktree override, the worktree assignment takes precedence and Preferences reports the conflict.

Create a named profile to copy the active profile's theme, shortcut customizations, and Git Flow branch settings. You can switch profiles globally or for an individual worktree. Choose Dark, Light, or High contrast. Settings use JSON in Qt's application config directory. Application profiles share `settings.json` with unrelated settings such as the Git executable. Each canonical worktree has a separate override file under `repositories/`. **Reset worktree overrides** restores profile inheritance.

## File history and blame

Open **File history** or **Blame** from a file diff or from the palette. You can also enter a repository-relative path. Queries start at the selected commit, or at HEAD when there is no selection. File history follows detected renames along that history. Select a non-deleted history row to show blame for the path and revision in that row. Blame shows the originating commit and author for each line in the selected committed text file.

File history uses system Git and shows up to 200 commits. Blame uses libgit2 and shows up to 3,000 lines for a regular text blob of up to 256 KiB. File inspection runs on the repository worker and does not change repository state.

## Git Flow

Open **Git Flow** in the palette. Set the primary and development branch names in Preferences, or use the defaults `main` and `develop`. Start Feature and Release branches from development and Hotfix branches from primary. Review the base commit and new ref before creating the branch, then use the usual sidebar action to switch to it.

To finish a feature, check out development. To finish a release or hotfix, run the reviewed merge on primary and development separately. GitLane verifies the reviewed source and target and uses the existing recovery-protected branch and merge operations. Resolve conflicts in **Conflicts** and review local undo in **Recovery**.

The Core fixtures cover profile persistence and shortcut conflicts, renamed file history and blame, and Git Flow branch creation and recovery. The Qt Quick fixtures exercise the shortcut, fuzzy search, keyboard activation, and navigation to Preferences and file inspection.
