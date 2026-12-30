#!/usr/bin/env bash
# Build native Arch/CachyOS release archives from a reviewed generic x86-64 build.
# This intentionally does NOT bundle Qt/Chromium/FFmpeg/codec libraries or inspect
# the builder's installed-package database. It never installs to the host.
set -euo pipefail
export LC_ALL=C
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:?Set BUILD_DIR to the reviewed CMake build directory}"
DIST_DIR="${DIST_DIR:?Set DIST_DIR to a separate destination directory}"
EPOCH="${SOURCE_DATE_EPOCH:?Set SOURCE_DATE_EPOCH to the reviewed source snapshot timestamp}"
[[ "$EPOCH" =~ ^[0-9]+$ ]] || { echo 'Invalid SOURCE_DATE_EPOCH' >&2; exit 1; }
BUILD_DIR="$(realpath -e "$BUILD_DIR")"
mkdir -p "$DIST_DIR"; DIST_DIR="$(realpath -e "$DIST_DIR")"
VERSION="$(sed -n 's/^project(DeepTizBrowser VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -1)"
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo 'Missing project version' >&2; exit 1; }
TAR_NAME="DeepTiz-Browser-${VERSION}-linux-arch-x64.tar.gz"
PKG_NAME="deeptiz-browser-${VERSION}-1-x86_64.pkg.tar.zst"
for name in "$TAR_NAME" "$PKG_NAME"; do
  [[ ! -e "$DIST_DIR/$name" ]] || { echo "Refusing to overwrite $DIST_DIR/$name" >&2; exit 1; }
done
grep -Fxq 'DEEPTIZ_NATIVE_OPTIMIZATIONS:BOOL=OFF' "$BUILD_DIR/CMakeCache.txt" || { echo 'Expected portable generic x86-64 build, not native CPU optimization.' >&2; exit 1; }
[[ -f "$BUILD_DIR/compile_commands.json" ]] || { echo 'Compile with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON' >&2; exit 1; }
python3 - "$BUILD_DIR/compile_commands.json" <<'PY'
import json,shlex,sys
rows=json.load(open(sys.argv[1])); n=0
for row in rows:
    if 'CMakeFiles/deeptiz-browser.dir/' not in row.get('command','') and 'CMakeFiles/deeptiz-browser.dir/' not in row.get('output',''):
        continue
    if not row['file'].endswith(('.cpp','.cc','.cxx','.c')):continue
    args=row.get('arguments') or shlex.split(row['command']); n+=1
    assert '-march=x86-64' in args and '-mtune=generic' in args, ('Non-generic application compiler options',row['file'])
    assert all(not x.startswith('-march=') or x=='-march=x86-64' for x in args), ('Unexpected -march',row['file'])
    assert all(not x.startswith('-mtune=') or x=='-mtune=generic' for x in args), ('Unexpected -mtune',row['file'])
    assert all(not x.startswith('-m') or x in ('-march=x86-64','-mtune=generic','-mno-direct-extern-access') for x in args), ('Unexpected machine/ISA options',row['file'])
assert n>0,'Missing application compilation commands'
print(f'Verified generic compiler flags on {n} application C/C++ translation units')
PY
readelf -h "$BUILD_DIR/deeptiz-browser" | grep -q 'Advanced Micro Devices X86-64' || { echo 'Not an x86-64 build' >&2; exit 1; }
# Generic compiler flags alone are not sufficient: optimized distro startup
# objects can add a stricter ISA requirement to the final executable. Reject,
# never rewrite, such ELF notes. See CRT-PROVENANCE.md for verified starter files.
ELF_NOTES="$(readelf -n "$BUILD_DIR/deeptiz-browser")"
if ! grep -Fxq $'\tx86 ISA needed: x86-64-baseline' <<< "$ELF_NOTES" ||
   ! grep -Fxq $'\tx86 ISA used: x86-64-baseline' <<< "$ELF_NOTES" ||
   grep -Eq 'x86 ISA (needed|used):.*x86-64-v[234]' <<< "$ELF_NOTES"; then
    printf '%s\n' "$ELF_NOTES" >&2
    echo 'ELF does not prove baseline x86-64; refusing public native package.' >&2
    exit 1
fi
echo 'ELF needed/used x86-64-baseline verified.'

