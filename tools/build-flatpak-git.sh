#!/usr/bin/env bash
# Run inside the target Flatpak SDK. The prefix embedded in Git is /app.
set -euo pipefail

if [[ $# != 2 ]]; then
    echo "Usage: $0 SOURCE_ARCHIVE INSTALL_TREE" >&2
    exit 2
fi
version=2.54.0
checksum=f689162364c10de79ef89aa8dbf48731eb057e34edbbd20aca510ce0154681a3
archive=$(realpath "$1")
mkdir -p "$2"
destination=$(realpath "$2")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
[[ $(sha256sum "$archive" | cut -d ' ' -f 1) == "$checksum" ]]
tar -xf "$archive" -C "$work"
source="$work/git-$version"
make -C "$source" -j"${GIT_BUILD_JOBS:-2}" prefix=/app NO_TCLTK=YesPlease NO_GETTEXT=YesPlease NO_EXPAT=YesPlease
make -C "$source" prefix=/app NO_TCLTK=YesPlease NO_GETTEXT=YesPlease NO_EXPAT=YesPlease DESTDIR="$destination" install
install -Dm644 "$source/COPYING" "$destination/app/share/licenses/git/COPYING"
