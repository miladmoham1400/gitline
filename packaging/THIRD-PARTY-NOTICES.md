# localgit third-party notices

localgit is distributed with the project license in this directory. The Qt 5.14.2 libraries are dynamically linked. Relevant [Qt Base](https://download.qt.io/archive/qt/5.14/5.14.2/submodules/qtbase-everywhere-src-5.14.2.tar.xz) and [Qt Declarative](https://download.qt.io/archive/qt/5.14/5.14.2/submodules/qtdeclarative-everywhere-src-5.14.2.tar.xz) source archives include their license and third-party attribution records. The equivalent LGPL and GPL texts are included here. Extract the AppImage or open the portable package to replace the bundled Qt libraries with interface-compatible builds. No installer lock prevents equivalent library replacement.

- **QtKeychain 0.15.0**, copyright Frank Osterfeld and contributors, is statically linked under the included BSD-style license. [Pinned source](https://github.com/frankosterfeld/qtkeychain/tree/0.15.0).
- **libgit2 1.9.7** is distributed under GPLv2 with a linking exception. See the included COPYING file and [corresponding source at the pinned revision](https://github.com/libgit2/libgit2/tree/49e408b3208bc3093757a1c2db938d3590f3f412), including its bundled dependency notices.
- **ICU 56.1**, included in the Linux Qt SDK payload, uses the included license. [Corresponding ICU source](https://github.com/unicode-org/icu/tree/release-56-1).
- **AppImage type-2 runtime** is included in the AppImage under the included license. [Corresponding runtime source](https://github.com/AppImage/type2-runtime/tree/20251108).
- **Git**, included in the Flatpak app payload, uses the GPL terms in the included Git COPYING file. The build records the exact source archive and checksum for this copy.
- **MIT Kerberos, keyutils, and e2fsprogs libcom_err** compatibility libraries are included in the Flatpak for the bundled Qt Network build. See their package copyright files and the exact Debian-family source package versions in `debian-source-packages.txt`.
- **ANGLE**, included with the Windows Qt SDK, uses the included license. [Corresponding Qt Base source](https://download.qt.io/archive/qt/5.14/5.14.2/submodules/qtbase-everywhere-src-5.14.2.tar.xz).
- **NSIS 3.11** installer runtime uses the included license. [Corresponding NSIS source](https://sourceforge.net/projects/nsis/files/NSIS%203/3.11/nsis-3.11-src.tar.bz2/download).
- **Microsoft Visual C++ runtime DLLs** are redistributed app-locally in the Windows payload, subject to [Microsoft's redistributable terms](https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files).

The project repository at the release tag contains GitLane source and the packaging instructions. Keep corresponding-source access available to recipients of the binaries.
