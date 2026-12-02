#!/usr/bin/env python3
"""Measure rendered GitLane startup, history, scrolling, and search on Linux."""

import argparse
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
from tempfile import TemporaryDirectory

COUNT = 12_000
KERNEL = "adc218676eef25575469234709c2d87185ca223a"
LIMITS = {"startup_ms": 1000, "open_ms": 500, "search_ms": 1000, "rss_kib": 400_000}
TARGET_FPS = 60.0


def git(repo, *args, **kwargs):
    return subprocess.check_output(["git", "-C", str(repo), *args], **kwargs).strip()


def fixture(repo):
    repo.mkdir()
    git(repo, "init", "-b", "main")
    stream = bytearray()
    for i in range(1, COUNT + 1):
        message = f"fixture commit {i}"
        stream.extend(
            (f"commit refs/heads/main\nmark :{i}\n"
             f"committer Benchmark <fixture@example.invalid> {978307200 + i} +0000\n"
             f"data {len(message)}\n{message}\n").encode()
        )
        if i > 1:
            stream.extend(f"from :{i - 1}\n".encode())
        if i == 1 or i % 100 == 0:
            content = f"line {i}"
            stream.extend(f"M 100644 inline src/fixture.txt\ndata {len(content)}\n{content}\n".encode())
        stream.extend(b"\n")
    git(repo, "fast-import", "--quiet", input=stream)
    git(repo, "repack", "-adq")


def evict_objects(repo):
    if not hasattr(os, "posix_fadvise"):
        return
    object_dir = Path(git(repo, "rev-parse", "--path-format=absolute", "--git-path", "objects").decode())
    for path in object_dir.rglob("*"):
        if path.is_file():
            with path.open("rb") as file:
                os.posix_fadvise(file.fileno(), 0, 0, os.POSIX_FADV_DONTNEED)


def run(app, repo=None, query=None):
    cmd = [str(app), "--benchmark"]
    if repo is not None:
        evict_objects(repo)
        cmd.extend(["--repository", str(repo), "--benchmark-query", query])
    result = subprocess.check_output(cmd, timeout=100, text=True)
    return json.loads(result.splitlines()[-1])


def summarize(samples, keys):
    return {key: statistics.median(sample[key] for sample in samples) for key in keys}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("application", type=Path)
    parser.add_argument("--kernel", type=Path)
    parser.add_argument("--runs", type=int, default=3, choices=range(1, 11))
    parser.add_argument("--enforce", action="store_true")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    app = args.application.resolve()
    keys = ("open_ms", "scroll_fps", "rss_kib", "search_ms")
    report = {"environment": {"system": platform.platform(), "display": os.environ.get("QT_QPA_PLATFORM"),
                              "qt_quick_backend": os.environ.get("QT_QUICK_BACKEND", "default")},
              "targets": {**LIMITS, "scroll_fps": TARGET_FPS}}
    startup = [run(app) for _ in range(args.runs)]
    report["startup"] = {"samples": startup, "median": summarize(startup, ("startup_ms",))}
    with TemporaryDirectory() as work:
        repo = Path(work) / "fixture"
        fixture(repo)
        datasets = [("fixture-v1", repo, "fixture commit")]
        if args.kernel:
            if git(args.kernel, "rev-parse", "HEAD").decode() != KERNEL:
                parser.error(f"Kernel HEAD must be pinned at {KERNEL}")
            if args.enforce and git(args.kernel, "rev-parse", "--is-shallow-repository") == b"true":
                parser.error("The enforced kernel benchmark requires the full v6.12 history")
            datasets.append(("kernel-v6.12", args.kernel.resolve(), "Linux 6.12"))
        for name, repo, query in datasets:
            samples = [run(app, repo, query) for _ in range(args.runs)]
            report[name] = {
                "head": git(repo, "rev-parse", "HEAD").decode(),
                "commits": int(git(repo, "rev-list", "--count", "HEAD")),
                "shallow": git(repo, "rev-parse", "--is-shallow-repository") == b"true",
                "samples": samples,
                "median": summarize(samples, keys),
            }

    violations = []
    for name, data in report.items():
        for key, value in data.get("median", {}).items():
            if key == "scroll_fps":
                if value < TARGET_FPS:
                    violations.append(f"{name}.{key}: {value:.2f} < {TARGET_FPS:g}")
            elif value < 0 or value >= LIMITS[key]:
                violations.append(f"{name}.{key}: {value} outside [0, {LIMITS[key]})")
    report["violations"] = violations
    text = json.dumps(report, indent=2)
    if args.output:
        args.output.write_text(text + "\n")
    print(text)
    if args.enforce and violations:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
