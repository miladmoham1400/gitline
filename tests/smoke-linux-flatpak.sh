#!/usr/bin/env bash
# Run after installing the bundle and its declared runtime in an isolated user installation.
set -euo pipefail

project=$(cd -- "$(dirname -- "$0")/.." && pwd)
export LOCALGIT_FLATPAK=${FLATPAK:-flatpak}
export LOCALGIT_APP_ID=${1:-io.github.miladmoham1400.localgit}
base=${XDG_CACHE_HOME:-"$HOME/.cache"}
mkdir -p "$base"
fixture=$(mktemp -d "$base/localgit-flatpak-smoke.XXXXXX")
trap 'rm -rf -- "$fixture"' EXIT
export TMPDIR="$fixture"

"$LOCALGIT_FLATPAK" run --user --command=git "$LOCALGIT_APP_ID" --version
"$LOCALGIT_FLATPAK" run --user --env=QT_QPA_PLATFORM=offscreen --env=QT_QUICK_BACKEND=software \
    "$LOCALGIT_APP_ID" --version

cat > "$fixture/run-localgit" <<'LAUNCHER'
#!/usr/bin/env bash
set -euo pipefail
exec "$LOCALGIT_FLATPAK" run --user --filesystem="$TMPDIR:ro" \
    --env=QT_QPA_PLATFORM=offscreen --env=QT_QUICK_BACKEND=software "$LOCALGIT_APP_ID" "$@"
LAUNCHER
chmod +x "$fixture/run-localgit"
python3 "$project/tests/smoke_repository.py" "$fixture/run-localgit"
