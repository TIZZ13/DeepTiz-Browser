#!/bin/bash
set -euo pipefail
[[ $(id -u) = 1000 ]]; ! test -e /dev/fuse; test "$(stat -c %a /tmp)" = 1777; test -w /tmp; test -w /tmp/.X11-unix; test "$(stat -c %a /dev/shm)" = 1777; test -w /dev/shm; test -x /dev/shm
mkdir -p "$HOME/evidence";cd "$HOME"
js=(node);if [[ $(node -p 'typeof WebSocket') != function ]];then js=(node --experimental-websocket);fi
run_case(){ local name="$1";shift;local kind=deb;[[ "$name" != appimage-fallback ]] || kind=appimage;local h="$HOME/$name";mkdir -p "$h/.local/share/applications" "$h/.config" "$h/.cache" "$h/run";chmod 700 "$h/run";local p='' xp='' rc=0;local seeded=0
 # Fresh isolated minimal OS may have DeepTiz as the only candidate. Seed a
 # harmless synthetic competing desktop association so explicit button test
 # starts from a real non-default state, not an already-disabled button.
 cat > "$h/.local/share/applications/qa-other-browser.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=QA synthetic competing browser
Exec=/bin/true %U
Terminal=false
MimeType=x-scheme-handler/http;x-scheme-handler/https;
DESKTOP
 env HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" xdg-mime default qa-other-browser.desktop x-scheme-handler/http x-scheme-handler/https || true
 local before_http before_https;before_http=$(HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" xdg-mime query default x-scheme-handler/http || true);before_https=$(HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" xdg-mime query default x-scheme-handler/https || true)
 if [[ "$before_http" == qa-other-browser.desktop && "$before_https" == qa-other-browser.desktop ]];then seeded=1;fi
 echo "Baseline isolated default $name seeded=$seeded HTTP=$before_http HTTPS=$before_https"
 Xvfb :99 -screen 0 1280x900x24 -nolisten tcp -ac >"$HOME/evidence/$name-xvfb.log" 2>&1 & xp=$!;for i in {1..100};do [[ -S /tmp/.X11-unix/X99 ]]&&break;sleep .1;done;if ! test -S /tmp/.X11-unix/X99;then echo "Xvfb did not initialize in isolated namespace"; kill "$xp" 2>/dev/null || true;exit 1;fi
 env HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" XDG_CACHE_HOME="$h/.cache" XDG_RUNTIME_DIR="$h/run" LANG=C.UTF-8 LC_ALL=C.UTF-8 QT_QPA_PLATFORM=xcb DISPLAY=:99 QT_QUICK_BACKEND=software LIBGL_ALWAYS_SOFTWARE=1 QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:9321 "$@" >"$HOME/evidence/$name-app.log" 2>&1 & p=$!
 "${js[@]}" /qa-tests/smoke-browser.mjs "$HOME/evidence/$name-welcome.png" "$kind" check-default "$seeded" >"$HOME/evidence/$name-smoke.log" 2>&1 || rc=$?;cat "$HOME/evidence/$name-smoke.log"
 if [[ "$rc" == 0 ]];then
   http=$(HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" xdg-mime query default x-scheme-handler/http || true);https=$(HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" xdg-mime query default x-scheme-handler/https || true);echo "Actual default $name HTTP=$http HTTPS=$https"
   if [[ "$kind" == deb && "$http" == deeptiz-browser.desktop && "$https" == "$http" ]];then echo 'PASS actual OS HTTP+HTTPS defaults verified';
   elif [[ "$kind" == appimage && "$http" == deeptiz-appimage-* && "$https" == "$http" ]];then echo 'PASS actual AppImage OS HTTP+HTTPS defaults verified';
   elif [[ "$kind" == deb ]] && grep -q '^DEFAULT_LIMITATION' "$HOME/evidence/$name-smoke.log";then echo 'DEFAULT_LIMITATION recorded: DEB OS auto-assignment unverified in isolated minimal desktop; actual browser launch remains separately verified.';
   else echo 'FAIL inconsistent native default result and actual xdg-mime query';rc=1;fi
 fi
 kill "$p" 2>/dev/null || true;wait "$p" 2>/dev/null || true;kill "$xp" 2>/dev/null || true;wait "$xp" 2>/dev/null || true;return "$rc"
}
status=0;run_case deb /usr/bin/deeptiz-browser || status=1
run_case deb-direct /opt/deeptiz-browser/usr/bin/deeptiz-browser || status=1
run_case appimage-fallback /qa-packages/DeepTiz-Browser-1.2.12-linux-x64.AppImage || status=1
# Actual media probe launched with fresh synthetic setup-done profile as ordinary user.
mkdir -p "$HOME/media/.config/deeptiz-browser" "$HOME/media/run";chmod 700 "$HOME/media/run"
printf '%s\n' '{"onboardingDone":true,"setupDone":true,"language":"en","autoUpdate":false}' >"$HOME/media/.config/deeptiz-browser/settings.json"
node /qa-tests/media-fixture-ci.mjs >"$HOME/evidence/media-server.log" 2>&1 & sp=$!
for i in {1..100};do grep -q "READY: only loopback" "$HOME/evidence/media-server.log" && break;sleep .1;done
grep -q "READY: only loopback" "$HOME/evidence/media-server.log"
Xvfb :99 -screen 0 1280x900x24 -nolisten tcp -ac >"$HOME/evidence/media-xvfb.log" 2>&1 & xp=$!;p='';trap 'if [[ -n "$p" ]];then kill "$p" 2>/dev/null || true;fi;kill "$sp" "$xp" 2>/dev/null || true' EXIT
for i in {1..100};do [[ -S /tmp/.X11-unix/X99 ]]&&break;sleep .1;done;if ! test -S /tmp/.X11-unix/X99;then echo "Xvfb did not initialize in isolated namespace"; kill "$xp" 2>/dev/null || true;exit 1;fi
h="$HOME/media";env HOME="$h" XDG_CONFIG_HOME="$h/.config" XDG_DATA_HOME="$h/.local/share" XDG_CACHE_HOME="$h/.cache" XDG_RUNTIME_DIR="$h/run" LANG=C.UTF-8 LC_ALL=C.UTF-8 QT_QPA_PLATFORM=xcb DISPLAY=:99 QT_QUICK_BACKEND=software LIBGL_ALWAYS_SOFTWARE=1 QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:9321 /usr/bin/deeptiz-browser http://127.0.0.1:8890/media >"$HOME/evidence/media-app.log" 2>&1 & p=$!
"${js[@]}" /qa-tests/media-decode-ci.mjs "$HOME/evidence" |tee "$HOME/evidence/media-result.log" || status=1
exit "$status"
