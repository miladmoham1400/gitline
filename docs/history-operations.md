# Core history operations

Open the refs sidebar and drag a local branch onto the checked-out local branch. GitLane shows the source and destination and requires confirmation. You can also focus the source branch, press Enter, and choose **Preview merge**. The preview binds the source commit, destination HEAD, and repository tab. If either branch moves, open a fresh preview.

Select a commit and open **Actions** to cherry-pick, revert, or reset to it. Cherry-pick and revert use the first parent as the mainline when the selected commit is a merge. Soft reset moves HEAD and preserves the index and working files. Mixed reset also replaces the index. Hard reset also replaces affected working files, including untracked files that obstruct tracked target paths. Review the confirmation before running any reset.

For a combined change view, select a commit and choose **Set as comparison base**. Select a different commit and choose **Compare from**. The range shows the net change between the two commit trees. Open any changed file to use the usual inline, side-by-side, binary, and whitespace options. **Show single commit** returns to the selected commit's first-parent view.

## Recovery

Merge, cherry-pick, and revert require clean tracked files and no in-progress Git operation. A merge can fast-forward or create a merge commit. This version requires a single merge base and disables automatic rename detection for protected history writes so it can bound the affected paths. Disjoint histories, multiple merge bases, unsupported path layouts, and snapshots outside the recovery budget are refused. Protected scopes include HEAD, the active branch ref, the index as needed, worktree paths as needed, and the per-worktree Git operation markers. Git hooks, reflogs, and external effects are outside the undo snapshot.

If Git leaves a conflict, **Undo history** restores the pre-operation state when the affected paths, refs, index, and operation markers still match the sealed journal. If you have already edited the conflict, Undo refuses to overwrite your work. The conflict editor and in-app conflict resolution are tracked in [GL-019](tasks.md#gl-019). For an interrupted journal, use the [recovery contract](recovery.md).

## Verification

Run the Core fixture `protectedHistoryOperations` against Git 2.43 or later. It covers fast-forward and two-parent merges, cherry-pick, revert, all reset modes, the range comparison, stale-source and dirty-tree refusal, and conflict recovery. Run `HistoryMergePreview::test_dragRequiresExplicitConfirmation` with the Qt Quick test runner to exercise the drag, preview, stale HEAD guard, and confirmation.

## Predicting rebase conflicts

Opening the rebase planner simulates the original replay order over the selected upstream. After moving a commit in the interactive planner, choose **Check this order** to simulate the revised order. Changing a commit message or combining adjacent commits does not change the intermediate trees used for prediction.

The worker uses a temporary bare repository with a read-only alternate for the original objects. Each replay step uses an in-memory index and writes any result only to the temporary object store. The temporary directory is removed on success, on the first conflict, and on error. No checkout, hook, or external merge driver runs during prediction. The result reports the first commit that conflicts and up to 200 paths at that step. Later conflicts may appear after resolution. Differences between libgit2's merge implementation and the real Git rebase can still affect the result. The existing rebase preflight validates the live refs, index, and worktree before execution.

The simulation uses libgit2's [in-memory cherry-pick](https://libgit2.org/docs/reference/main/cherrypick/git_cherrypick_commit.html) and [read-only object alternates](https://libgit2.org/docs/reference/v1.9.5/odb/git_odb_add_disk_alternate.html).
