#!/usr/bin/env bash
# Artifact-only candidate build. Application source must be exact release commit.
# This script is intended for a disposable Ubuntu 24.04 GitHub-hosted runner.
# Never publish these candidates automatically: runtime/codec/licensing QA gates remain.
set -euo pipefail
export LC_ALL=C
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="$(realpath -e "${1:?exact source checkout}")"
WORK="$(realpath -m "${2:?separate candidate scratch}")"
mkdir -p "$WORK" "$WORK/out" "$WORK/evidence" "$WORK/qt" "$WORK/kde" "$WORK/tools"
COMMIT=d31cfa9f8796e4c3673dd49710a78b450eb44c63
TREE=eac29dcd77b101bb62d8e0e8799f06f2d6862c3c
[[ "$(git -C "$SRC" rev-parse HEAD)" == "$COMMIT" && "$(git -C "$SRC" rev-parse HEAD^{tree})" == "$TREE" ]] || { echo 'Unexpected source commit/tree'; exit 2; }
# Use a private exact source copy; no application source change, no git push.
cp -a "$SRC/." "$WORK/source"; SRC="$WORK/source"
rm -rf -- "$SRC/.git"
export QT_ROOT_DIR="$WORK/qt" KDEP="$WORK/kde"
# Pin official Qt archives by SHA-256, not moving release filenames or SHA-1 alone.
python3 "$HERE/install-qt-linux-pinned.py" "$HERE/qt-linux-archives.json" "$QT_ROOT_DIR" "$WORK/evidence/qt-verified.json"
printf '[Paths]\nPrefix=..\n' > "$QT_ROOT_DIR/bin/qt.conf"
export PATH="$QT_ROOT_DIR/bin:$QT_ROOT_DIR/libexec:$PATH"
export LD_LIBRARY_PATH="$QT_ROOT_DIR/lib:$KDEP/lib:$KDEP/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export PKG_CONFIG_PATH="$KDEP/share/pkgconfig:$KDEP/lib/pkgconfig:$KDEP/lib/x86_64-linux-gnu/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
"$QT_ROOT_DIR/bin/qmake" -query QT_VERSION | grep -Fx 6.12.1
# Upstream SDK deliberately lacks H264/AAC, PipeWire over GIO and Kerberos.
# Keep actual config evidence and reject unknown source/runtime versions.
find "$QT_ROOT_DIR" -iname '*webengine*summary*' -o -name 'config.summary' > "$WORK/evidence/qt-config-files.txt"
find "$QT_ROOT_DIR" -type f -name 'config.summary' -print0 | xargs -0r grep -HiE 'Proprietary Codecs|WebRTC|PipeWire over GIO|Kerberos Authentication' > "$WORK/evidence/qtwebengine-config.txt" || true
# Build both KDE visual-backends against this exact current Qt; no optional omission.
mkdir -p "$WORK/kde-src"; cd "$WORK/kde-src"
fetch(){ local filename="$1" url="$2" hash="$3"; curl -fsSL --retry 3 --max-time 180 "$url" -o "$filename"; printf '%s  %s\n' "$hash" "$filename"|sha256sum -c -; tar -xJf "$filename"; }
fetch extra-cmake-modules-6.33.0.tar.xz 'https://download.kde.org/stable/frameworks/6.33/extra-cmake-modules-6.33.0.tar.xz' fac715dbed88a9faa8ca0c43d7c2fc83d748707a5038178c472ed469cef6fd12
fetch kwindowsystem-6.33.0.tar.xz 'https://download.kde.org/stable/frameworks/6.33/kwindowsystem-6.33.0.tar.xz' 1ca3494a26ef7dd0a77e71739bd08393b526c750749373ef2bfaaea24e0a4946
fetch wayland-protocols-1.46.tar.xz 'https://gitlab.freedesktop.org/wayland/wayland-protocols/-/releases/1.46/downloads/wayland-protocols-1.46.tar.xz' fd0de056a895fa48bd1aa5f0b8dfeed454101b88bc7e1c61a953422eb71db167
fetch plasma-wayland-protocols-1.23.0.tar.xz 'https://download.kde.org/stable/plasma-wayland-protocols/plasma-wayland-protocols-1.23.0.tar.xz' 16c5ad917bde2ed795942dacba76654819ddc6a1566842325ef34e0b553ef138
cmake --version
cmake -S extra-cmake-modules-6.33.0 -B ecm-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$KDEP" -DBUILD_TESTING=OFF
cmake --build ecm-build --parallel 2; cmake --install ecm-build
meson setup wayland-build wayland-protocols-1.46 --prefix="$KDEP" -Dtests=false
meson compile -C wayland-build -j2; meson install -C wayland-build
cmake -S plasma-wayland-protocols-1.23.0 -B plasma-build -G Ninja -DCMAKE_INSTALL_PREFIX="$KDEP" -DCMAKE_PREFIX_PATH="$KDEP;$QT_ROOT_DIR" -DBUILD_TESTING=OFF
cmake --build plasma-build --parallel 2; cmake --install plasma-build
cmake -S kwindowsystem-6.33.0 -B kws-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$KDEP" -DCMAKE_PREFIX_PATH="$KDEP;$QT_ROOT_DIR" -DBUILD_TESTING=OFF -DKWINDOWSYSTEM_X11=ON -DKWINDOWSYSTEM_WAYLAND=ON -DKWINDOWSYSTEM_QML=ON
cmake --build kws-build --parallel 2; cmake --install kws-build
DEEPTIZ_KF6_PLUGIN_DIR="$(dirname "$(find "$KDEP" -type f -name KF6WindowSystemKWaylandPlugin.so -print -quit)")"
[[ -f "$DEEPTIZ_KF6_PLUGIN_DIR/KF6WindowSystemKWaylandPlugin.so" && -f "$DEEPTIZ_KF6_PLUGIN_DIR/KF6WindowSystemX11Plugin.so" ]]
export DEEPTIZ_KF6_PLUGIN_DIR DEEPTIZ_KF6_QML_DIR="$(find "$KDEP" -type d -path '*/org/kde/kwindowsystem' -print -quit)" DEEPTIZ_KF6_LOCALE_DIR="$KDEP/share/locale"
[[ -d "$DEEPTIZ_KF6_QML_DIR" ]]
# Build actual exact app source; no updater changes. Generic baseline CPU mode.
cmake -S "$SRC" -B "$WORK/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDEEPTIZ_BUILD_TESTS=ON -DDEEPTIZ_NATIVE_OPTIMIZATIONS=OFF -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_C_FLAGS='-march=x86-64 -mtune=generic' -DCMAKE_CXX_FLAGS='-march=x86-64 -mtune=generic' -DCMAKE_PREFIX_PATH="$KDEP;$QT_ROOT_DIR"
cmake --build "$WORK/build" --parallel 2
readelf -n "$WORK/build/deeptiz-browser" | tee "$WORK/evidence/elf-notes.txt"
! grep -Eq 'x86 ISA (needed|used):.*x86-64-v[234]' "$WORK/evidence/elf-notes.txt"
readelf -d "$WORK/build/deeptiz-browser" | grep 'libKF6WindowSystem.so.6'
sha256sum "$WORK/build/deeptiz-browser" > "$WORK/evidence/app.sha256"
mkdir -p "$WORK/unit-home/run"; chmod 700 "$WORK/unit-home/run"
HOME="$WORK/unit-home" XDG_CONFIG_HOME="$WORK/unit-home/config" XDG_DATA_HOME="$WORK/unit-home/data" XDG_CACHE_HOME="$WORK/unit-home/cache" XDG_RUNTIME_DIR="$WORK/unit-home/run" QT_QPA_PLATFORM=offscreen ctest --test-dir "$WORK/build" --output-on-failure |tee "$WORK/evidence/ctest.log"
# Rebuild exact previously verified FUSE-first AppImage runtime from checked source.
# The public native-preview tree intentionally omits its compiled static runtime.
cp -a "$SRC/packaging/linux/runtime" "$WORK/runtime-rebuild"
(cd "$WORK/runtime-rebuild"; awk '$2!="runtime-x86_64"' SHA256SUMS > SHA256SUMS.sources; sha256sum --check SHA256SUMS.sources; mv SHA256SUMS.sources SHA256SUMS; bash rebuild-runtime.sh --check-source)
# On an ephemeral Actions runner only. No global userns/AppArmor changes; root
# bwrap maps into the disposable Alpine bootstrapped root, not the host desktop.
sudo -n bash "$WORK/runtime-rebuild/rebuild-runtime.sh" "$WORK/runtime-x86_64" |tee "$WORK/evidence/runtime-build.log"
sudo -n chown "$(id -u):$(id -g)" "$WORK/runtime-x86_64"
printf '%s  %s\n' c6c04f79d17e3b1b20b5fa5ecf90c63b461ba09b67a3ddaee397368cf1dc922f "$WORK/runtime-x86_64" |sha256sum -c -
install -m 755 "$WORK/runtime-x86_64" "$SRC/packaging/linux/runtime/runtime-x86_64"
# Pin official deployment tools by SHA from upstream GitHub assets.
fetch_tool(){ local filename="$1" url="$2" hash="$3"; curl -fsSL --retry 3 --max-time 120 "$url" -o "$WORK/tools/$filename"; printf '%s  %s\n' "$hash" "$WORK/tools/$filename"|sha256sum -c -; chmod 755 "$WORK/tools/$filename"; }
fetch_tool linuxdeploy-x86_64.AppImage 'https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage' 36afdc02a991409fc418c110ecc23b1d0e89b792b437551d64a165c585efb0a1
fetch_tool linuxdeploy-plugin-qt-x86_64.AppImage 'https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage' cfc1055b2b9dbc08412b579f20990b7b41a17b61beaa5847dc9477c96c9e9617
fetch_tool appimagetool-x86_64.AppImage 'https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage' e8c1169c4af66c3184d7ee110713d4be04befe671fa358e2c1591ee840553b03
# Package candidate overlay only: include complete reviewed app notices and a
# dependency inventory/source trace. Do not change src/* or resources/*.
python3 "$HERE/build-runtime-notice-assets.py" "$WORK" |tee "$WORK/evidence/runtime-notice-assets.log"
export DEEPTIZ_EXPECTED_SOURCE_INVENTORY="$HERE/expected-linux-runtime-source-inventory.json"
export DEEPTIZ_CANDIDATE_NOTICE_SCRIPT="$HERE/collect-runtime-notices.py" DEEPTIZ_CANDIDATE_WORK="$WORK" DEEPTIZ_CANDIDATE_SRC="$SRC"
python3 - "$SRC/packaging/linux/appimage.sh" <<'PY'
import pathlib,sys
p=pathlib.Path(sys.argv[1]);s=p.read_text();line='PATCHED_RUNTIME="$RUNTIME_FILE"';assert s.count(line)==1
s=s.replace(line, 'python3 "$DEEPTIZ_CANDIDATE_NOTICE_SCRIPT" "$APPDIR" "$DEEPTIZ_CANDIDATE_WORK" "$DEEPTIZ_CANDIDATE_SRC"\n'+line)
s=s.replace('FONT_LICENSES.md AI_DISCLOSURE.md CHANGELOG.md','FONT_LICENSES.md AI_DISCLOSURE.md CHANGELOG.md CRT-LICENSES.txt CRT-PROVENANCE.md');p.write_text(s)
PY
BUILD_DIR="$WORK/build" DIST_DIR="$WORK/out" APPIMAGE_TOOLS_DIR="$WORK/tools" QMAKE="$QT_ROOT_DIR/bin/qmake" bash "$SRC/packaging/linux/appimage.sh" |tee "$WORK/evidence/appimage-build.log"
IMAGE="$WORK/out/DeepTiz-Browser-1.2.12-linux-x64.AppImage"
mkdir -p "$WORK/extracted"; (cd "$WORK/extracted"; "$IMAGE" --appimage-extract >/dev/null)
APPDIR="$WORK/extracted/squashfs-root"
test -x "$APPDIR/usr/bin/deeptiz-browser"; test -f "$APPDIR/usr/lib/libQt6WebEngineCore.so.6"
# Upstream --appimage-extract creates directories mode 0700 regardless of
# SquashFS directory modes; a root-owned DEB must permit ordinary users to
# traverse them. Restore public payload directory access, preserve ELF bytes
# and each file's executable flag, reject privileged/special/escaping entries.
python3 - "$APPDIR/usr" <<'PYMODE'
import pathlib,stat,sys
root=pathlib.Path(sys.argv[1]).resolve(strict=True)
for p in [root,*root.rglob('*')]:
 st=p.lstat();mode=st.st_mode
 if p.is_symlink():
  if p.readlink().is_absolute(): raise SystemExit(f'Nonrelocatable absolute payload symlink: {p}')
  try: target=p.resolve(strict=True)
  except (RuntimeError,FileNotFoundError) as e: raise SystemExit(f'Broken/cyclic payload symlink: {p}: {e}')
  if not target.is_relative_to(root): raise SystemExit(f'Escaping payload symlink: {p}')
 elif stat.S_ISDIR(mode): p.chmod(0o755)
 elif stat.S_ISREG(mode):
  if mode & 0o6000: raise SystemExit(f'Privileged payload file: {p}')
  p.chmod((stat.S_IMODE(mode)|0o444)&~0o022)
 else: raise SystemExit(f'Special payload entry: {p}')
