# localgit 1.1.0 for Linux x86_64

## Install

| Format | File | Download bytes | Extracted payload bytes |
| --- | --- | ---: | ---: |
| Debian package | `localgit_1.1.0_amd64.deb` | 17,419,652 | 62,425,311 |
| AppImage | `localgit-1.1.0-linux-x86_64.AppImage` | 23,632,376 | 62,424,493 |
| Flatpak | `localgit-1.1.0-linux-x86_64.flatpak` | 20,386,184 | 70,711,291 |

- **Debian package.** On Ubuntu 24.04 x86_64, run `sudo apt install ./localgit_1.1.0_amd64.deb`. Open **localgit** from the app menu or run `localgit`.
- **AppImage.** Make it executable and launch it. Use system Git 2.43 or newer for Git CLI operations. Use `--appimage-extract-and-run` when FUSE is unavailable.
- **Flatpak.** Install with `flatpak install --user ./localgit-1.1.0-linux-x86_64.flatpak`. Add Flathub if needed for Freedesktop Platform 25.08. Runtime storage is separate from the application. The bundle includes Git 2.54.0.

Check downloads with `sha256sum --check SHA256SUMS.linux`. The app uses the existing localgit desktop and Flatpak IDs.

## Changes

- Added independently reviewed repository repack, retention-preserving garbage collection, and backed-up loose-object pruning.
- Added optional model connectivity and the repository-wide Never Send policy, including linked worktrees.
- Added reviewed model assistance for commit messages, commit explanations, pull and merge request descriptions, split plans, and conflict guidance. Model runtimes and weights are installed separately.
- Added an amd64 Debian package that reuses the Linux allowlisted binaries, Qt libraries, plugins, and notices.

See the [repository maintenance guide](repository-health.md#reviewed-maintenance) and [model workflows](model-connectivity.md#model-assisted-git-workflows).

## Build and verification

Build with the pinned SDKs in [AGENTS.md](../AGENTS.md). Use `tools/package-appimage.sh` to create the AppImage and its AppDir. Run `tools/package-deb.sh build/package/localgit.AppDir build/package` for the Debian package. The Debian package installs the private runtime under `/usr/lib/localgit` and the executable under `/usr/bin/localgit`. Distribution dependencies come from the system package manager.

Use the SDK Git and compatibility-library inputs in the [Flatpak build instructions](release-v1.0.md#rebuild-and-verify). The v1.1 bundle reuses the Git binaries, Git helpers, and compatibility libraries from the validated v1.0 SDK-built bundle. The app executable comes from v1.1.

The Linux suite reported 57 Core and 65 Qt Quick passes. The tagged release source and builds use version `1.1.0`. The application and repository smoke tests run the packages without a development SDK. The Debian package test installs and removes the package with dpkg in an isolated Ubuntu 24.04 filesystem, checks repository opening, and confirms that removal preserves an unrelated home file. The Flatpak passed in Freedesktop Platform 25.08 and reported 70,738,432 installed application bytes. The Debian package also passed startup with a substituted Qt Core library, which the loader trace confirmed. See `tests/smoke-linux-deb.sh`, `tests/smoke_repository.py`, and `tests/smoke-linux-flatpak.sh`.

## License and corresponding source

The bundled dependency versions and corresponding sources match the previous release. The v1.1 tag contains the app source and build scripts. Verify the source archives against the v1.0 checksum manifest. [Bundled dependency source](https://github.com/miladmoham1400/gitline/releases/download/v1.0.0/localgit-linux-corresponding-source.tar) · [Flatpak compatibility source](https://github.com/miladmoham1400/gitline/releases/download/v1.0.0/localgit-flatpak-compatibility-source.tar) · [Source checksums](https://github.com/miladmoham1400/gitline/releases/download/v1.0.0/SHA256SUMS.linux)

For the Debian package, unpack a copy with `dpkg-deb --extract` and replace the shared library in `usr/lib/localgit/usr/lib/` with an interface-compatible build. Run `usr/lib/localgit/AppRun` from the extracted copy. The [v1.0 library replacement instructions](release-v1.0.md#corresponding-source-and-library-replacement) also cover AppImage and Flatpak.
