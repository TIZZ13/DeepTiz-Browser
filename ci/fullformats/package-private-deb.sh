#!/usr/bin/env bash
# Package-only private, unpacked runtime DEB; preserves existing 2507244e updater routing (/opt is system install, no APPIMAGE env).
set -euo pipefail
export LC_ALL=C
SRC="$(realpath -e "${1:?exact source}")"; APPDIR="$(realpath -e "${2:?extracted verified AppImage}")"; OUT="$(realpath -e "${3:?output directory}")"
VERSION=1.2.12
TMP=$(mktemp -d); trap 'rm -rf -- "$TMP"' EXIT
D="$TMP/deb"; mkdir -p "$D/DEBIAN" "$D/opt/deeptiz-browser" "$D/usr/bin"
cp -a "$APPDIR/usr" "$D/opt/deeptiz-browser/usr"
P="$D/opt/deeptiz-browser/usr"
[[ -x "$P/bin/deeptiz-browser" && -x "$P/libexec/QtWebEngineProcess" && -f "$P/lib/libQt6WebEngineCore.so.6" ]]
# A qt.conf beside the actual executable in private /opt only. No global /usr/bin/qt.conf or LD_LIBRARY_PATH changes.
cat > "$P/bin/qt.conf" <<'CONF'
[Paths]
Prefix=..
Libraries=lib
LibraryExecutables=libexec
Plugins=plugins
Qml2Imports=qml
QmlImports=qml
Translations=translations
Data=.
CONF
# The actual symlink target is the ELF, not a wrapper. The unchanged historical
# UpdateManager considers its canonical /opt path a system install and launches
# this executable directly after dpkg. Require private relative RPATH / helpers.
patchelf --set-rpath '$ORIGIN/../lib' "$P/bin/deeptiz-browser"
patchelf --set-rpath '$ORIGIN/../lib' "$P/libexec/QtWebEngineProcess"
ln -s /opt/deeptiz-browser/usr/bin/deeptiz-browser "$D/usr/bin/deeptiz-browser"
# Copy desktop integration only to normal system locations; no defaults changed.
install -D -m 644 "$SRC/assets/deeptiz-browser.desktop" "$D/usr/share/applications/deeptiz-browser.desktop"
sed -i 's|^Exec=.*$|Exec=/usr/bin/deeptiz-browser %U|' "$D/usr/share/applications/deeptiz-browser.desktop"
install -D -m 644 "$SRC/assets/logo-256.png" "$D/usr/share/icons/hicolor/256x256/apps/deeptiz-browser.png"
install -D -m 644 "$SRC/assets/logo-512.png" "$D/usr/share/icons/hicolor/512x512/apps/deeptiz-browser.png"
install -D -m 644 "$SRC/assets/deeptiz-browser.metainfo.xml" "$D/usr/share/metainfo/deeptiz-browser.metainfo.xml"
mkdir -p "$D/usr/share/doc/deeptiz-browser"
# Keep a single private copy of complete legal docs, with system doc symlinks.
# dpkg owns both links and targets; no unrelated files touched.
for f in "$P/share/doc/deeptiz-browser/"*; do ln -s "/opt/deeptiz-browser/usr/share/doc/deeptiz-browser/${f##*/}" "$D/usr/share/doc/deeptiz-browser/${f##*/}"; done
# Enforce GLIBC floor across every ELF payload, not only app executable.
GLIBC_MIN="$(while IFS= read -r -d '' f;do if [[ "$(head -c4 "$f"|od -An -tx1|tr -d ' \n')" == 7f454c46 ]];then readelf --version-info "$f" | sed -n '/Version needs section/,$s/.*Name: GLIBC_\([0-9][0-9.]*\) .*/\1/p';fi;done < <(find "$P" -type f -print0) |sort -V|tail -1)"
[[ "$GLIBC_MIN" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]]
[[ "$(printf '%s\n' 2.39 "$GLIBC_MIN"|sort -V|tail -1)" == 2.39 ]] || { echo "GLIBC floor $GLIBC_MIN is incompatible with Ubuntu 24.04" >&2; exit 1; }
# No system Qt dependencies: this exact approved current runtime is private.
SIZE=$(du -sk "$D/usr" "$D/opt"|awk '{n+=$1}END{print n}')
cat > "$D/DEBIAN/control" <<CONTROL
Package: deeptiz-browser
Version: ${VERSION}
Section: web
Priority: optional
Architecture: amd64
Installed-Size: ${SIZE}
Maintainer: TIZZ13 <https://github.com/TIZZ13>
Homepage: https://github.com/TIZZ13/DeepTiz-Browser
Depends: libc6 (>= ${GLIBC_MIN}), libstdc++6 (>= 11), libgcc-s1, libegl1, libgl1, libglx0, libopengl0, libx11-6, libx11-xcb1, libasound2t64 | libasound2, libcom-err2, libexpat1, libfontconfig1, libfreetype6, libgbm1, libgmp10, libgpg-error0, libwayland-client0, libwayland-egl1, libxcb-dri3-0, libxcb1, zlib1g, libxkbcommon0, libnss3, libsqlite3-0, libdrm2, xdg-utils, ca-certificates, libsecret-1-0, libdbus-1-3
Recommends: pkexec, desktop-file-utils, hicolor-icon-theme, fonts-inter
Description: DeepTiz Browser - native private Chromium-based browser
 Private current Qt WebEngine runtime under /opt, standard package-owned
 executable and desktop entry. No system Qt replacement or other apps touched.
 Official Qt SDK media/connection capabilities depend on its build options;
 this candidate must pass compatibility and valid distribution review.
CONTROL
command -v desktop-file-validate >/dev/null && desktop-file-validate "$D/usr/share/applications/deeptiz-browser.desktop"
# Ensure direct real executable finds private runtime without inherited SDK env.
env -u LD_LIBRARY_PATH -u QT_PLUGIN_PATH -u QT_QPA_PLATFORM_PLUGIN_PATH -u QTWEBENGINEPROCESS_PATH -u APPIMAGE ldd "$P/bin/deeptiz-browser" |tee "$TMP/direct-ldd.txt"
! grep -q 'not found' "$TMP/direct-ldd.txt"
qt_core="$(awk '/libQt6WebEngineCore.so.6[[:space:]]*=>/{print $3; exit}' "$TMP/direct-ldd.txt")"
[[ -n "$qt_core" && "$(realpath -e "$qt_core")" == "$P/lib/"* ]]
dpkg-deb -Zxz -z6 --build --root-owner-group "$D" "$OUT/DeepTiz-Browser-${VERSION}-linux-amd64.deb"
dpkg-deb -I "$OUT/DeepTiz-Browser-${VERSION}-linux-amd64.deb"
sha256sum "$OUT/DeepTiz-Browser-${VERSION}-linux-amd64.deb"
