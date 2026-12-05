# Clone and synchronize repositories

Open **Remote** in the repository bar. **Clone** accepts a Git URL without embedded credentials or a local repository path and clones into a new folder. The cloned repository opens after success. **Synchronize** uses a configured remote. For pull and push, the branch field defaults to the current branch's upstream when the selected remote matches, or to the current local branch name. You can enter a different remote branch explicitly.

**Fetch** updates remote-tracking branches and leaves the local branch, index, and worktree in place. It limits refspecs to the remote-tracking namespace. **Pull** fetches the selected branch and only fast-forwards the current branch. Git refuses divergence and edits that would be overwritten, including ignored files. **Push** sends the selected local commit to one explicit remote branch. GitLane does not fetch or update submodules through these commands, and fetch does not import tags.

**Review force push** displays the expected remote commit from the local tracking ref. Confirmation sends an explicit `--force-with-lease=refs/heads/<branch>:<expected-oid>`. Git rejects the operation if the destination no longer matches. Fetch and review again after a stale lease. A local recovery record cannot undo a remote publication. The remote operations in this panel do not create local undo entries.

Git commands run off the UI thread through the repository queue. Git's configured credential helpers, SSH agent, and graphical prompts can supply authentication. Terminal prompts are disabled. The UI displays progress and fixed diagnostics without raw Git output or remote URLs. Git tracing and curl verbosity inherited from the environment are disabled for subprocesses.
