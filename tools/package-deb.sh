#!/usr/bin/env bash
# Package the same allowlisted Linux payload as the AppImage.
set -euo pipefail

if [[ $# != 2 ]]; then
    echo "Usage: $0 APPDIR OUTPUT_DIRECTORY" >&2
    exit 2
fi
project=$(cd -- "$(dirname -- "$0")/.." && pwd)
appdir=$(realpath "$1")
mkdir -p "$2"
output=$(realpath "$2")
version=$(<"$project/packaging/version.txt")
app_id=io.github.miladmoham1400.localgit
artifact="$output/localgit_${version}_amd64.deb"
staging=$(mktemp -d "$output/.deb.XXXXXX")
trap 'rm -rf -- "$staging"' EXIT
chmod 755 "$staging"

test -x "$appdir/usr/bin/gitlane"
install -d "$staging/DEBIAN" "$staging/usr/bin" "$staging/usr/lib/localgit/usr" \
    "$staging/usr/share/doc/localgit"
install -m 755 "$appdir/AppRun" "$staging/usr/lib/localgit/AppRun"
cp -a "$appdir/usr/." "$staging/usr/lib/localgit/usr/"
mv "$staging/usr/lib/localgit/usr/share/licenses" "$staging/usr/share/doc/localgit/licenses"
rm -- "$staging/usr/share/doc/localgit/licenses/AppImage-runtime-LICENSE.txt"
cp "$staging/usr/share/doc/localgit/licenses/THIRD-PARTY-NOTICES.md" "$staging/usr/share/doc/localgit/copyright"

cat > "$staging/usr/bin/localgit" <<'LAUNCHER'
#!/bin/sh
exec /usr/lib/localgit/AppRun "$@"
LAUNCHER
chmod 755 "$staging/usr/bin/localgit"
install -d "$staging/usr/share/applications"
sed 's/^Exec=gitlane$/Exec=localgit/' "$appdir/$app_id.desktop" \
    > "$staging/usr/share/applications/$app_id.desktop"
install -Dm644 "$appdir/$app_id.png" "$staging/usr/share/icons/hicolor/128x128/apps/$app_id.png"

payload=$(find "$staging/usr" -type f -printf '%s\n' | awk '{sum += $1} END {printf "%.0f", sum}')
cat > "$staging/DEBIAN/control" <<CONTROL
Package: localgit
Version: $version
Section: devel
Priority: optional
Architecture: amd64
Maintainer: localgit contributors <miladmoham1400@users.noreply.github.com>
Homepage: https://github.com/miladmoham1400/gitline
Installed-Size: $(((payload + 1023) / 1024))
Depends: git (>= 1:2.43), libc6 (>= 2.38), libstdc++6, libgcc-s1, libatomic1, libglib2.0-0t64, libdbus-1-3, libgl1, libgssapi-krb5-2, libfontconfig1, libfreetype6, libx11-6, libx11-xcb1, libxext6, libxcb1, libxcb-xkb1, libxkbcommon0, libxkbcommon-x11-0, zlib1g
Recommends: curl, fonts-dejavu-core, openssh-client
Description: desktop Git client
 Browse commit history, review and stage changes, manage branches, and
 inspect GitHub and GitLab requests.
CONTROL
(
    cd "$staging"
    find usr -type f -print0 | LC_ALL=C sort -z | xargs -0 md5sum > DEBIAN/md5sums
)
dpkg-deb --root-owner-group -Zxz -z6 --build "$staging" "$artifact"
{
    printf 'download_bytes=%s\n' "$(stat -c %s "$artifact")"
    printf 'payload_bytes=%s\n' "$payload"
    printf 'sha256=%s\n' "$(sha256sum "$artifact" | cut -d ' ' -f 1)"
} | tee "$output/deb-size-report.txt"
