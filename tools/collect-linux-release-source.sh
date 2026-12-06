#!/usr/bin/env bash
# Collect the upstream source archives for components bundled with localgit.
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: $0 OUTPUT_DIRECTORY" >&2
    exit 2
fi

mkdir -p "$1"
cd "$1"
archives=()
fetch() {
    local name=$1 url=$2 checksum=${3:-}
    curl --fail --silent --show-error --location --retry 3 "$url" -o "$name.part"
    if [[ -n $checksum ]]; then
        printf '%s  %s\n' "$checksum" "$name.part" | sha256sum --check
    fi
    tar -tf "$name.part" >/dev/null
    mv -- "$name.part" "$name"
    archives+=("$name")
}

qt_archives=https://download.qt.io/archive/qt/5.14/5.14.2/submodules
fetch qtbase-everywhere-src-5.14.2.tar.xz "$qt_archives/qtbase-everywhere-src-5.14.2.tar.xz" \
    48b9e79220941665a9dd827548c6428f7aa3052ccba8f4f7e039a94aa1d2b28a
fetch qtdeclarative-everywhere-src-5.14.2.tar.xz "$qt_archives/qtdeclarative-everywhere-src-5.14.2.tar.xz" \
    a3c4617adc9760347c93d2eb6c25d22f620cd22f44afa0494eb499a805831650
fetch icu-56.1.tar.gz https://codeload.github.com/unicode-org/icu/tar.gz/refs/tags/release-56-1
fetch libgit2-1.9.7.tar.gz https://codeload.github.com/libgit2/libgit2/tar.gz/49e408b3208bc3093757a1c2db938d3590f3f412
fetch qtkeychain-0.15.0.tar.gz https://codeload.github.com/frankosterfeld/qtkeychain/tar.gz/refs/tags/0.15.0
fetch git-2.54.0.tar.xz https://www.kernel.org/pub/software/scm/git/git-2.54.0.tar.xz \
    f689162364c10de79ef89aa8dbf48731eb057e34edbbd20aca510ce0154681a3
fetch type2-runtime-20251108.tar.gz https://codeload.github.com/AppImage/type2-runtime/tar.gz/refs/tags/20251108
fetch fuse-3.15.0.tar.xz https://github.com/libfuse/libfuse/releases/download/fuse-3.15.0/fuse-3.15.0.tar.xz \
    70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0
fetch squashfuse-0.5.2.tar.gz https://codeload.github.com/vasi/squashfuse/tar.gz/0.5.2 \
    db0238c5981dabbd80ee09ae15387f390091668ca060a7bc38047912491443d3

sha256sum "${archives[@]}" > SHA256SUMS
tar -cf localgit-linux-corresponding-source.tar SHA256SUMS "${archives[@]}"