# Owned staging only. No pacman --install, sudo, desktop/profile mutation.
TMP="$(mktemp -d "${TMPDIR:-/tmp}/deeptiz-arch-package-XXXXXXXX")"
trap 'rm -rf -- "$TMP"' EXIT
stage="$TMP/stage"; mkdir "$stage"
DESTDIR="$stage" cmake --install "$BUILD_DIR" --prefix /usr >/dev/null
# A distribution archive must contain only the app, desktop metadata, artwork
# and reviewed documentation/notices. Reject all extra binary libraries.
python3 - "$stage" <<'PY'
import pathlib, sys, os
root=pathlib.Path(sys.argv[1]); binary='usr/bin/deeptiz-browser'
allowed_files={binary,'usr/share/applications/deeptiz-browser.desktop','usr/share/metainfo/deeptiz-browser.metainfo.xml','usr/share/icons/hicolor/256x256/apps/deeptiz-browser.png','usr/share/icons/hicolor/512x512/apps/deeptiz-browser.png'}
for p in root.rglob('*'):
    if p.is_symlink(): raise SystemExit('Unexpected symlink in package: '+ str(p.relative_to(root)))
    if p.is_dir():continue
    if not p.is_file():raise SystemExit('Unexpected special file: '+str(p.relative_to(root)))
    q=str(p.relative_to(root)); allowed=q in allowed_files or q.startswith('usr/share/doc/deeptiz-browser/') or q.startswith('usr/share/licenses/deeptiz-browser/')
    if not allowed or q.lower().endswith(('.dll','.so','.exe','.dylib','.ttf','.woff','.woff2')): raise SystemExit('Unexpected payload file: '+q)
    if q!=binary and (p.stat().st_mode & 0o111):raise SystemExit('Unexpected executable: '+q)
assert (root/binary).is_file() and os.access(root/binary,os.X_OK),'Missing application'
for name in ['LICENSE','THIRD_PARTY_NOTICES.md','miniz-LICENSE.txt','CRT-PROVENANCE.md','CRT-LICENSES.txt']:
    assert (root/'usr/share/doc/deeptiz-browser'/name).is_file(),f'Missing required notice {name}'
assert list(root.glob('usr/share/**/FONT_LICENSES.md')), 'Missing reviewed embedded-font attribution file'
print('Payload allowlist OK: one program, reviewed artwork/desktop metadata/legal docs, no bundled runtime')
PY
[[ "$(sha256sum "$stage/usr/bin/deeptiz-browser" | cut -d' ' -f1)" == "$(sha256sum "$BUILD_DIR/deeptiz-browser" | cut -d' ' -f1)" ]] || { echo 'Staged program bytes differ from verified build' >&2; exit 1; }
find "$stage" -exec touch -h -d "@$EPOCH" {} +
# Deterministic archive metadata; no personal builder path or owner name.
( cd "$stage"; tar --sort=name --format=gnu --owner=0 --group=0 --numeric-owner --mtime="@$EPOCH" -cf - usr | gzip -n -9 > "$TMP/$TAR_NAME" )
SIZE="$(find "$stage/usr" -type f -printf '%s\n' | awk '{n+=$1} END{printf "%.0f\n",n}')"
cat > "$stage/.PKGINFO" <<INFO
pkgname = deeptiz-browser
pkgbase = deeptiz-browser
xdata = pkgtype=pkg
pkgver = ${VERSION}-1
pkgdesc = DeepTiz Browser preview (native, system Qt WebEngine)
url = https://github.com/TIZZ13/DeepTiz-Browser
builddate = ${EPOCH}
packager = TIZZ13 (DeepTiz Browser)
size = ${SIZE}
arch = x86_64
license = GPL-3.0-or-later
license = OFL-1.1
license = MIT
license = LGPL-2.1-or-later
depend = glibc>=2.38
depend = gcc-libs
depend = qt6-base>=6.12.1
depend = qt6-webengine>=6.140.1
depend = qt6-svg>=6.12.1
depend = qt6-webchannel>=6.12.1
depend = qt6-declarative>=6.12.1
depend = qt6-positioning>=6.12.1
depend = qt6-wayland>=6.12.1
depend = kwindowsystem>=6.33
depend = libsecret
depend = glib2
depend = libx11
depend = libglvnd
depend = xdg-utils
optdepend = gnome-keyring: provides a Secret Service if no compatible keyring is running
optdepend = xdg-desktop-portal: system desktop integration
INFO
touch -d "@$EPOCH" "$stage/.PKGINFO"
# Native package metadata. Exclude .BUILDINFO on purpose: makepkg's host-wide
# installed-package list would disclose unrelated programs on a personal PC.
# A separate scoped build-provenance record should list compiler and these
# declared runtime dependencies, not all personal software.
(
 cd "$stage"
 find .PKGINFO usr -print0 | sort -z | bsdtar -cnf - --format=mtree --options='!all,use-set,type,uid,gid,mode,time,size,sha256digest' --uid 0 --gid 0 --uname root --gname root --null -T - | gzip -n > .MTREE
 touch -d "@$EPOCH" .MTREE
 tar --sort=name --format=gnu --owner=0 --group=0 --numeric-owner --mtime="@$EPOCH" -cf - .PKGINFO .MTREE usr | zstd -q -19 -T1 -o "$TMP/$PKG_NAME"
)
# Check archives before returning; do not overwrite existing output.
( cd "$stage"; cmp usr/bin/deeptiz-browser <(tar -xzOf "$TMP/$TAR_NAME" usr/bin/deeptiz-browser); cmp usr/bin/deeptiz-browser <(tar --zstd -xOf "$TMP/$PKG_NAME" usr/bin/deeptiz-browser) )
for name in "$TAR_NAME" "$PKG_NAME"; do
    (set -o noclobber; cat "$TMP/$name" > "$DIST_DIR/$name")
done
sha256sum "$DIST_DIR/$TAR_NAME" "$DIST_DIR/$PKG_NAME"
