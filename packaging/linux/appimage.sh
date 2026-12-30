#!/usr/bin/env bash
# Build a portable DeepTiz Browser AppImage for Linux x86_64.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
TOOLS_DIR="${APPIMAGE_TOOLS_DIR:-$ROOT/build/appimage-tools}"
VERSION="$(sed -n 's/^project(DeepTizBrowser VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -1)"
VERSION="${VERSION:-1.2.12}"

RUNTIME_FILE="$ROOT/packaging/linux/runtime/runtime-x86_64"
RUNTIME_SHA256="c6c04f79d17e3b1b20b5fa5ecf90c63b461ba09b67a3ddaee397368cf1dc922f"
if [[ ! -x "$RUNTIME_FILE" ]] || ! printf '%s  %s\n' "$RUNTIME_SHA256" "$RUNTIME_FILE" | sha256sum --status --check; then
    echo "Verified DeepTiz AppImage runtime missing, non-executable or SHA-256 mismatch. See packaging/linux/runtime/README.md." >&2
    exit 1
fi
if [[ "${1:-}" == --verify-runtime ]]; then
    "$RUNTIME_FILE" --appimage-version
    echo "DeepTiz AppImage runtime SHA-256 verified."
    exit 0
fi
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
# Qt 6.8 splits the Wayland EGL client buffer integration into a plugin that
# linuxdeploy-plugin-qt does not deploy automatically; copy it so Wayland
# sessions get hardware-accelerated buffers instead of an empty integration list.
QT_PLUGIN_SRC="${DT_QT_PLUGIN_DIR:-${PLUGIN_SRC:-}}"
WAYLAND_EGL_PLUGIN="$QT_PLUGIN_SRC/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so"
if [ -n "$QT_PLUGIN_SRC" ] && [ -e "$WAYLAND_EGL_PLUGIN" ]; then
    mkdir -p "$APPDIR/usr/plugins/wayland-graphics-integration-client"
    cp -L "$WAYLAND_EGL_PLUGIN" "$APPDIR/usr/plugins/wayland-graphics-integration-client/"
    chmod u+rw,go+r "$APPDIR/usr/plugins/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so"
fi
install -m 644 "$ROOT/assets/logo-512.png" "$APPDIR/usr/share/icons/hicolor/512x512/apps/deeptiz-browser.png"
install -m 644 "$ROOT/assets/logo-256.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/deeptiz-browser.png"
install -m 644 "$ROOT/assets/deeptiz-browser.desktop" "$APPDIR/usr/share/applications/deeptiz-browser.desktop"
install -m 644 "$ROOT/assets/deeptiz-browser.metainfo.xml" "$APPDIR/usr/share/metainfo/deeptiz-browser.metainfo.xml"
for doc in README.md README.ru.md LICENSE PRIVACY.md THIRD_PARTY_NOTICES.md FONT_LICENSES.md AI_DISCLOSURE.md CHANGELOG.md; do
    if [ -f "$ROOT/$doc" ]; then
        install -m 644 "$ROOT/$doc" "$APPDIR/usr/share/doc/deeptiz-browser/$doc"
    fi
done
install -m 644 "$ROOT/src/third_party/miniz/LICENSE" "$APPDIR/usr/share/doc/deeptiz-browser/miniz-LICENSE.txt"

export PATH="$TOOLS_DIR:$PATH"
export APPIMAGE_EXTRACT_AND_RUN=1
export ARCH=x86_64
export VERSION="$VERSION"
# The bundled strip in linuxdeploy is too old for newer ELF .relr.dyn sections.
export NO_STRIP="${NO_STRIP:-1}"
if [ -z "${EXTRA_PLATFORM_PLUGINS:-}" ]; then
    PLATFORM_DIR="${DT_QT_PLUGIN_DIR:-${PLUGIN_SRC:-/nonexistent}}/platforms"
    WAYLAND_PLUGINS=""
    # Qt 6.8 ships libqwayland-egl.so + libqwayland-generic.so; newer Qt builds
    # may ship a single libqwayland.so. Deploy whichever are present.
    for wp in libqwayland.so libqwayland-egl.so libqwayland-generic.so; do
        if [ -f "$PLATFORM_DIR/$wp" ]; then
            WAYLAND_PLUGINS="${WAYLAND_PLUGINS:+$WAYLAND_PLUGINS;}$wp"
        fi
    done
    if [ -n "$WAYLAND_PLUGINS" ]; then
        export EXTRA_PLATFORM_PLUGINS="$WAYLAND_PLUGINS"
    fi
fi

