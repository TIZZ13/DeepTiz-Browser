#!/usr/bin/env bash
# Build a portable DeepTiz Browser AppImage for Linux x86_64.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
TOOLS_DIR="${APPIMAGE_TOOLS_DIR:-$ROOT/build/appimage-tools}"
VERSION="$(sed -n 's/^project(DeepTizBrowser VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -1)"
VERSION="${VERSION:-1.1.0}"
case "$DIST_DIR" in /*) ;; *) DIST_DIR="$ROOT/$DIST_DIR" ;; esac
case "$BUILD_DIR" in /*) ;; *) BUILD_DIR="$ROOT/$BUILD_DIR" ;; esac
case "$TOOLS_DIR" in /*) ;; *) TOOLS_DIR="$ROOT/$TOOLS_DIR" ;; esac

BIN="$BUILD_DIR/deeptiz-browser"
if [ ! -x "$BIN" ]; then
    echo "deeptiz-browser not found in $BUILD_DIR (build the project first)" >&2
    exit 1
fi
mkdir -p "$DIST_DIR" "$TOOLS_DIR"

fetch_tool() {
    local name="$1" url="$2"
    local dest="$TOOLS_DIR/$name"
    if [ ! -x "$dest" ]; then
        echo "Downloading $name..."
        curl -fL --retry 3 --connect-timeout 20 -o "$dest.tmp" "$url"
        chmod +x "$dest.tmp"
        mv -f "$dest.tmp" "$dest"
    fi
}

fetch_tool linuxdeploy-x86_64.AppImage \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
fetch_tool linuxdeploy-plugin-qt-x86_64.AppImage \
    "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"
fetch_tool appimagetool-x86_64.AppImage \
    "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage"

if [ -z "${QMAKE:-}" ]; then
    if [ -n "${QT_ROOT_DIR:-}" ] && [ -x "$QT_ROOT_DIR/bin/qmake" ]; then
        QMAKE="$QT_ROOT_DIR/bin/qmake"
    elif command -v qmake6 >/dev/null 2>&1; then
        QMAKE="$(command -v qmake6)"
    elif command -v qmake >/dev/null 2>&1; then
        QMAKE="$(command -v qmake)"
    else
        echo "qmake not found; set QMAKE or QT_ROOT_DIR" >&2
        exit 1
    fi
fi
APP_DIR="$(mktemp -d)"
trap 'rm -rf "$APP_DIR"' EXIT

# Some distributions ship extra Qt plugins with unavailable dependencies
# (e.g. kimg_jxr.so needing libjpegxr.so). Filter broken plugins out through
# a tiny qmake wrapper so linuxdeploy-plugin-qt only sees deployable plugins.
QMAKE_RESOLVED="$(command -v "$QMAKE" 2>/dev/null || true)"
if [ -n "$QMAKE_RESOLVED" ] && [ -x "$QMAKE_RESOLVED" ]; then
    QMAKE_RESOLVED="$(readlink -f "$QMAKE_RESOLVED" 2>/dev/null || echo "$QMAKE_RESOLVED")"
    PLUGIN_SRC="$("$QMAKE_RESOLVED" -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
    if [ -n "$PLUGIN_SRC" ] && [ -d "$PLUGIN_SRC" ]; then
        PLUGIN_FILTER="$APP_DIR/qt-plugins"
        mkdir -p "$PLUGIN_FILTER"
        while IFS= read -r rel; do
            [ -n "$rel" ] || continue
            src="$PLUGIN_SRC/$rel"
            case "$rel" in
                *.so|*.so.*)
                    if ldd "$src" 2>/dev/null | grep -q 'not found'; then
                        echo "Skipping Qt plugin with missing dependencies: $rel" >&2
                        continue
                    fi
                    ;;
            esac
            mkdir -p "$PLUGIN_FILTER/$(dirname "$rel")"
            ln -s "$src" "$PLUGIN_FILTER/$rel"
        done < <(find "$PLUGIN_SRC" \( -type f -o -type l \) -printf '%P\n')
        QMAKE_WRAPPER="$APP_DIR/qmake-wrapper"
        cat > "$QMAKE_WRAPPER" <<WRAPPER
#!/bin/sh
if [ "\$1" = "-query" ] && [ "\$#" -eq 2 ] && [ "\$2" = "QT_INSTALL_PLUGINS" ]; then
    printf '%s\n' "\$DT_QT_PLUGIN_DIR"
    exit 0
fi
if [ "\$1" = "-query" ] && [ "\$#" -eq 1 ]; then
    "\$DT_REAL_QMAKE" -query | while IFS= read -r line; do
        case "\$line" in
            QT_INSTALL_PLUGINS:*) echo "QT_INSTALL_PLUGINS:\$DT_QT_PLUGIN_DIR" ;;
            *) echo "\$line" ;;
        esac
    done
    exit 0
fi
exec "\$DT_REAL_QMAKE" "\$@"
WRAPPER
        chmod +x "$QMAKE_WRAPPER"
        export DT_QT_PLUGIN_DIR="$PLUGIN_FILTER"
        export DT_REAL_QMAKE="$QMAKE_RESOLVED"
        QMAKE="$QMAKE_WRAPPER"
    fi
fi
export QMAKE

APPDIR="$APP_DIR/DeepTizBrowser.AppDir"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/icons/hicolor/512x512/apps" \
    "$APPDIR/usr/share/icons/hicolor/256x256/apps" \
    "$APPDIR/usr/share/applications" "$APPDIR/usr/share/metainfo" \
    "$APPDIR/usr/share/doc/deeptiz-browser"
install -m 755 "$BIN" "$APPDIR/usr/bin/deeptiz-browser"
install -m 644 "$ROOT/assets/logo-512.png" "$APPDIR/usr/share/icons/hicolor/512x512/apps/deeptiz-browser.png"
install -m 644 "$ROOT/assets/logo-256.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/deeptiz-browser.png"
install -m 644 "$ROOT/assets/deeptiz-browser.desktop" "$APPDIR/usr/share/applications/deeptiz-browser.desktop"
install -m 644 "$ROOT/assets/deeptiz-browser.metainfo.xml" "$APPDIR/usr/share/metainfo/deeptiz-browser.metainfo.xml"
for doc in README.md README.ru.md LICENSE PRIVACY.md THIRD_PARTY_NOTICES.md CHANGELOG.md; do
    if [ -f "$ROOT/$doc" ]; then
        install -m 644 "$ROOT/$doc" "$APPDIR/usr/share/doc/deeptiz-browser/$doc"
    fi
done

export PATH="$TOOLS_DIR:$PATH"
export APPIMAGE_EXTRACT_AND_RUN=1
export ARCH=x86_64
export VERSION="$VERSION"
# The bundled strip in linuxdeploy is too old for newer ELF .relr.dyn sections.
export NO_STRIP="${NO_STRIP:-1}"
if [ -z "${EXTRA_PLATFORM_PLUGINS:-}" ] && [ -f "${DT_QT_PLUGIN_DIR:-${PLUGIN_SRC:-/nonexistent}}/platforms/libqwayland.so" ]; then
    export EXTRA_PLATFORM_PLUGINS="libqwayland.so"
fi

"$TOOLS_DIR/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    --plugin qt \
    --desktop-file "$ROOT/assets/deeptiz-browser.desktop" \
    --icon-file "$ROOT/assets/logo-512.png"

OUT="$DIST_DIR/DeepTiz-Browser-${VERSION}-linux-x64.AppImage"
rm -f "$OUT"
"$TOOLS_DIR/appimagetool-x86_64.AppImage" --no-appstream --comp zstd "$APPDIR" "$OUT"
echo "AppImage: $OUT"
ls -lh "$OUT"
