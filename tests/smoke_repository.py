"""Check that the application shell shows HEAD in temporary Git repositories."""

import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def main():
    app = Path(sys.argv[1]).resolve()
    env = dict(os.environ, GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull)

    def git(directory, *args):
        return subprocess.check_output(
            ["git", "-C", str(directory), *args], env=env, text=True, timeout=15
        ).strip()

    def smoke(directory, head, *args):
        subprocess.run(
            [str(app), "--smoke", "--repository", str(directory), "--expect-head", head, *args],
            env=env,
            check=True,
            timeout=20,
        )

    with TemporaryDirectory() as folder:
        repo = Path(folder) / "répertoire گیت"
        repo.mkdir()
        git(repo, "init", "-b", "main")
        smoke(repo, "Unborn HEAD", "--expect-graph-rows", "0")
        print("Unborn HEAD displayed for an empty repository", flush=True)

        git(
            repo,
            "-c", "user.name=GitLane Smoke",
            "-c", "user.email=smoke@example.invalid",
            "-c", "commit.gpgsign=false",
            "commit", "--allow-empty", "-m", "Fixture",
        )
        head = "HEAD " + git(repo, "rev-parse", "HEAD")
        smoke(repo, head, "--expect-graph-rows", "1")
        git(repo, "checkout", "--detach")
        smoke(repo, head, "--expect-graph-rows", "1")
        print("Branch and detached HEAD displayed from a Unicode repository path", flush=True)

        linked = Path(folder) / "linked worktree"
        git(repo, "worktree", "add", "-b", "linked", str(linked))
        git(
            linked,
            "-c", "user.name=GitLane Smoke",
            "-c", "user.email=smoke@example.invalid",
            "-c", "commit.gpgsign=false",
            "commit", "--allow-empty", "-m", "Linked fixture",
        )
        linked_head = "HEAD " + git(linked, "rev-parse", "HEAD")
        smoke(repo, linked_head, "--repository", str(linked))
        print("The last repository tab displays its linked worktree's own HEAD", flush=True)

        missing = str(Path(folder) / "git-not-installed")
        smoke(repo, head, "--git-executable", missing, "--expect-git-unavailable")
        print("HEAD displayed and unavailable-Git notice shown with a missing executable", flush=True)

        long_history = Path(folder) / "long history"
        long_history.mkdir()
        git(long_history, "init", "-b", "main")
        history = bytearray()
        for row in range(1, 2306):
            history.extend(
                f"commit refs/heads/main\nmark :{row}\n"
                f"committer GitLane Smoke <smoke@example.invalid> {978307200 + row} +0000\n"
                "data 1\nx\n".encode()
            )
            if row > 1:
                history.extend(f"from :{row - 1}\n".encode())
            history.extend(b"\n")
        subprocess.run(["git", "-C", str(long_history), "fast-import", "--quiet"], input=history,
                       env=env, check=True, timeout=30)
        smoke(long_history, "HEAD " + git(long_history, "rev-parse", "HEAD"), "--expect-graph-rows", "2048")
        print("A 2,305-commit history displays a first page of 2,048 rows", flush=True)

        shallow = Path(folder) / "shallow"
        git(folder, "clone", "--depth", "1", long_history.as_uri(), str(shallow))
        smoke(shallow, "HEAD " + git(shallow, "rev-parse", "HEAD"), "--expect-graph-rows", "1")
        print("Shallow history stops at its available commit boundary", flush=True)


if __name__ == "__main__":
    main()
