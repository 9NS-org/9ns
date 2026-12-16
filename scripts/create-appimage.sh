#!/usr/bin/env bash
# Build a self-contained 9NS AppImage for Linux x86_64 

set -euo pipefail

LINUXDEPLOY_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_SHA256="c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d"
PLUGIN_QT_URL="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage"
PLUGIN_QT_SHA256="15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724"
APPIMAGETOOL_URL="https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
APPIMAGETOOL_SHA256="ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"

BUILD_DIR=""
OUTPUT_DIR=""
QT_PREFIX=""
TOOLS_DIR=""
VERSION=""

while [ $# -gt 0 ]; do
    case "$1" in
        --build-dir)  BUILD_DIR="$2"; shift 2 ;;
        --output-dir) OUTPUT_DIR="$2"; shift 2 ;;
        --qt)         QT_PREFIX="$2"; shift 2 ;;
        --tools-dir)  TOOLS_DIR="$2"; shift 2 ;;
        --version)    VERSION="$2"; shift 2 ;;
        *) echo "usage: create-appimage.sh --build-dir DIR --output-dir DIR --qt DIR [--tools-dir DIR] [--version X]" >&2; exit 2 ;;
    esac
done

[ -n "$BUILD_DIR" ] && [ -n "$OUTPUT_DIR" ] && [ -n "$QT_PREFIX" ] || {
    echo "error: --build-dir, --output-dir and --qt are required" >&2; exit 2; }

here="$(cd "$(dirname "$0")/.." && pwd)"
if [ -z "$VERSION" ]; then
    VERSION="$(tr -d '[:space:]' < "$here/VERSION")"
fi
[ -n "$VERSION" ] || { echo "error: VERSION is empty" >&2; exit 2; }

TOOLS_DIR="${TOOLS_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/9ns-appimage-tools}"
mkdir -p "$TOOLS_DIR" "$OUTPUT_DIR"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"
OUTPUT_DIR="$(cd "$OUTPUT_DIR" && pwd)"
QT_PREFIX="$(cd "$QT_PREFIX" && pwd)"

fetch_tool() {
    local url="$1" sha="$2" path="$3"
    if [ -f "$path" ] && echo "$sha  $path" | sha256sum -c - >/dev/null 2>&1; then
        return 0
    fi
    echo "Fetching $(basename "$path")"
    curl -fsSL "$url" -o "$path"
    echo "$sha  $path" | sha256sum -c - || {
        echo "error: checksum mismatch for $(basename "$path"); refusing to use it" >&2
        exit 1
    }
    chmod +x "$path"
}

fetch_tool "$LINUXDEPLOY_URL" "$LINUXDEPLOY_SHA256" "$TOOLS_DIR/linuxdeploy-x86_64.AppImage"
fetch_tool "$PLUGIN_QT_URL" "$PLUGIN_QT_SHA256" "$TOOLS_DIR/linuxdeploy-plugin-qt-x86_64.AppImage"
fetch_tool "$APPIMAGETOOL_URL" "$APPIMAGETOOL_SHA256" "$TOOLS_DIR/appimagetool-x86_64.AppImage"

command -v rsvg-convert >/dev/null 2>&1 || {
    echo "error: rsvg-convert (librsvg2-bin) is required to rasterize the app icon" >&2; exit 1; }

APPDIR="$BUILD_DIR/AppDir"
rm -rf "$APPDIR"

DESTDIR="$APPDIR" cmake --install "$BUILD_DIR" >/dev/null
for required in usr/bin/9ns usr/libexec/9ns/9nsd; do
    [ -e "$APPDIR/$required" ] || {
        echo "error: $required missing from the install tree; configure with -DCMAKE_INSTALL_PREFIX=/usr" >&2
        exit 1
    }
done

cp "$here/packaging/linux/9ns.desktop" "$APPDIR/9ns.desktop"
rsvg-convert -w 256 -h 256 "$here/src/resources/9ns-mark.svg" -o "$APPDIR/9ns.png"

export QMAKE="$QT_PREFIX/bin/qmake"
export PATH="$TOOLS_DIR:$QT_PREFIX/bin:$PATH"
export LD_LIBRARY_PATH="$QT_PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export APPIMAGE_EXTRACT_AND_RUN=1
export VERSION


"$TOOLS_DIR/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/9ns" \
    --desktop-file "$APPDIR/9ns.desktop" \
    --icon-file "$APPDIR/9ns.png" \
    --plugin qt

if [ ! -e "$APPDIR/AppRun" ]; then
    cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/usr/bin/9ns" "$@"
EOF
    chmod +x "$APPDIR/AppRun"
fi

OUTPUT="$OUTPUT_DIR/9ns-$VERSION-x86_64.AppImage"
rm -f "$OUTPUT"
ARCH=x86_64 "$TOOLS_DIR/appimagetool-x86_64.AppImage" --no-appstream "$APPDIR" "$OUTPUT"

[ -s "$OUTPUT" ] || { echo "error: appimagetool produced no output" >&2; exit 1; }
chmod +x "$OUTPUT"

size="$(wc -c < "$OUTPUT")"
[ "$size" -gt 10000000 ] || {
    echo "error: $OUTPUT is only $size bytes; an AppImage bundling Qt cannot be this small" >&2
    exit 1
}
echo "AppImage: $OUTPUT ($size bytes)"
sha256sum "$OUTPUT"
