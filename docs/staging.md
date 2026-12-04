# Stage files and create commits

Open **Changes** in an active repository. **Stage** copies the selected file's current worktree state into the index. **Unstage** restores the selected index entry from HEAD, or removes it from the index before the first commit. A path with both staged and unstaged changes appears in both lists. Unstaging leaves its worktree contents in place.

Write the message and select **Commit staged files**. GitLane reads the configured `commit.template` for a fresh draft and strips template comments when Git commits the message. Drafts are separate per tab and retained when an operation fails. Select **Amend** to start with the current commit's message and replace that commit with the staged index. Amend is available after the first commit and outside an in-progress merge, rebase, or cherry-pick.

Writes use system Git through the shared repository queue. Git runs its configured hooks and signing normally. A failed operation leaves the message available for retry. The recovery journal preserves the index before every stage, unstage, commit, and amend, and protects HEAD and the current branch for commits. A protected write is refused if the index cannot be snapshotted. Recovery protects the operation's declared scopes. A custom hook that rewrites unrelated worktree files is responsible for those changes.
