# localgit 1.1.1 for Linux x86_64

This patch fixes opening an existing local repository. The empty workspace action and **Open repository** with a blank path open the folder picker. A typed or pasted path opens the repository with Enter or **Open repository**. Local file URLs and home-relative paths use the same opening flow.

## Install

- **Debian package** — On Ubuntu 24.04 x86_64, run `sudo apt install ./localgit_1.1.1_amd64.deb` to install or upgrade. Launch `localgit` from the application menu or terminal.
- **AppImage** — Make `localgit-1.1.1-linux-x86_64.AppImage` executable and launch it.
- **Flatpak** — Install with `flatpak install --user ./localgit-1.1.1-linux-x86_64.flatpak`. Use the same command with `--or-update` to upgrade an installed bundle. The shared Freedesktop Platform 25.08 runtime is available from Flathub.

Verify the files with `sha256sum --check SHA256SUMS.linux`. See the [package build instructions and v1.1 format details](release-v1.1.md).

## Verification

The opening regression tests cover both buttons, typed input, cancellation and keyboard focus, and paths containing spaces or non-ASCII text. For an installed-package check, upgrade the Debian package from v1.1.0 on clean Ubuntu 24.04 and open two repositories through the app controls. Repeat package and repository smoke with the exact AppImage and Flatpak downloads. The completed checks are recorded in [the project status](../STATUS.md).

## Corresponding source

The dependency inputs match v1.1.0. The v1.1.1 tag contains the app source and build scripts. Verify the bundled-library sources with the previous source manifest. [Bundled dependency source](https://github.com/miladmoham1400/gitline/releases/download/v1.0.0/localgit-linux-corresponding-source.tar) · [Flatpak compatibility source](https://github.com/miladmoham1400/gitline/releases/download/v1.0.0/localgit-flatpak-compatibility-source.tar) · [Source checksums](https://github.com/miladmoham1400/gitline/releases/download/v1.0.0/SHA256SUMS.linux)
