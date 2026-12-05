# Conflict editor

Open **Conflicts** in the repository toolbar when Git reports unmerged paths or an active merge, cherry-pick, or revert. Select a path to inspect the index stages. Base, Ours, and Theirs are Git's stage 1, 2, and 3. **File absent** represents a missing stage, such as a modify/delete conflict.

For text, use **Previous** and **Next** to navigate conflict hunks. **Accept ours**, **Accept theirs**, and **Accept both** resolve the selected hunk. Both places ours before theirs. The result retains automatically merged changes between hunks. **Edit result** accepts arbitrary text, and **Stage result** writes and stages it. For binary files, use **Stage ours** or **Stage theirs**. Whole-side resolution stages the exact side object and mode. Choosing a missing side stages a deletion.

A rename conflict can occupy several index paths. For a recognized rename group, a whole-side choice retains that side's destination and clears the other unmerged paths. An edited text result can be saved at one of the group's paths. Ambiguous layouts and non-regular entries are refused. Text hunk previews are limited to 512 KiB per side. Whole-side resolution supports regular file blobs up to 2 MiB per side. An edited result starts from the hunk choices when complete, or from the current working file when available.

GitLane checks the index stages and working files again immediately before staging. If another process changed the conflict, reopen it to load the latest state. The write queue journals the affected files and index. **Undo history** restores the last action if its recorded state still matches.

After you resolve all paths, **Continue** resumes a merge, a single cherry-pick or revert, or a supported [rebase](rebase.md). **Abort operation** requires confirmation and can be used before or after staging resolutions. Native Git may refuse abort when worktree changes obstruct it. The editor supports single cherry-pick and revert operations. Use Git directly for sequences of cherry-picks or reverts. GitLane also refuses to abort a merge with a pending autostash.

Run Core's `resolvesRealGitConflicts` test and Qt Quick's `ConflictEditorView` test to verify staging, rename resolution, and the continuation and abort controls.
