# Working tree refresh benchmark

GL-010 uses a trailing 150 ms debounce per open worktree. Notifications merge the changed scopes and exact paths. Git reads run on worker threads and the ViewModel publishes only the current revision. File edits can refresh exact paths. Directory or ignore-rule changes rescan the working tree. An index change recalculates both staged and unstaged results because the index is the comparison baseline for both. HEAD and shared refs refresh metadata independently. A moved HEAD also updates file status. The write completion hook uses the same scheduler. Native notifications with unchanged modification time, metadata-change time, and size are ignored so reads do not trigger another scan. When the operating system cannot register a path, the watcher polls that path every 500 ms and only enqueues refreshes when its metadata changes.

## Reproduce

Use the Linux reference configuration from [the history benchmark](history-benchmark.md). The automated refresh run uses the same Qt and libgit2 release build. It runs the actual AppViewModel and watcher under the offscreen Qt platform without requiring a window server. Linux CI runs the same command on Ubuntu 24.04 and uploads the per-scenario output.

```sh
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software GITLANE_REFRESH_BENCHMARK=1 \
  build/bin/gitlane-core-test refreshWorkingTreeScenarios
```

The test creates 10,000 tracked text files in nested directories, one staged edit, one unstaged edit, and a linked worktree. Each run starts with a new fixture and waits for both initial snapshots, so refresh samples use a warm filesystem cache. It asserts the expected scope and one published refresh for each settled change. A separate fake-clock test checks the exact 150 ms deadline and resets it at each event. A controlled race blocks an older scan, checks that the UI event loop continues, then releases the older scan after the newer result has applied.

The elapsed execution budget is strictly below 100 ms per measured refresh. The timer starts as the debounce expires and ends after the updated ViewModel has emitted its UI notifications. The debounce and the maximum scheduling gap of a 5 ms UI-thread heartbeat are logged separately.

## Reference workstation

Intel Core i7-13700H, Ubuntu 26.04, Linux 7.0.0-44, GCC 15.2, Qt 5.14.2, libgit2 1.9.7. Warm-cache release build.

| Scenario | Debounce (ms) | Execution (ms) | Largest heartbeat gap (ms) |
| --- | ---: | ---: | ---: |
| Single-file edit | 150 | 26 | 11 |
| Burst across directories | 151 | 20 | 11 |
| Index-only update | 151 | 62 | 14 |
| Shared ref update | 150 | 1 | 13 |
| HEAD-only update | 150 | 1 | 11 |
| Git write completion | 151 | 33 | 12 |
| Linked worktree file | 151 | 16 | 11 |
| Linked worktree index | 150 | 50 | 10 |
