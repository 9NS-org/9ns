#!/usr/bin/env bash
#   scripts/fetch-qt-sdk.sh <prefix-dir>

set -euo pipefail

QT_VERSION="6.12.1"
QT_MIRROR="${QT_MIRROR:-https://download.qt.io/online/qtsdkrepository}"
REPO="$QT_MIRROR/linux_x64/desktop/qt6_6121/qt6_6121/qt.qt6.6121.linux_gcc_64"
PREFIX="${1:?usage: fetch-qt-sdk.sh <prefix-dir>}"
PREFIX="$(mkdir -p "$PREFIX" && cd "$PREFIX" && pwd)"
MODULES="qtbase qtsvg qttools qtwayland qtdeclarative icu"

sevenzip=""
for candidate in 7zz 7z 7za; do
    if command -v "$candidate" >/dev/null 2>&1; then
        sevenzip="$candidate"
        break
    fi
done
[ -n "$sevenzip" ] || { echo "error: 7z/7zz is required to extract Qt archives" >&2; exit 1; }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

echo "Listing $REPO"
curl -fsSL "$REPO/" -o "$work/listing.html"
grep -oE 'href="[^"]+\.7z"' "$work/listing.html" | sed 's/href="//;s/"//' | sort -u > "$work/archives.txt"

for module in $MODULES; do
    archive="$(grep -E "^${QT_VERSION}-[^/]*${module}-" "$work/archives.txt" | head -n 1 || true)"
    if [ -z "$archive" ]; then
        echo "error: no $module archive found for Qt $QT_VERSION in $REPO" >&2
        exit 1
    fi

    echo "Fetching $archive"
    curl -fsSL "$REPO/$archive" -o "$work/$archive"
    curl -fsSL "$REPO/$archive.sha1" -o "$work/$archive.sha1"
    expected="$(tr -d '[:space:]' < "$work/$archive.sha1")"
    printf '%s  %s\n' "$expected" "$archive" > "$work/$archive.sum"
    (cd "$work" && sha1sum -c "$archive.sum")

    extract_log="$work/extract-$module.log"
    status=0
    "$sevenzip" x -y "-o$PREFIX" "$work/$archive" >"$extract_log" 2>&1 || status=$?
    if [ "$status" -ne 0 ]; then
        other_errors="$(grep -E '^(ERROR|Error)' "$extract_log" \
            | grep -v 'Dangerous link via another link was ignored' || true)"
        if [ -n "$other_errors" ] \
            || ! grep -q 'Dangerous link via another link was ignored' "$extract_log"; then
            cat "$extract_log" >&2
            exit 1
        fi
        grep 'Dangerous link via another link was ignored' "$extract_log" >&2
    fi
done

python3 "$(dirname "$0")/repair_qt_sdk.py" "$PREFIX"

qt_probe="$("$PREFIX/bin/qmake" -query QT_VERSION)"
if [ "$qt_probe" != "$QT_VERSION" ]; then
    echo "error: qmake reports Qt $qt_probe, expected $QT_VERSION" >&2
    exit 1
fi
lupdate_probe="$("$PREFIX/bin/lupdate" -version 2>&1 | grep -oE "${QT_VERSION//./\\.}" | head -n 1 || true)"
if [ "$lupdate_probe" != "$QT_VERSION" ]; then
    echo "error: lupdate does not report Qt $QT_VERSION" >&2
    exit 1
fi

echo "Qt $QT_VERSION SDK ready at $PREFIX"
