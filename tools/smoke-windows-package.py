"""Install and uninstall an NSIS build and check both deployed payloads on Windows."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[1]


def size(directory):
    return sum(path.stat().st_size for path in directory.rglob("*") if path.is_file())


def main():
    if os.name != "nt":
        raise SystemExit("Package installation smoke testing requires Windows")
    report_file = Path(sys.argv[1]).resolve() / "windows-size-report.json"
    report = json.loads(report_file.read_text(encoding="utf-8"))
    artifacts = report["artifacts"]

    git = shutil.which("git")
    if git is None:
        raise SystemExit("Install Git for Windows to generate the repository fixtures")
    win = Path(os.environ["SystemRoot"])
    env = dict(os.environ, PATH=os.pathsep.join(map(str, (win / "System32", win, Path(git).parent))),
               QT_QPA_PLATFORM="windows", QT_QUICK_BACKEND="software")
    for name in tuple(env):
        if name in {"QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH", "QML2_IMPORT_PATH", "QML_IMPORT_PATH"}:
            env.pop(name)

    def verify(app):
        subprocess.run([app, "--smoke"], env=env, check=True, timeout=30)
        subprocess.run([sys.executable, ROOT / "tests/smoke_repository.py", app],
                       env=env, check=True, timeout=130)

    with TemporaryDirectory(prefix="GitLane package test ") as temp:
        workspace = Path(temp)
        install = workspace / "Installed GitLane"
        installer = report_file.parent / artifacts["nsis"]["file"]
        # NSIS consumes the full remainder after its unquoted /D= and _?= arguments.
        subprocess.run(f'"{installer}" /S /D={install}', env=env, check=True, timeout=120)
        uninstaller = workspace / "Uninstall.exe"
        shutil.copyfile(install / "Uninstall.exe", uninstaller)
        try:
            artifacts["nsis"]["installed_bytes"] = size(install)
            verify(install / "gitlane.exe")
            (install / "user-file.txt").write_text("Preserve me", encoding="utf-8")
        finally:
            subprocess.run(f'"{uninstaller}" /S _?={install}', env=env, check=True, timeout=90)
        if (install / "gitlane.exe").exists() or not (install / "user-file.txt").is_file():
            raise SystemExit("Uninstall failed to remove the app or preserve the unrelated file")
        portable = workspace / "Portable GitLane"
        with ZipFile(report_file.parent / artifacts["portable_zip"]["file"]) as archive:
            archive.extractall(portable)
        artifacts["portable_zip"]["extracted_bytes"] = size(portable)
        verify(portable / "gitlane.exe")
    report_file.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
