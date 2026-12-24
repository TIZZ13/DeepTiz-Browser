#!/usr/bin/env bash
# Build Linux release artifacts for DeepTiz Browser: .tar.gz and .deb.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
VERSION="$(sed -n 's/^project(DeepTizBrowser VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -1)"
VERSION="${VERSION:-1.2.10}"
ARCH="amd64"
case "$DIST_DIR" in /*) ;; *) DIST_DIR="$ROOT/$DIST_DIR" ;; esac
case "$BUILD_DIR" in /*) ;; *) BUILD_DIR="$ROOT/$BUILD_DIR" ;; esac

mkdir -p "$DIST_DIR"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
DESTDIR="$TMP/root" cmake --install "$BUILD_DIR" --prefix /usr --strip >/dev/null

# Portable tar.gz preserving the /usr layout
tar -C "$TMP/root" -czf "$DIST_DIR/DeepTiz-Browser-${VERSION}-linux-x64.tar.gz" .

# Debian package
DEB="$TMP/deb"
mkdir -p "$DEB/DEBIAN"
cp -a "$TMP/root/." "$DEB/"
SIZE="$(du -sk "$DEB/usr" | awk '{print $1}')"
cat > "$DEB/DEBIAN/control" <<CONTROL
Package: deeptiz-browser
Version: ${VERSION}
Section: web
Priority: optional
Architecture: ${ARCH}
Installed-Size: ${SIZE}
Maintainer: TIZZ13 <https://github.com/TIZZ13>
Homepage: https://github.com/TIZZ13/DeepTiz-Browser
Depends: libc6, libqt6core6, libqt6gui6, libqt6widgets6, libqt6network6, libqt6svg6, libqt6webenginecore6, libqt6webenginewidgets6, libqt6webchannel6, libqt6concurrent6, libqt6sql6
Recommends: fonts-inter, xdg-utils
Description: DeepTiz Browser - private Chromium-based web browser
 DeepTiz Browser is a privacy-focused web browser built on Qt 6 WebEngine
 with a calm matte glass interface, live wallpapers, widgets, command
 palette, split view, Firefox-style bookmarks/downloads and zero telemetry.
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
