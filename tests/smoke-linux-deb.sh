#!/usr/bin/env bash
# Run as root inside a disposable Ubuntu 24.04 environment with package dependencies and Xvfb.
set -euo pipefail

if [[ $# != 2 ]]; then
    echo "Usage: $0 PACKAGE_DEB SMOKE_REPOSITORY_PY" >&2
    exit 2
fi
package=$(realpath "$1")
repository_smoke=$(realpath "$2")
if dpkg-query -W -f='${db:Status-Status}\n' localgit 2>/dev/null | grep -Fxq installed; then
    echo "Use a clean test environment without a localgit installation." >&2
    exit 2
fi

workspace=$(mktemp -d)
trap 'rm -rf -- "$workspace"' EXIT
export HOME="$workspace/home" XDG_RUNTIME_DIR="$workspace/runtime"
mkdir -m 700 "$HOME" "$XDG_RUNTIME_DIR"
mkdir -m 1777 -p /tmp/.X11-unix
printf '%s\n' 'unrelated user file' > "$HOME/keep.txt"

dpkg --install "$package"
test "$(dpkg-query -W -f='${db:Status-Status}' localgit)" = installed
test "$(QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software /usr/bin/localgit --version)" = "localgit $(dpkg-deb -f "$package" Version)"
grep -Fx 'Exec=localgit' /usr/share/applications/io.github.miladmoham1400.localgit.desktop
xvfb-run -a env QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software /usr/bin/localgit --smoke
xvfb-run -a env QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software \
    python3 "$repository_smoke" /usr/bin/localgit

dpkg --remove localgit
test ! -e /usr/bin/localgit
test ! -e /usr/share/applications/io.github.miladmoham1400.localgit.desktop
grep -Fx 'unrelated user file' "$HOME/keep.txt"
