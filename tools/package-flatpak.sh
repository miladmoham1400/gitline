#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 4 ]]; then
    echo "Usage: $0 APPDIR GIT_INSTALL_TREE KERBEROS_TREE OUTPUT_DIRECTORY" >&2
    exit 2
fi

project=$(cd -- "$(dirname -- "$0")/.." && pwd)
appdir=$(realpath "$1")
git_tree=$(realpath "$2")
kerberos=$(realpath "$3")
mkdir -p "$4"
output=$(realpath "$4")
appid=io.github.miladmoham1400.localgit
runtime=org.freedesktop.Platform
sdk=org.freedesktop.Sdk
runtime_branch=25.08
branch=stable
version=$(<"$project/packaging/version.txt")
artifact="$output/localgit-$version-linux-x86_64.flatpak"
flatpak=${FLATPAK:-flatpak}
staging=$(mktemp -d "$output/.flatpak.XXXXXX")
trap 'rm -rf -- "$staging"' EXIT

test -x "$appdir/usr/bin/gitlane"
test -x "$git_tree/bin/git"
test "$("$git_tree/bin/git" --version)" = "git version 2.54.0"
test -x "$git_tree/libexec/git-core/git-remote-http"
test -s "$git_tree/share/licenses/git/COPYING"
test -s "$kerberos/lib/libgssapi_krb5.so.2"
test -s "$kerberos/licenses/debian-source-packages.txt"
files="$staging/app/files"
mkdir -p "$files"
# The payload is prebuilt. Exporting it does not require the runtime or SDK.
cat > "$staging/app/metadata" <<METADATA
[Application]
name=$appid
runtime=$runtime/x86_64/$runtime_branch
sdk=$sdk/x86_64/$runtime_branch
command=gitlane
METADATA
cp -a "$appdir/usr/." "$files/"
cp -a "$kerberos/lib/." "$files/lib/"
cp -a "$kerberos/licenses/." "$files/share/licenses/"
mv "$files/bin/gitlane" "$files/bin/gitlane-ui"
install -m 755 "$project/packaging/linux/flatpak-launch" "$files/bin/gitlane"
install -m 755 "$git_tree/bin/git" "$files/bin/git"
install -Dm755 "$git_tree/libexec/git-core/git-remote-http" "$files/libexec/git-core/git-remote-http"
ln -s git-remote-http "$files/libexec/git-core/git-remote-https"
for helper in git-sh-setup git-sh-i18n; do
    install -m 755 "$git_tree/libexec/git-core/$helper" "$files/libexec/git-core/$helper"
done
cp -a "$git_tree/share/git-core" "$files/share/"
install -Dm644 "$git_tree/share/licenses/git/COPYING" "$files/share/licenses/Git-COPYING.txt"
rm -- "$files/share/licenses/AppImage-runtime-LICENSE.txt"
install -Dm644 "$appdir/$appid.desktop" "$files/share/applications/$appid.desktop"
install -Dm644 "$appdir/$appid.png" "$files/share/icons/hicolor/128x128/apps/$appid.png"
strip --strip-unneeded "$files/bin/git" "$files/libexec/git-core/git-remote-http"
"$flatpak" build-finish --command=gitlane --socket=x11 --share=ipc --share=network \
    --device=dri --filesystem=home --talk-name=org.freedesktop.secrets \
    --talk-name=org.kde.kwalletd5 --talk-name=org.kde.kwalletd6 "$staging/app"
"$flatpak" build-export --arch=x86_64 "$staging/repo" "$staging/app" "$branch"
"$flatpak" build-bundle --arch=x86_64 --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
    "$staging/repo" "$staging/candidate.flatpak" "$appid" "$branch"
mv -- "$staging/candidate.flatpak" "$artifact"
{
    printf 'download_bytes=%s\n' "$(stat -c %s "$artifact")"
    printf 'payload_bytes=%s\n' "$(find "$files" -type f -printf '%s\n' | awk '{sum += $1} END {printf "%.0f", sum}')"
    printf 'sha256=%s\n' "$(sha256sum "$artifact" | cut -d ' ' -f 1)"
} | tee "$output/flatpak-size-report.txt"
