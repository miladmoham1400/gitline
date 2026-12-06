#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 && $# != 3 ]]; then
    echo "Usage: $0 RELEASE_BINARY OUTPUT_DIRECTORY [NOTICES_DIRECTORY]" >&2
    exit 2
fi
: "${GITLANE_LIBGIT2_PREFIX:?Set GITLANE_LIBGIT2_PREFIX to the installed libgit2 SDK.}"

repo=$(cd -- "$(dirname -- "$0")/.." && pwd)
binary=$(realpath "$1")
mkdir -p "$2"
output=$(realpath "$2")
appdir="$output/localgit.AppDir"
tools="$output/tools"
appid=io.github.miladmoham1400.localgit
artifact="$output/localgit-x86_64.AppImage"
qt_libs=$(qmake -query QT_INSTALL_LIBS)
qt_plugins=$(qmake -query QT_INSTALL_PLUGINS)
qt_qml=$(qmake -query QT_INSTALL_QML)
[[ $(qmake -query QT_VERSION) == 5.14.2 && $(uname -m) == x86_64 ]]

# Start with a new staging directory so removed dependencies cannot persist.
staging=$(mktemp -d "$output/.appdir.XXXXXX")
trap 'rm -rf -- "$staging"' EXIT
chmod 755 "$staging"
mkdir -p "$staging/usr/"{bin,lib,plugins/platforms,plugins/imageformats,qml,share/licenses} "$tools"

install -m 755 "$repo/packaging/linux/AppRun" "$staging/AppRun"
install -m 644 "$repo/packaging/linux/$appid.desktop" "$staging/"
install -m 644 "$repo/src/app/brand-mark.png" "$staging/$appid.png"
ln -s "$appid.png" "$staging/.DirIcon"
install -m 644 "$repo/packaging/linux/qt.conf" "$staging/usr/bin/"
if [[ $# == 2 ]]; then
    python3 "$repo/tools/collect-release-notices.py" linux "$output/notices"
    set -- "$@" "$output/notices"
fi
for name in LICENSE THIRD-PARTY-NOTICES.md Qt-LGPL-3.txt Qt-GPL-3.txt libgit2-COPYING.txt QtKeychain-COPYING.txt ICU-LICENSE.html AppImage-runtime-LICENSE.txt; do
    install -m 644 "$3/$name" "$staging/usr/share/licenses/"
done
install -m 755 "$binary" "$staging/usr/bin/gitlane"

for module in Core DBus Gui Network Qml QmlModels QmlWorkerScript Quick XcbQpa; do
    install -m 755 "$qt_libs/libQt5$module.so.5" "$staging/usr/lib/"
done
for module in data i18n uc; do
    install -m 755 "$qt_libs/libicu$module.so.56" "$staging/usr/lib/"
done
install -m 755 "$GITLANE_LIBGIT2_PREFIX/lib/libgit2.so.1.9" "$staging/usr/lib/"
install -m 755 "$qt_plugins/platforms/"libq{xcb,offscreen}.so "$staging/usr/plugins/platforms/"
install -m 755 "$qt_plugins/imageformats/"libq{gif,jpeg}.so "$staging/usr/plugins/imageformats/"

for module in QtQuick.2 QtQuick/Window.2 QtQuick/Layouts; do
    mkdir -p "$staging/usr/qml/$module"
    install -m 644 "$qt_qml/$module/qmldir" "$staging/usr/qml/$module/"
    install -m 755 "$qt_qml/$module/"*.so "$staging/usr/qml/$module/"
done

# Development binaries carry a qmake SDK runpath. AppRun uses relocated libraries.
patchelf --remove-rpath "$staging/usr/bin/gitlane"
strip --strip-unneeded "$staging/usr/bin/gitlane"
find "$staging/usr" -type f -name '*.so*' -exec strip --strip-unneeded {} +

fetch() {
    local url=$1 path=$2 digest=$3
    if [[ ! -f $path ]]; then
        curl --fail --silent --show-error --location --retry 3 "$url" -o "$path.part"
        mv "$path.part" "$path"
    fi
    printf '%s  %s\n' "$digest" "$path" | sha256sum --check --status
}
fetch https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
    "$tools/appimagetool" ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
fetch https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    "$tools/runtime-x86_64" 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
chmod +x "$tools/appimagetool"
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$tools/appimagetool" \
    --runtime-file "$tools/runtime-x86_64" --comp zstd \
    --mksquashfs-opt=-Xcompression-level --mksquashfs-opt=19 "$staging" "$artifact"
rm -rf -- "$appdir"
mv "$staging" "$appdir"
{
    printf 'download_bytes=%s\n' "$(stat -c %s "$artifact")"
    printf 'extracted_payload_bytes=%s\n' "$(find "$appdir" -type f -printf '%s\n' | awk '{ sum += $1 } END { printf "%.0f", sum }')"
    printf 'sha256=%s\n' "$(sha256sum "$artifact" | cut -d ' ' -f 1)"
} | tee "$output/size-report.txt"
