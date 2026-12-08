# Linux v1.0 Release Verification

The release target is Linux x86_64. Milad selected **localgit** as the public name after finding a visual Git client already published as GitLane. The title, command-line version output, desktop entry, and Linux package names use localgit. The Flatpak ID is `io.github.miladmoham1400.localgit`. Internal settings and keychain identifiers retain their existing names for compatibility. A scoped GitHub search for desktop and GUI Git clients found no visual desktop client named localgit. It found two adjacent names, a CLI multi-clone tool and a portable Git host. Milad approved public visibility for the existing repository and its full history. Unauthenticated access to that repository was verified. [CLI project](https://github.com/natibek/localgit) · [Portable host project](https://github.com/Float314/localgit) · [Public repository](https://github.com/miladmoham1400/gitline) The renamed AppImage passed repository smoke and reports localgit 1.0.0. The renamed Flatpak bundle imported under the new ID. [Existing GitLane project](https://github.com/Siomkin/GitLane)

## Local artifacts

The verified publication assets and checksum manifest are under `build/gl033/public-assets/`. The binary reports version 1.0.0. Qt is 5.14.2, libgit2 is 1.9.7, and QtKeychain is 0.15.0. The Flatpak uses Freedesktop Platform 25.08 x86_64 and includes Git 2.54.0.

| Package | Download bytes | Extracted payload bytes | Verification |
| --- | ---: | ---: | --- |
| AppImage | 23,566,840 | 62,277,037 | Below the 25,165,824-byte download and 68,157,440-byte payload caps. |
| Flatpak | 20,294,312 | 70,458,671 | Built with SDK-compiled Git and verified in Freedesktop Platform 25.08. Runtime download and storage are separate. |

The AppImage passed startup and repository smoke. The Ubuntu 24.04 X11 walkthrough used Git 2.43.0 and verified opening a repository, selecting a hunk, staging it, committing it, reviewing a verified recovery snapshot, and restoring the prior history with the staged change intact. Core reported 54 passing checks and Qt Quick reported 58. The separate GitLab HTTPS fixture exercised trusted and rejected certificates. The footer opens the existing releases page when selected.

The Linux CI run built Git in the target SDK and installed the final bundle in Freedesktop Platform 25.08. Repository smoke passed, and the sandbox verified HTTPS traffic from curl and bundled Git. The exact release Flatpak also passed the packaged X11 walkthrough, an authenticated loopback Git SSH check, and a D-Bus keychain service connectivity check. The walkthrough opened a repository, staged and committed a hunk, and restored the prior history. The runtime alone uses 670,866,944 installed bytes on the local test machine, before optional extensions. The CI AppImage container step reached the job time limit, so the AppImage selected for publication is the exact artifact verified locally in the SDK-free Ubuntu 24.04 environment. The two optional HTTPS fixtures passed separately. [Linux package validation](https://github.com/miladmoham1400/gitline/actions/runs/47676505084) · [Corresponding-source validation](https://github.com/miladmoham1400/gitline/actions/runs/47674589558)

## Performance

Measurements use the Linux Release binary and the project benchmark procedures. The larger local fixture is synthetic. The Linux CI run measured the complete pinned v6.12 history in three samples and reported no performance violations. Its median startup across the separate startup samples was 73 ms. [History benchmark artifact](https://github.com/miladmoham1400/gitline/actions/runs/47674014573)

| Workload | Median startup | Median open | Median scrolling | Median search | Median peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| 12,000-commit fixture | 178 ms | 54 ms | 61.79 FPS | 11 ms | 165,224 KiB |
| Indexed 1,200,000-commit fixture | — | 293 ms | 61.79 FPS | 9 ms | 238,676 KiB |
| Indexed Linux v6.12, 1,311,256 commits, CI | 73 ms | 256 ms | 61.79 FPS | 19 ms | 214,428 KiB |

The eight 10,000-file refresh scenarios took up to 4 ms of execution time with the 150 ms debounce measured separately.

## Rebuild and verify

1. Build Release using the pinned SDKs in [AGENTS.md](../AGENTS.md). Use `tools/package-appimage.sh` to produce the AppImage and its AppDir. Keep the candidate checksum manifest alongside the packages.
2. Install the Freedesktop Platform and SDK for x86_64 branch 25.08 in a clean Flatpak installation. Obtain the [Git 2.54.0 source archive](https://www.kernel.org/pub/software/scm/git/git-2.54.0.tar.xz). The checksum is pinned in `tools/build-flatpak-git.sh`.
3. Inside the SDK, run `tools/build-flatpak-git.sh /path/to/git-2.54.0.tar.xz /path/to/git-install`. From a Debian or Ubuntu host, install `libgssapi-krb5-2 libkrb5-3 libk5crypto3 libkrb5support0 libkeyutils1 libcom-err2` and run `tools/collect-flatpak-kerberos.sh build/flatpak-kerberos`. Export with `tools/package-flatpak.sh build/package/localgit.AppDir /path/to/git-install/app build/flatpak-kerberos build/package`. Collect the exact compatibility-library sources named in `build/flatpak-kerberos/licenses/debian-source-packages.txt` with `apt-get source --download-only` from the same apt repository.
4. Install the bundle in a fresh user installation and run the actual application with the declared runtime. Test local clone and write workflows, history, reviewer operations, and repository health against synthetic repositories. Confirm Git HTTPS and SSH, hosting HTTPS, and keychain availability in the sandbox. Repeat startup, package size, and performance checks. The flatpak includes app files. The shared runtime is downloaded separately.
5. Check every shipped component against the source archive, binary inventory, license, and notices. Make corresponding source for bundled components available through the release channel, and document how to rebuild and substitute interface-compatible shared libraries in both package formats. The AppImage exposes its Qt libraries through extraction. The Flatpak export can use an AppDir with substituted libraries. Verify both procedures before public distribution. [Qt distribution obligations](https://www.qt.io/development/open-source-lgpl-obligations) · [Flatpak single-file bundles](https://docs.flatpak.org/en/latest/single-file-bundles.html)
6. After verifying public use of the name and completing validation, build the final branded artifacts, verify their checksums, and publish the tag, packages, notices, corresponding source, and release announcement.

## Corresponding source and library replacement

Run `tools/collect-linux-release-source.sh build/linux-corresponding-source` to collect the bundled dependencies. The archive contains the exact Qt module sources, ICU, libgit2, QtKeychain, Git, and the AppImage runtime with its libfuse and squashfuse inputs. The separate Flatpak compatibility-source archive contains the Debian source packages for its Kerberos, keyutils, and libcom_err libraries. Verify the archive contents with its `SHA256SUMS`. The app source and build scripts are in this repository at the release tag. The shared Freedesktop runtime is installed from Flathub and has its own source and build records.

To substitute an interface-compatible Qt library in the AppImage, extract it using `./localgit-1.0.0-linux-x86_64.AppImage --appimage-extract`, copy the rebuilt library to its existing name inside `squashfs-root/usr/lib/`, and start `./squashfs-root/AppRun`. Keep the library ABI and SONAME compatible. We substituted the Qt 5.14.2 SDK's unstripped `libQt5Core.so.5` for the packaged stripped copy and passed startup smoke. The loader trace confirmed it loaded the replacement.

For Flatpak, copy the interface-compatible replacement over the existing library in `localgit.AppDir/usr/lib/` after preparing the AppDir. Re-run the Flatpak packaging command in step 3. Install the rebuilt bundle into an isolated user installation and run `tests/smoke-linux-flatpak.sh` with the declared Freedesktop runtime in place. Keep the original bundle in a separate directory for reinstall. We also verified that the sandbox could load a substituted Qt Core library and pass startup smoke, with the replacement confirmed in the loader trace.
