#!/bin/bash
# Ephemeral CI runner only; not a host user machine. Do not disable Chromium sandbox.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; WORK="$(realpath -e "$1")"; OUT="$WORK/out"; E="$WORK/evidence"; mkdir -p "$E"
run_case(){ local name="$1";shift; local tmp="$WORK/smoke-$name";mkdir -p "$tmp/home" "$tmp/run";chmod 700 "$tmp/run"; local disp=:99; Xvfb "$disp" -screen 0 1280x900x24 -nolisten tcp -ac > "$tmp/xvfb.log" 2>&1 & local xp=$!; for i in {1..100};do [[ -S /tmp/.X11-unix/X99 ]]&&break;sleep .1;done; local p result=0;
 env -u QTWEBENGINE_DISABLE_SANDBOX -u QTWEBENGINEPROCESS_PATH -u QTWEBENGINE_RESOURCES_PATH -u QT_PLUGIN_PATH -u QT_QPA_PLATFORM_PLUGIN_PATH -u LD_LIBRARY_PATH HOME="$tmp/home" XDG_CONFIG_HOME="$tmp/home/.config" XDG_DATA_HOME="$tmp/home/.local/share" XDG_CACHE_HOME="$tmp/home/.cache" XDG_RUNTIME_DIR="$tmp/run" QT_QPA_PLATFORM=xcb DISPLAY="$disp" QT_QUICK_BACKEND=software LIBGL_ALWAYS_SOFTWARE=1 QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:9321 "$@" >"$tmp/app.log" 2>&1 & p=$!
 node "$HERE/smoke-browser.mjs" "$E/$name-welcome.png" >"$E/$name-smoke.log" 2>&1 || result=$?; cat "$E/$name-smoke.log"; if [[ "$result" == 0 ]];then bash "$HERE/https-gate.sh" "$E/$name-https.json" >"$E/$name-https.log" 2>&1 || result=$?;cat "$E/$name-https.log";fi; cp "$tmp/app.log" "$E/$name-app.log"; if [[ "$result" == 0 ]];then echo 'PASS actual UI startup without sandbox-disabling env';fi
 kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true;kill "$xp" 2>/dev/null || true;wait "$xp" 2>/dev/null || true; return "$result";
}
# This runner may restrict Chromium user namespaces/FUSE. Fail transparently and
# retain logs; actual local isolated Ubuntu/Debian QA follows separately.
status=0
run_case appimage "$OUT/DeepTiz-Browser-1.2.12-linux-x64.AppImage" || status=1
sudo apt-get install -y "$OUT/DeepTiz-Browser-1.2.12-linux-amd64.deb" |tee "$E/apt-install.log" || { echo 'APT clean candidate install failed';exit 2; }
dpkg -V deeptiz-browser |tee "$E/dpkg-verify.log"
run_case deb /usr/bin/deeptiz-browser || status=1
# Direct canonical binary used by the unchanged system updater after install.
run_case deb-direct /opt/deeptiz-browser/usr/bin/deeptiz-browser || status=1
sudo apt-get remove -y deeptiz-browser |tee "$E/apt-remove.log"
# Native tar intentionally uses an external compatible Qt/KF6 runtime, not a
# self-contained payload. Verify actual extraction/launch with the exact SDK
# (does not claim older distro's stock Qt can launch it).
mkdir -p "$WORK/smoke-native-tar-root"; tar -xzf "$OUT/DeepTiz-Browser-1.2.12-linux-x64.tar.gz" -C "$WORK/smoke-native-tar-root"
run_case native-tar env LD_LIBRARY_PATH="$WORK/qt/lib:$WORK/kde/lib:$WORK/kde/lib/x86_64-linux-gnu" QT_PLUGIN_PATH="$WORK/qt/plugins" QT_QPA_PLATFORM_PLUGIN_PATH="$WORK/qt/plugins/platforms" QTWEBENGINEPROCESS_PATH="$WORK/qt/libexec/QtWebEngineProcess" QTWEBENGINE_RESOURCES_PATH="$WORK/qt/resources" QML_IMPORT_PATH="$WORK/qt/qml" "$WORK/smoke-native-tar-root/usr/bin/deeptiz-browser" || status=1
exit "$status"
