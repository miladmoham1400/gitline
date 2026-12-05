"""Produce the Windows x64 per-user installer and portable ZIP from one Release payload."""

import argparse
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile


ROOT = Path(__file__).resolve().parents[1]
MODULES = ("Core", "Gui", "Network", "Qml", "QmlModels", "QmlWorkerScript", "Quick")
QML_PLUGINS = {
    "QtQuick.2": "qtquick2plugin.dll",
    "QtQuick/Window.2": "windowplugin.dll",
    "QtQuick/Layouts": "qquicklayoutsplugin.dll",
}


def run(*arguments):
    return subprocess.check_output(arguments, text=True).strip()


def require_x64(path):
    with path.open("rb") as binary:
        if binary.read(2) != b"MZ":
            raise ValueError(f"{path.name} is not a PE executable")
        binary.seek(0x3C)
        offset, = struct.unpack("<I", binary.read(4))
        binary.seek(offset)
        if binary.read(6) != b"PE\0\0\x64\x86":
            raise ValueError(f"{path.name} is not an x64 PE binary")


def copy_file(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    if source.suffix.lower() in {".dll", ".exe"}:
        require_x64(source)
    shutil.copyfile(source, destination)


def crt_directory():
    base = Path(os.environ["VCToolsRedistDir"])
    return base / "x64" / "Microsoft.VC143.CRT"


def stage(payload, application, libgit2, notices, qt):
    copy_file(application, payload / "gitlane.exe")
    copy_file(libgit2 / "bin/git2.dll", payload / "git2.dll")
    for module in MODULES:
        name = f"Qt5{module}.dll"
        copy_file(qt["bins"] / name, payload / name)
    for name in ("libEGL.dll", "libGLESv2.dll"):
        copy_file(qt["bins"] / name, payload / name)
    for name in ("msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "vcruntime140.dll", "vcruntime140_1.dll"):
        copy_file(crt_directory() / name, payload / name)
    for name in ("platforms/qwindows.dll", "platforms/qoffscreen.dll", "imageformats/qgif.dll", "imageformats/qjpeg.dll"):
        copy_file(qt["plugins"] / name, payload / "plugins" / name)
    for module, plugin in QML_PLUGINS.items():
        for name in ("qmldir", plugin):
            copy_file(qt["qml"] / module / name, payload / "qml" / module / name)
    copy_file(ROOT / "packaging/windows/qt.conf", payload / "qt.conf")
    for name in ("LICENSE", "THIRD-PARTY-NOTICES.md", "Qt-LGPL-3.txt", "Qt-GPL-3.txt",
                 "libgit2-COPYING.txt", "QtKeychain-COPYING.txt", "ANGLE-LICENSE.txt", "NSIS-COPYING.txt"):
        copy_file(notices / name, payload / "licenses" / name)


def nsis_manifests(files, payload, output):
    install = []
    uninstall = []
    directories = set()
    for path in files:
        relative = PureWindowsPath(path.relative_to(payload))
        parent = relative.parent
        target = "$INSTDIR" if parent == PureWindowsPath(".") else f"$INSTDIR\\{parent}"
        install.extend([f'SetOutPath "{target}"', f'File "{path}"'])
        uninstall.append(f'Delete "$INSTDIR\\{relative}"')
        directories.update(item for item in relative.parents if item != PureWindowsPath("."))
    uninstall.extend(f'RMDir "$INSTDIR\\{path}"'
                     for path in sorted(directories, key=lambda item: (-len(item.parts), str(item))))
    for name, lines in (("install", install), ("uninstall", uninstall)):
        (output / f"{name}.nsh").write_text("\n".join(lines) + "\n", encoding="utf-8-sig")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("application", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("notices", type=Path)
    parser.add_argument("--makensis", default="makensis")
    args = parser.parse_args()
    version = (ROOT / "packaging/version.txt").read_text().strip()
    nsis_version = run(args.makensis, "/VERSION")
    if nsis_version.lstrip("v") != "3.11":
        raise SystemExit(f"Use NSIS 3.11 (found {nsis_version})")
    if run("qmake", "-query", "QT_VERSION") != "5.14.2":
        raise SystemExit("Use the Qt 5.14.2 MSVC x64 Release SDK")
    qt = {key: Path(run("qmake", "-query", "QT_INSTALL_" + query))
          for key, query in {"bins": "BINS", "plugins": "PLUGINS", "qml": "QML"}.items()}
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    installer = output / f"GitLane-{version}-windows-x64-setup.exe"
    portable = output / f"GitLane-{version}-windows-x64-portable.zip"
    with TemporaryDirectory(prefix="gitlane-windows-", dir=output) as temp:
        scratch = Path(temp)
        paths = (scratch, output)
        if any('"' in str(path) or "$" in str(path) for path in paths):
            raise SystemExit("Use a package output path without quotes or dollar signs")
        payload = scratch / "payload"
        stage(payload, args.application, Path(os.environ["GITLANE_LIBGIT2_PREFIX"]), args.notices, qt)
        files = sorted(path for path in payload.rglob("*") if path.is_file())
        nsis_manifests(files, payload, scratch)
        built_installer = scratch / installer.name
        subprocess.run([args.makensis, f"/DAPP_VERSION={version}", f"/DOUTPUT_FILE={built_installer}",
                        f"/DMANIFEST_DIR={scratch}", str(ROOT / "packaging/windows/GitLane.nsi")], check=True)
        built_portable = scratch / portable.name
        with ZipFile(built_portable, "w", compression=ZIP_DEFLATED, compresslevel=9) as archive:
            for path in files:
                archive.write(path, path.relative_to(payload).as_posix())
        installed_payload = sum(path.stat().st_size for path in files)
        built_installer.replace(installer)
        built_portable.replace(portable)
    report = {
        "nsis_version": nsis_version,
        "payload_bytes": installed_payload,
        "artifacts": {
            name: {"file": path.name, "download_bytes": path.stat().st_size,
                   "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
            for name, path in (("nsis", installer), ("portable_zip", portable))
        },
    }
    (output / "windows-size-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
