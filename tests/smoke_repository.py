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
        smoke(repo, "Unborn HEAD")
        print("Unborn HEAD displayed for an empty repository", flush=True)

        git(
            repo,
            "-c", "user.name=GitLane Smoke",
            "-c", "user.email=smoke@example.invalid",
            "-c", "commit.gpgsign=false",
            "commit", "--allow-empty", "-m", "Fixture",
        )
        head = "HEAD " + git(repo, "rev-parse", "HEAD")
        smoke(repo, head)
        git(repo, "checkout", "--detach")
        smoke(repo, head)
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


if __name__ == "__main__":
    main()
