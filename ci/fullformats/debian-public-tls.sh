#!/usr/bin/env bash
# Separate ordinary-user QA inside the disposable clean Debian root. No profile
# from the earlier offline fixture is reused. Real public HTTPS has been authorized.
set -euo pipefail
[[ "$(id -u)" = 1000 ]];test -w /tmp;mkdir -p "$HOME/evidence"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
run_case(){
 local name="$1";shift
 local h="$HOME/$name";mkdir -p "$h/.config/deeptiz-browser" "$h/.local/share" "$h/.cache" "$h/run";chmod 700 "$h/run"
 printf '{"language":"en","onboardingDone":true,"setupDone":true,"autoUpdate":false,"filterLists":false}\n' > "$h/.config/deeptiz-browser/settings.json"
 local p='' xp='' rc=0
 Xvfb :99 -screen 0 1280x900x24 -nolisten tcp -ac >"$HOME/evidence/$name-xvfb.log" 2>&1 & xp=$!
 for i in {1..100};do [[ -S /tmp/.X11-unix/X99 ]]&&break;sleep .1;done
 env -u QTWEBENGINE_DISABLE_SANDBOX -u QTWEBENGINE_CHROMIUM_FLAGS -u LD_LIBRARY_PATH HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" XDG_CACHE_HOME="$h/.cache" XDG_RUNTIME_DIR="$h/run" DISPLAY=:99 QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software LIBGL_ALWAYS_SOFTWARE=1 QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:9321 "$@" deeptiz://newtab >"$HOME/evidence/$name-app.log" 2>&1 & p=$!
 bash "$HERE/https-gate.sh" "$HOME/evidence/$name-https.json" >"$HOME/evidence/$name-https.log" 2>&1 || rc=$?
 cat "$HOME/evidence/$name-https.log"
 kill "$p" 2>/dev/null || true;wait "$p" 2>/dev/null || true
 kill "$xp" 2>/dev/null || true;wait "$xp" 2>/dev/null || true
 return "$rc"
}
status=0
run_case deb-public /usr/bin/deeptiz-browser || status=1
run_case appimage-public-fallback /qa-packages/DeepTiz-Browser-1.2.12-linux-x64.AppImage || status=1
exit "$status"
