"""Install the pinned static Qt 5 keychain adapter for GitLane."""

import hashlib
from pathlib import Path
import platform
import subprocess
import sys
import tarfile
from urllib.request import urlretrieve

VERSION = "0.15.0"
DIGEST = "f4254dc8f0933b06d90672d683eab08ef770acd8336e44dfa030ce041dc2ca22"


def main():
    prefix = Path(sys.argv[1]).resolve()
    work = prefix.parent
    work.mkdir(parents=True, exist_ok=True)
    archive = work / "qtkeychain.tar.gz"
    if not archive.is_file():
        urlretrieve(f"https://codeload.github.com/frankosterfeld/qtkeychain/tar.gz/refs/tags/{VERSION}", archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != DIGEST:
        raise SystemExit("QtKeychain archive checksum mismatch")
    with tarfile.open(archive) as source:
        source.extractall(work, filter="data")
    qt = subprocess.check_output(["qmake", "-query", "QT_INSTALL_PREFIX"], text=True).strip()
    build = work / "qtkeychain-build"
    options = [
        f"-DCMAKE_PREFIX_PATH={qt}", "-DCMAKE_INSTALL_LIBDIR=lib",
        "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF", "-DBUILD_TRANSLATIONS=OFF",
        "-DBUILD_WITH_QT6=OFF", "-DUSE_CREDENTIAL_STORE=ON",
    ]
    if platform.system() == "Darwin":
        options.append("-DCMAKE_OSX_ARCHITECTURES=x86_64")
    if platform.system() == "Windows":
        options.extend(["-G", "Visual Studio 17 2022", "-A", "x64"])
    subprocess.run(["cmake", "-S", str(work / f"qtkeychain-{VERSION}"), "-B", str(build), *options], check=True)
    subprocess.run(["cmake", "--build", str(build), "--config", "Release", "--parallel", "2"], check=True)
    subprocess.run(["cmake", "--install", str(build), "--config", "Release", "--prefix", str(prefix)], check=True)


if __name__ == "__main__":
    main()
