# Git write operations

Use the ViewModel's C++ operation interface. Give each operation a user-facing summary and a forward plan of structured Git argument lists. Each step declares the possible effects on HEAD, shared refs, the index, or the working tree. Plans require recovery by default. A caller must explicitly classify a non-destructive plan as safe before it can run in GL-011.

- `previewWrite(operation)` returns the summary, potential scopes, and recovery and undo availability without starting a command or writing repository data.
- `runWrite(tabId, operation)` returns an operation ID. The ViewModel uses the executable validated by its Git capability probe and the open tab's canonical Git paths. Keep user-supplied values as separate arguments and use Git's pathspec separator where supported.
- `undoWrite(tabId, operation)` submits the recovery plan to the same queue and reports `RecoveryRequired` in GL-011. GL-012 owns durable backups, journal creation, and verification required to authorize undo or destructive operations.

The canonical common Git directory defines a FIFO lane. Tabs and linked worktrees that refer to the same common directory share their lane. An unrelated repository has its own lane. Commands and synchronous hooks on one lane finish before the next write on that lane begins. The queue runs Git outside the UI thread through the existing Git CLI transport.

Observe `writeStateChanged`, `writeProgressChanged`, and `writeFinished` by operation ID. Progress combines Git's reported percentages and completed steps. `Failed` indicates that no command with potential effects started. `PartialFailure` means a started command may have changed state or earlier steps finished. The result includes completed steps, the last command's exit code, and the conservative union of affected scopes. A failed operation does not automatically roll back an earlier write.

Cancellation removes pending jobs immediately. For an active job, `Cancelling` stops further steps after the active Git command and its synchronous hooks finish. `Cancelled` can therefore report completed steps and affected scopes. If the in-flight command completes the whole plan, report `Succeeded`. If it fails after a possible mutation, report `PartialFailure`. Recovery after forced exit belongs to GL-012.

Any started command triggers a scoped refresh on completion, including after partial failure or mid-plan cancellation. HEAD, index, and worktree changes are local to the target unless the operation also touched shared refs. Shared ref changes refresh refs and resolved HEAD in each linked worktree. Watcher notifications and explicit completion signals join the same debounce.
