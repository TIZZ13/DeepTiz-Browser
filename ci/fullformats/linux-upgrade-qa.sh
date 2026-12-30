#!/usr/bin/env bash
# Real native tar updater flow on disposable Ubuntu runner, loopback metadata.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(realpath -e "${1:?candidate work}")"
[[ "${GITHUB_ACTIONS:-}" == true && "${RUNNER_OS:-}" == Linux && -n "${RUNNER_TEMP:-}" ]]
TMP="$WORK/native-upgrade-qa";mkdir -p "$TMP/old" "$TMP/new"
old="$TMP/DeepTiz-Browser-1.2.11-linux-x64.tar.gz";new="$WORK/out/DeepTiz-Browser-1.2.12-linux-x64.tar.gz"
curl -fsSL --retry 2 --max-time 120 'https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.11/DeepTiz-Browser-1.2.11-linux-x64.tar.gz' -o "$old"
printf '%s  %s\n' 0973ffb07f1318224a8144a181a9b572117fb294f40663c1b1c2512e5c2e6d0c "$old"|sha256sum -c -
tar -xzf "$old" -C "$TMP/old";tar -xzf "$new" -C "$TMP/new"
Xvfb :99 -screen 0 1280x900x24 -nolisten tcp -ac >"$TMP/xvfb.log" 2>&1 & xp=$!;trap 'kill "$xp" 2>/dev/null || true' EXIT
for i in {1..100};do [[ -S /tmp/.X11-unix/X99 ]]&&break;sleep .1;done
env DISPLAY=:99 QT_QUICK_BACKEND=software LIBGL_ALWAYS_SOFTWARE=1 LD_LIBRARY_PATH="$WORK/qt/lib:$WORK/kde/lib:$WORK/kde/lib/x86_64-linux-gnu" QT_PLUGIN_PATH="$WORK/qt/plugins" QT_QPA_PLATFORM_PLUGIN_PATH="$WORK/qt/plugins/platforms" QTWEBENGINEPROCESS_PATH="$WORK/qt/libexec/QtWebEngineProcess" QTWEBENGINE_RESOURCES_PATH="$WORK/qt/resources" QML_IMPORT_PATH="$WORK/qt/qml" node "$HERE/linux-upgrade-qa.mjs" "$TMP" "$TMP/old/usr/bin/deeptiz-browser" "$TMP/new/usr/bin/deeptiz-browser" "$new" "$WORK/evidence/NATIVE-1.2.11-TO-1.2.12-UPGRADE.json"
