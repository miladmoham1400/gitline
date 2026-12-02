# History benchmark (GL-009)

Use a Linux release build and run the benchmark on an idle machine. The reference environment is an Intel Core i7-13700H, Ubuntu 26.04, Linux 7.0.0-44, GCC 15.2, Qt 5.14.2, X11, and the Qt Quick software backend. Run from a 60 Hz or faster desktop. Shared CI records one fixture sample per commit as a JSON artifact. Run three samples with enforcement on the reference machine.

```sh
export QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software
python3 tools/benchmark-history.py build/bin/gitlane --runs 3 --enforce
```

The generated fixture contains 12,000 commits and has HEAD `06d4e250baeb5b2bc24161d2f6dd3412aa3f7eb0`. Use the full Linux history pinned to v6.12 for the large-repository check. The benchmark verifies HEAD and reports the reachable commit count and whether the repository is shallow.

```sh
git clone --branch v6.12 --single-branch https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git /path/to/linux-v6.12
python3 tools/benchmark-history.py build/bin/gitlane --kernel /path/to/linux-v6.12 \
  --runs 3 --enforce --output build/history-benchmark.json
```

| Measurement | Definition | Median target |
| --- | --- | --- |
| Startup | Process entry to the first presented window frame | < 1,000 ms |
| Cold open | Fresh process submitting the repository to first presented history page, with best-effort object page cache eviction | < 500 ms |
| Scrolling | Presented frames with a changed scroll position during steady scrolling | ≥ 60 FPS |
| Search | Submission to first presented message match | < 1,000 ms |
| Memory | Peak process RSS for the combined repository run | < 400,000 KiB |

The fixture searches for `fixture commit` and the kernel checkout searches for `Linux 6.12`. These near-tip queries measure time to first result. Exact repository-relative path search compares the commit's path entry against its first parent's entry. Date search uses the UTC committer date. Text search ignores ASCII case. Search rows expose direct parent SHAs, with parent navigation where the parent is present in the filtered results.

The local reference fixture measured 140 ms startup, 208 ms open, 61.84 FPS, 75 ms search, and 99,348 KiB peak RSS over three runs. See [the current handoff](../STATUS.md) for kernel acceptance evidence.
