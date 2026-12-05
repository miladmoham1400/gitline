# Rebase

Drag the checked-out local branch onto a different local or remote-tracking branch in the refs sidebar. For keyboard access, select a local upstream and choose **Preview rebase**, or activate a remote-tracking branch row. The preview shows the branch that will move, its current commit, the upstream commit, and the commits to replay in oldest-first order. The upstream ref stays unchanged. Confirm **Rebase** to use that order. GitLane verifies both refs again before running Git.

Enable **Interactive** to edit the plan. Drag a commit's handle to reorder it or use **Move up** and **Move down**. Select **Reword** to change its message, **Squash** to combine it and preserve both messages, or **Fixup** to combine it and keep the previous message. The first commit must be Pick or Reword. Reword accepts UTF-8 messages up to 2 KiB. The generated plan has a 16 KiB limit.

The starting branch must be checked out with clean tracked files. GitLane supports a linear replay of up to 128 commits with one common base. It refuses incompatible path layouts, oversized recovery snapshots, and pending operations. The native Git merge backend runs without autostash, autosquash, or automatic updates to other refs. Hook side effects and reflogs follow the [recovery contract](recovery.md).

## Conflicts and recovery

Open **Conflicts** to stage your resolutions. **Continue** resumes the native rebase when all paths are resolved. **Abort operation** restores the original branch and requires confirmation. In-progress operations using the apply backend, autostash, extra ref updates, or unsupported interactive directives must be managed in Git directly.

The write queue snapshots the active branch, HEAD, index, affected worktree files, and native rebase state. **Undo history** restores the previous recorded state if the journal still matches. After a successful rebase with stops, undo the continuation, staged resolutions, and the initial rebase in reverse order to recover the original history. A journal can also restore the stopped rebase after an abort. Recovery refuses to overwrite subsequent edits.

Run Core's `rebasesAndRestoresRealHistory` and `continuesAndAbortsConflictedRebase` fixtures to verify the generated history, stale-ref guard, and conflict recovery. Run Qt Quick's `RebasePlannerView` test to verify the sidebar preview, drag reorder, editing, and confirmation.
