#!/usr/bin/env bash
# Build a portable DeepTiz Browser AppImage for Linux x86_64.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
TOOLS_DIR="${APPIMAGE_TOOLS_DIR:-$ROOT/build/appimage-tools}"
VERSION="$(sed -n 's/^project(DeepTizBrowser VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -1)"
VERSION="${VERSION:-1.2.10}"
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
fetch_tool runtime-x86_64 \
    "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64"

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

"$TOOLS_DIR/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    --plugin qt \
    --desktop-file "$ROOT/assets/deeptiz-browser.desktop" \
    --icon-file "$ROOT/assets/logo-512.png"

# Make the AppImage launch even on systems without FUSE/libfuse2/fusermount:
# patch the official type2 runtime so it uses its built-in extract-and-run
# path directly instead of requiring a FUSE mount.
PATCHED_RUNTIME="$TOOLS_DIR/runtime-deeptiz-x86_64"
python3 - "$TOOLS_DIR/runtime-x86_64" "$PATCHED_RUNTIME" <<'PATCH_RUNTIME'
import struct, sys

src, dst = sys.argv[1], sys.argv[2]
data = bytearray(open(src, 'rb').read())
if data[:4] != b'\x7fELF' or data[4] != 2:
    raise SystemExit('unexpected AppImage runtime format')

e_phoff = struct.unpack_from('<Q', data, 32)[0]
e_phentsize = struct.unpack_from('<H', data, 54)[0]
e_phnum = struct.unpack_from('<H', data, 56)[0]
segments = []
for i in range(e_phnum):
    base = e_phoff + i * e_phentsize
    p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from('<IIQQQQQQ', data, base)
    if p_type == 1:
        segments.append((p_offset, p_vaddr, p_filesz))

def off_to_va(off):
    for p_offset, p_vaddr, p_filesz in segments:
        if p_offset <= off < p_offset + p_filesz:
            return p_vaddr + (off - p_offset)
    return None

needle = b'APPIMAGE_EXTRACT_AND_RUN\x00'
str_off = data.find(needle)
if str_off < 0:
    raise SystemExit('APPIMAGE_EXTRACT_AND_RUN string not found in runtime')
str_va = off_to_va(str_off)

patched = 0
for pos in range(len(data) - 24):
    if data[pos:pos + 3] != b'\x48\x8d\x3d':
        continue
    disp = struct.unpack_from('<i', data, pos + 3)[0]
    lea_va = off_to_va(pos)
    if lea_va is None or lea_va + 7 + disp != str_va:
        continue
    # lea rdi, [rip+...]; call getenv; test rax, rax; jne extract_and_run
    if data[pos + 7] != 0xe8 or data[pos + 12:pos + 17] != b'\x48\x85\xc0\x0f\x85':
        continue
    rel = struct.unpack_from('<i', data, pos + 17)[0]
    # 0f 85 rel32 (6 bytes) -> e9 rel32+1; 90 (unconditional jump, 5 bytes + nop)
    data[pos + 15:pos + 21] = b'\xe9' + struct.pack('<i', rel + 1) + b'\x90'
    patched += 1
    break

if patched != 1:
    raise SystemExit('could not locate APPIMAGE_EXTRACT_AND_RUN branch in runtime (runtime format changed?)')
with open(dst, 'wb') as f:
    f.write(data)
PATCH_RUNTIME
chmod +x "$PATCHED_RUNTIME"

OUT="$DIST_DIR/DeepTiz-Browser-${VERSION}-linux-x64.AppImage"
rm -f "$OUT"
"$TOOLS_DIR/appimagetool-x86_64.AppImage" --no-appstream --comp zstd --runtime-file "$PATCHED_RUNTIME" "$APPDIR" "$OUT"
echo "AppImage: $OUT"
ls -lh "$OUT"
