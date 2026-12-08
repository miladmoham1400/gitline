# Release package size baseline

GL-003 produces one test artifact, a Linux x86_64 AppImage built with Qt 5.14.2 and libgit2 1.9.7. The test image uses the pinned x86_64 type-2 runtime with zstd-compressed SquashFS. Measure the Windows milestone NSIS and portable ZIP in [GL-034](tasks.md#gl-034), and Flatpak when built in [GL-033](tasks.md#gl-033). Set each new format's cap from its own smallest verified build. Track the deferred macOS DMG separately when macOS delivery resumes.

## Measured baseline and caps

Local Release build on Ubuntu 26.04 x86_64 using GCC 15.2 and the pinned SDKs. Both compression candidates loaded the packaged shell. The higher zstd setting reduced download size by 204,800 bytes with the same extracted payload.

| AppImage candidate | Download bytes | Extracted payload bytes |
| --- | ---: | ---: |
| Default zstd | 24,574,456 | 67,330,056 |
| zstd level 19 | 24,369,656 | 67,330,056 |
| Initial caps, rounded up to whole MiB | 25,165,824 | 68,157,440 |

The [Ubuntu 24.04 CI build](https://github.com/miladmoham1400/gitline/actions/runs/46902610310) measured **24,361,464 download bytes** and **67,289,280 extracted payload bytes** in the [test artifact](https://github.com/miladmoham1400/gitline/actions/runs/46902610310/artifacts/15617505151). CI checks both caps. Review any cap change alongside the package contents and a clean startup result. The [v0.5 Linux release notes](release-v0.5.md) compare verified v0.1 and v0.5 candidate sizes.

## v1.0 Flatpak baseline

| Measurement | Verified x86_64 package | Cap |
| --- | ---: | ---: |
| App download | 20,294,312 bytes | 20 MiB |
| Extracted application payload | 70,458,671 bytes | 68 MiB |

Flatpak reported 70,486,016 installed app bytes and 670,866,944 installed bytes for the shared Freedesktop Platform 25.08 runtime. Flathub advertised about 260 MB for the platform download. Additional graphics and locale extensions vary by host. The [v1.0 release verification](release-v1.0.md) identifies the measured artifacts.

## v1.1 Debian baseline

| Measurement | Verified amd64 package | Cap |
| --- | ---: | ---: |
| App download | 17,419,652 bytes | 17 MiB |
| Extracted application payload | 62,425,311 bytes | 60 MiB |

Measure the .deb with `tools/package-deb.sh` and use the download and payload bytes in `deb-size-report.txt`. The table excludes system dependencies. The [v1.1 release report](release-v1.1.md) compares all three Linux formats.

## Reproduce and inspect the AppImage

Follow the Linux build instructions in [AGENTS.md](../AGENTS.md), install `patchelf` and GNU binutils, and run from the repository root:

    tools/package-appimage.sh build/bin/gitlane build/package

Use `size-report.txt` in the output directory. Download bytes are the size of the AppImage file. Installed bytes are reported as the sum of regular files in the extracted payload, excluding filesystem allocation overhead and links. Launch-in-place uses the AppImage file itself. Compare the same format, architecture, toolchain, compression settings, and measurement procedure.

The allowlist ships the GitLane binary, selected Qt and ICU shared libraries, libgit2, the Qt Quick imports needed by the shell, XCB/offscreen platform plugins, and the GIF and JPEG image handlers used by the diff preview. The package excludes the build SDK, headers, debug symbols, test binaries and libraries, QML type metadata, unused modules and plugins, and system Git. The Qt SDK runpath is removed from the application binary. The clean-machine smoke test uses an Ubuntu 24.04 container with system graphics, font, and Kerberos runtime libraries, without a Qt SDK or a separate libgit2 installation.

## Measuring other formats

- **Windows NSIS and portable ZIP.** Record the byte count of each downloaded artifact and the sum of regular files in a clean install or extraction. Report the separate limits by format even if the payloads are equivalent.
- **macOS DMG.** Record compressed file bytes and the sum of regular file lengths in the installed app bundle. Test the x86_64 build under Rosetta on Apple Silicon.
- **Flatpak.** In an empty test installation, record download and installed bytes separately for the app and each required runtime. Use the export or remote byte metadata for download size and deployment metadata for installed size. Record the runtime ref/version and whether the runtime is shared. Keep app and runtime caps separate.
