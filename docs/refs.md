# Branches and tags

Use **Branch +** or **Tag +** in the repository sidebar to create a ref from the selected history commit or from HEAD when no commit is selected. Choose **Annotated tag** and enter a message to create a tag object. Select a local branch to switch, rename, delete, pin, or hide it. Select a tag to delete it. **Hidden** toggles the display of hidden branches. The active branch always remains visible. Pinning and hiding are local preferences stored per worktree.

Deletion asks for confirmation. GitLane uses Git's normal merged-branch deletion checks and a non-forced branch switch that also protects ignored files. A switch may carry compatible local changes with it. Git refuses overlapping edits. The currently checked-out branch cannot be deleted. Another worktree's checked-out branch cannot be renamed through this sidebar.

Ref writes use the repository queue. Creation, renaming, and deletion are journaled. **Undo ref** restores the latest ref change when its recorded state still matches. Renaming or deleting a branch protects its local Git configuration as well as the affected refs. Undo restores those refs, the applicable HEAD, and that configuration. Git's reflog history and local sidebar preferences are separate from the recovery record.
