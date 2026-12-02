"""Build the pinned libgit2 SDK for GitLane's qmake projects."""

import argparse
from pathlib import Path
import platform
import subprocess


REVISION = "49e408b3208bc3093757a1c2db938d3590f3f412"  # v1.9.7


def run(*arguments):
    subprocess.run(arguments, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path, help="directory in which to install the SDK")
    prefix = parser.parse_args().prefix.resolve()
    source = prefix.parent / "libgit2-source"
    build = prefix.parent / "libgit2-build"

    if not (source / ".git").is_dir():
        run("git", "init", str(source))

    # Fetch the exact revision instead of trusting a mutable tag.
    run("git", "-C", str(source), "fetch", "--depth=1",
        "https://github.com/libgit2/libgit2.git", REVISION)
    run("git", "-C", str(source), "checkout", "--detach", REVISION)

    settings = [
        "-DCMAKE_INSTALL_LIBDIR=lib",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DBUILD_SHARED_LIBS=ON",
        "-DBUILD_TESTS=OFF",
        "-DBUILD_CLI=OFF",
        "-DUSE_HTTPS=OFF",
        "-DUSE_SSH=OFF",
        "-DUSE_BUNDLED_ZLIB=ON",
    ]
    system = platform.system()
    if system == "Darwin":
        settings.append("-DCMAKE_OSX_ARCHITECTURES=x86_64")
    if system == "Windows":
        settings.extend(["-G", "Visual Studio 17 2022", "-A", "x64"])

    run("cmake", "-S", str(source), "-B", str(build), *settings)
    run("cmake", "--build", str(build), "--config", "Release", "--parallel", "2")
    run("cmake", "--install", str(build), "--config", "Release", "--prefix", str(prefix))


if __name__ == "__main__":
    main()
