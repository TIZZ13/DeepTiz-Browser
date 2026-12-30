#!/usr/bin/env bash
# Build Linux release artifacts for DeepTiz Browser: .tar.gz and .deb.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
VERSION="$(sed -n 's/^project(DeepTizBrowser VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -1)"
VERSION="${VERSION:-1.2.11}"
ARCH="amd64"
case "$DIST_DIR" in /*) ;; *) DIST_DIR="$ROOT/$DIST_DIR" ;; esac
case "$BUILD_DIR" in /*) ;; *) BUILD_DIR="$ROOT/$BUILD_DIR" ;; esac

mkdir -p "$DIST_DIR"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
DESTDIR="$TMP/root" cmake --install "$BUILD_DIR" --prefix /usr >/dev/null

# Portable tar.gz preserving the /usr layout
tar -C "$TMP/root" -czf "$DIST_DIR/DeepTiz-Browser-${VERSION}-linux-x64.tar.gz" .

# Debian package
DEB="$TMP/deb"
mkdir -p "$DEB/DEBIAN"
cp -a "$TMP/root/." "$DEB/"
SIZE="$(du -sk "$DEB/usr" | awk '{print $1}')"
# Native package relies on the distro's Qt/WebEngine runtime. Make incompatible
# APT resolution fail clearly rather than install and then fail with Qt_6.xx.
EXE="$DEB/usr/bin/deeptiz-browser"
ELF_VERSIONS="$(LC_ALL=C readelf --version-info "$EXE")"
GLIBC_MIN="$(printf '%s\n' "$ELF_VERSIONS" | sed -n 's/.*Name: GLIBC_\([0-9][0-9.]*\) .*/\1/p' | sort -V | tail -1)"
QT_ELF_MIN="$(printf '%s\n' "$ELF_VERSIONS" | sed -n 's/.*Name: Qt_\(6\.[0-9][0-9.]*\) .*/\1/p' | sort -V | tail -1)"
QT_PROJECT_MIN=6.12
if [[ -r "$ROOT/.github/qt-version" ]]; then
    QT_PIN="$(tr -d '[:space:]' < "$ROOT/.github/qt-version")"
    if [[ "$QT_PIN" =~ ^6\.[0-9]+(\.[0-9]+)?$ ]]; then QT_PROJECT_MIN="$QT_PIN"; fi
fi
QT_MIN="$(printf '%s\n' "$QT_PROJECT_MIN" "$QT_ELF_MIN" | sed '/^$/d' | sort -V | tail -1)"
if [[ ! "$GLIBC_MIN" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || [[ ! "$QT_MIN" =~ ^6\.[0-9]+(\.[0-9]+)?$ ]]; then
    echo "Unable to determine required native ELF dependency versions; refusing an ambiguous DEB." >&2
    exit 1
fi
DEPS=("libc6 (>= $GLIBC_MIN)" libstdc++6 libgcc-s1 libsecret-1-0)
# Debian/Ubuntu package naming varies across the time64 change; list both
# alternatives with the same minimum version instead of accepting an old Qt.
for module in core gui widgets network svg webenginecore webenginewidgets webchannel concurrent sql qml positioning printsupport quick opengl quickwidgets; do
    DEPS+=("libqt6${module}6t64 (>= $QT_MIN) | libqt6${module}6 (>= $QT_MIN)")
done
DEPS+=("libqt6sql6-sqlite (>= $QT_MIN)")
ELF_NEEDED="$(LC_ALL=C readelf -d "$EXE")"
if [[ "$ELF_NEEDED" == *libKF6WindowSystem.so.6* ]]; then
    DEPS+=(libkf6windowsystem6)
fi
DEPENDS="${DEPS[0]}"
for dep in "${DEPS[@]:1}"; do DEPENDS+=", $dep"; done
cat > "$DEB/DEBIAN/control" <<CONTROL
Package: deeptiz-browser
Version: ${VERSION}
Section: web
Priority: optional
Architecture: ${ARCH}
Installed-Size: ${SIZE}
Maintainer: TIZZ13 <https://github.com/TIZZ13>
Homepage: https://github.com/TIZZ13/DeepTiz-Browser
Depends: ${DEPENDS}
Recommends: fonts-inter, xdg-utils, qt6-wayland
Description: DeepTiz Browser - private Chromium-based web browser
 DeepTiz Browser is a privacy-focused web browser built on Qt 6 WebEngine
 with a calm matte glass interface, live wallpapers, widgets, command
 palette, split view, Firefox-style bookmarks/downloads and no built-in browser-project analytics service.
CONTROL
DEB_FILE="$DIST_DIR/DeepTiz-Browser-${VERSION}-linux-${ARCH}.deb"
if command -v dpkg-deb >/dev/null 2>&1; then
    dpkg-deb --build --root-owner-group "$DEB" "$DEB_FILE" >/dev/null
else
    # Portable fallback: .deb = ar archive (debian-binary + control.tar.gz + data.tar.gz)
    echo "2.0" > "$TMP/debian-binary"
    tar -czf "$TMP/control.tar.gz" --owner=0 --group=0 -C "$DEB/DEBIAN" .
    tar -czf "$TMP/data.tar.gz" --owner=0 --group=0 -C "$DEB" usr
    rm -f "$DEB_FILE"
    (cd "$TMP" && ar r "$DEB_FILE" debian-binary control.tar.gz data.tar.gz >/dev/null)
fi

echo "Linux packages:"
ls -lh "$DIST_DIR"/DeepTiz-Browser-${VERSION}-linux-*
