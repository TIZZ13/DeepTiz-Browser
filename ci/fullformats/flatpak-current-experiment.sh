#!/bin/bash
# Evidence-only experiment: private current Qt WebEngine AppDir, not older
# Flathub BaseApp 6.11 WebEngine. Never disable Chromium's sandbox.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; SRC="$(realpath -e "$1")"; INPUT="$(realpath -e "$2")"; WORK="$(realpath -m "$3")"; mkdir -p "$WORK/out" "$WORK/evidence"
ID=io.github.tizz13.DeepTizBrowser; mkdir -p "$WORK/input"; tar --zstd -xf "$INPUT" -C "$WORK/input"
# Use official supported KDE Platform (no BaseApp); current WebEngine 6.140.1 comes from the pinned input.
flatpak remote-add --if-not-exists --user flathub https://flathub.org/repo/flathub.flatpakrepo
flatpak install --user --noninteractive -y flathub org.kde.Platform//6.11 org.kde.Sdk//6.11
flatpak build-init --arch=x86_64 --type=app "$WORK/build" "$ID" org.kde.Sdk org.kde.Platform 6.11
mkdir -p "$WORK/build/files/opt/deeptiz-browser" "$WORK/build/files/bin"; cp -a "$WORK/input/usr" "$WORK/build/files/opt/deeptiz-browser/usr"
P="$WORK/build/files/opt/deeptiz-browser/usr"; test -x "$P/bin/deeptiz-browser"; test -x "$P/libexec/QtWebEngineProcess"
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
patchelf --set-rpath '$ORIGIN/../lib' "$P/bin/deeptiz-browser";patchelf --set-rpath '$ORIGIN/../lib' "$P/libexec/QtWebEngineProcess"
ln -s ../opt/deeptiz-browser/usr/bin/deeptiz-browser "$WORK/build/files/bin/deeptiz-browser"
install -D -m644 "$SRC/packaging/flatpak/$ID.desktop" "$WORK/build/files/share/applications/$ID.desktop"
install -D -m644 "$SRC/packaging/flatpak/$ID.metainfo.xml" "$WORK/build/files/share/metainfo/$ID.metainfo.xml"
for size in 256 512;do install -D -m644 "$SRC/assets/logo-$size.png" "$WORK/build/files/share/icons/hicolor/${size}x${size}/apps/$ID.png";done
flatpak build-finish --command=deeptiz-browser --share=network --share=ipc --socket=wayland --socket=fallback-x11 --device=dri --socket=pulseaudio --filesystem=xdg-download --talk-name=org.freedesktop.Notifications --talk-name=org.kde.StatusNotifierWatcher --talk-name=org.freedesktop.ScreenSaver --env=QTWEBENGINEPROCESS_PATH=/app/opt/deeptiz-browser/usr/libexec/QtWebEngineProcess --env=QTWEBENGINE_RESOURCES_PATH=/app/opt/deeptiz-browser/usr/resources "$WORK/build"
flatpak build-export "$WORK/repo" "$WORK/build" stable
flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo "$WORK/repo" "$WORK/out/DeepTiz-Browser-1.2.12-linux-x64.flatpak" "$ID" stable
flatpak install --user --noninteractive -y --bundle "$WORK/out/DeepTiz-Browser-1.2.12-linux-x64.flatpak"
flatpak info --user "$ID" > "$WORK/evidence/flatpak-info.log"
# Test runtime in the normal Flatpak sandbox. No --no-sandbox, QTWEBENGINE_DISABLE_SANDBOX or devel permission.
flatpak run --command=sh "$ID" -c 'ldd /app/opt/deeptiz-browser/usr/bin/deeptiz-browser |grep Qt6WebEngineCore' |tee "$WORK/evidence/flatpak-runtime.log"
mkdir -p "$WORK/run";chmod 700 "$WORK/run"; Xvfb :99 -screen 0 1280x900x24 -nolisten tcp -ac > "$WORK/evidence/xvfb.log" 2>&1 & xp=$!; trap 'kill "$xp" 2>/dev/null || true; flatpak kill "$ID" 2>/dev/null || true' EXIT
for i in {1..100};do [[ -S /tmp/.X11-unix/X99 ]]&&break;sleep .1;done
# Standard runner may deny nested Chromium sandbox or Flatpak user namespaces.
# If so, fail honestly; never retry with sandbox restrictions disabled.
env -u QTWEBENGINE_DISABLE_SANDBOX DISPLAY=:99 flatpak run --env=QT_QPA_PLATFORM=xcb --env=QT_QUICK_BACKEND=software --env=LIBGL_ALWAYS_SOFTWARE=1 --env=QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:9321 "$ID" >"$WORK/evidence/flatpak-app.log" 2>&1 & p=$!
node "$HERE/smoke-browser.mjs" "$WORK/evidence/flatpak-welcome.png" |tee "$WORK/evidence/flatpak-smoke.log"
bash "$HERE/https-gate.sh" "$WORK/evidence/flatpak-https.json" |tee "$WORK/evidence/flatpak-https.log"
flatpak kill "$ID" || true; wait "$p" || true
flatpak uninstall --user --noninteractive -y "$ID" >/dev/null
sha256sum "$WORK/out/DeepTiz-Browser-1.2.12-linux-x64.flatpak" > "$WORK/evidence/flatpak.sha256"