print('Private runtime payload public read/traverse permission and symlink checks PASS')
PYMODE
# Direct-executable, private unpacked DEB variant avoids APPIMAGE env and uses
# existing d31cfa9f /opt system-install routing, without changing updater source.
bash "$HERE/package-private-deb.sh" "$SRC" "$APPDIR" "$WORK/out" |tee "$WORK/evidence/deb-build.log"
# Native tar remains system-runtime archive (prefer previously tested exact
# native public tar renamed byte-identically; do not bundle runtime in tar when
# existing updater only swaps its executable). Source native format candidate:
mkdir -p "$WORK/native-tar-root"; DESTDIR="$WORK/native-tar-root" cmake --install "$WORK/build" --prefix /usr >/dev/null
tar -C "$WORK/native-tar-root" -czf "$WORK/out/DeepTiz-Browser-1.2.12-linux-x64.tar.gz" usr
# AppDir payload for a separately isolated Flatpak test; no older WebEngine.
# Do not identify it as a valid Flatpak until actual nested sandbox passes.
mkdir -p "$WORK/flatpak-input"; tar -C "$APPDIR" -cf - usr | zstd -q -6 -T2 > "$WORK/flatpak-input/appdir-usr.tar.zst"
(cd "$WORK/out"; sha256sum DeepTiz-Browser-1.2.12-linux-* > SHA256SUMS; sha256sum -c SHA256SUMS)
cat > "$WORK/out/CANDIDATE-NOT-RELEASE.txt" <<'TXT'
Artifact candidate ONLY. Source application commit d31cfa9f. Exact official Qt SDK does not have H.264/AAC, PipeWire over GIO, Kerberos (confirmed official configure summary and earlier actual media test). Do not publish as full parity. Runtime redistribution notices, actual direct AppImage/FUSE/fallback, Debian/Ubuntu apt+launch and codec/sandbox tests must pass separately. Existing updater source is unchanged. Current format/compatibility decisions require maintainer approval; do not set Latest.
TXT
ls -lh "$WORK/out"