# KWindowEffects needs its platform backends as well as libKF6WindowSystem.
# Linuxdeploy's Qt plugin does not automatically discover KDE platform plugins.
# Explicitly include both from the same Qt-compatible KF6 build, never a partial bundle.
KDE_DEPLOY_ARGS=()
ELF_NEEDED="$(LC_ALL=C readelf -d "$BIN")"
if [[ "$ELF_NEEDED" == *'libKF6WindowSystem.so.6'* ]]; then
    KDE_PLUGIN_DIR="${DEEPTIZ_KF6_PLUGIN_DIR:-${PLUGIN_SRC:-/nonexistent}/kf6/kwindowsystem}"
    KDE_DEST="$APPDIR/usr/plugins/kf6/kwindowsystem"
    mkdir -p "$KDE_DEST"
    for plugin in KF6WindowSystemKWaylandPlugin.so KF6WindowSystemX11Plugin.so; do
        if [[ ! -f "$KDE_PLUGIN_DIR/$plugin" ]] || [[ "$(ldd "$KDE_PLUGIN_DIR/$plugin" 2>&1)" == *'not found'* ]]; then
            echo "Required KWindowSystem platform plugin is missing or incompatible: $plugin" >&2
            exit 1
        fi
        cp -L "$KDE_PLUGIN_DIR/$plugin" "$KDE_DEST/$plugin"
        chmod u+rw,go+r "$KDE_DEST/$plugin"
        KDE_DEPLOY_ARGS+=(--deploy-deps-only "$KDE_DEST/$plugin")
    done
    KDE_QML_SRC="${DEEPTIZ_KF6_QML_DIR:-$("${QMAKE_RESOLVED:-$QMAKE}" -query QT_INSTALL_QML)/org/kde/kwindowsystem}"
    if [[ -d "$KDE_QML_SRC" ]]; then
        KDE_QML_DST="$APPDIR/usr/qml/org/kde/kwindowsystem"
        mkdir -p "$KDE_QML_DST"
        cp -aL "$KDE_QML_SRC/." "$KDE_QML_DST/"
        while IFS= read -r -d '' module; do
            KDE_DEPLOY_ARGS+=(--deploy-deps-only "$module")
        done < <(find "$KDE_QML_DST" -type f -name '*.so' -print0)
    fi
    KDE_LOCALE_DIR="${DEEPTIZ_KF6_LOCALE_DIR:-/usr/share/locale}"
    if [[ -d "$KDE_LOCALE_DIR" ]]; then
        while IFS= read -r -d '' qm; do
            rel="${qm#"$KDE_LOCALE_DIR/"}"
            install -D -m 644 "$qm" "$APPDIR/usr/share/locale/$rel"
        done < <(find "$KDE_LOCALE_DIR" -type f -name kwindowsystem6_qt.qm -print0)
    fi
fi

"$TOOLS_DIR/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    "${KDE_DEPLOY_ARGS[@]}" \
    --plugin qt \
    --desktop-file "$ROOT/assets/deeptiz-browser.desktop" \
    --icon-file "$ROOT/assets/logo-512.png"

# Complete version-matched NSS runtime before creating any shared AppDir
# formats (AppImage, DEB, Flatpak). NSS uses dlopen, which linuxdeploy's ELF
# dependency walk cannot discover. Query the original Qt SDK, not the
# already deployed/patched libraries, to locate matching provider modules.
if [[ -f "$APPDIR/usr/lib/libnss3.so" ]]; then
    QT_LIB_DIR="$("${QMAKE_RESOLVED:-$QMAKE}" -query QT_INSTALL_LIBS)"
    QT_WEBENGINE_DEPS="$(LC_ALL=C ldd "$QT_LIB_DIR/libQt6WebEngineCore.so.6")"
    NSS_ORIGINAL="$(awk '$1 == "libnss3.so" && $2 == "=>" {print $3}' <<<"$QT_WEBENGINE_DEPS")"
    [[ -f "$NSS_ORIGINAL" ]] || { echo "Cannot locate original linked NSS runtime" >&2; exit 1; }
    bash "$ROOT/packaging/linux/complete-nss-bundle.sh" "$APPDIR" "$(dirname "$(realpath -e "$NSS_ORIGINAL")")"
fi

# AppImage runtime is source-built, vendored, and verified at script entry.
# Optional existing FUSE uses the compressed payload; no-FUSE falls back locally.
PATCHED_RUNTIME="$RUNTIME_FILE"

OUT="$DIST_DIR/DeepTiz-Browser-${VERSION}-linux-x64.AppImage"
rm -f "$OUT"
"$TOOLS_DIR/appimagetool-x86_64.AppImage" --no-appstream --comp zstd --runtime-file "$PATCHED_RUNTIME" "$APPDIR" "$OUT"
echo "AppImage: $OUT"
ls -lh "$OUT"
