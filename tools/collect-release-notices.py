"""Collect exact upstream license files for the GL-017 release packages."""

import argparse
import hashlib
from pathlib import Path
import shutil
from urllib.request import urlopen


ROOT = Path(__file__).resolve().parents[1]
COMMON = {
    "Qt-LGPL-3.txt": ("https://raw.githubusercontent.com/qt/qtbase/v5.14.2/LICENSE.LGPL3",
                      "da7eabb7bafdf7d3ae5e9f223aa5bdc1eece45ac569dc21b3b037520b4464768"),
    "Qt-GPL-3.txt": ("https://raw.githubusercontent.com/qt/qtbase/v5.14.2/LICENSE.GPL3",
                     "8ceb4b9ee5adedde47b31e975c1d90c73ad27b6b165a1dcd80c7c545eb65b903"),
    "QtKeychain-COPYING.txt": (
        "https://raw.githubusercontent.com/frankosterfeld/qtkeychain/0.15.0/COPYING",
        "ca46b73d5159548ab52834db51f195aa3d1f277f020e9dca92f4beb21b468a50"),
    "libgit2-COPYING.txt": (
        "https://raw.githubusercontent.com/libgit2/libgit2/49e408b3208bc3093757a1c2db938d3590f3f412/COPYING",
        "e0938121c0554985fe17196ac38fc590d149268e9c46e0c0e7a2eae1354fae71"),
}
LINUX = {
    "ICU-LICENSE.html": ("https://raw.githubusercontent.com/unicode-org/icu/release-56-1/icu4c/license.html",
                         "a4fd81c0bb0aee44d90376562f53c62d17ce252b93190251d172ec837ee5c6c8"),
    "AppImage-runtime-LICENSE.txt": ("https://raw.githubusercontent.com/AppImage/type2-runtime/20251108/LICENSE",
                                     "aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1"),
}
WINDOWS = {
    "ANGLE-LICENSE.txt": ("https://raw.githubusercontent.com/qt/qtbase/v5.14.2/src/3rdparty/angle/LICENSE",
                           "77af9c9fc2710ee66b8282291a9392a9a61f1d5b3ad6e478d0b6c544de5f9aca"),
    "NSIS-COPYING.txt": ("https://raw.githubusercontent.com/kichik/nsis/v311/COPYING",
                         "dc0f74a312c08ffc900548a67ae9a3670ed28ad25a3afda1fe0504da16f89361"),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=("linux", "windows"))
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    records = COMMON | (LINUX if args.platform == "linux" else WINDOWS)
    for name, (url, digest) in records.items():
        path = args.output / name
        if path.exists():
            data = path.read_bytes()
        else:
            with urlopen(url, timeout=30) as response:
                data = response.read(1024 * 1024)
        if hashlib.sha256(data).hexdigest() != digest:
            raise SystemExit(f"License checksum mismatch for {name}")
        path.write_bytes(data)
    for source in (ROOT / "LICENSE", ROOT / "packaging/THIRD-PARTY-NOTICES.md"):
        shutil.copyfile(source, args.output / source.name)


if __name__ == "__main__":
    main()
