#!/usr/bin/env bash
# Copy the Debian-family compatibility libraries needed by Qt 5.14.2 Qt Network.
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: $0 OUTPUT_DIRECTORY" >&2
    exit 2
fi

mkdir -p "$1/lib" "$1/licenses"
output=$(realpath "$1")
install_library() {
    local package=$1 soname=$2
    local library
    library=$(dpkg-query -L "$package" | awk -v suffix="/x86_64-linux-gnu/$soname" \
        'substr($0, length($0) - length(suffix) + 1) == suffix { print }')
    test -f "$library"
    install -m 755 "$library" "$output/lib/$soname"
    install -m 644 "/usr/share/doc/$package/copyright" "$output/licenses/$package-copyright.txt"
    dpkg-query -W -f='${source:Package}=${source:Version}\n' "$package"
}

{
    install_library libgssapi-krb5-2 libgssapi_krb5.so.2
    install_library libkrb5-3 libkrb5.so.3
    install_library libk5crypto3 libk5crypto.so.3
    install_library libkrb5support0 libkrb5support.so.0
    install_library libkeyutils1 libkeyutils.so.1
    install_library libcom-err2 libcom_err.so.2
} | sort -u > "$output/licenses/debian-source-packages.txt"
