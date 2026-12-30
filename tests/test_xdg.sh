#!/bin/bash
set -eu
bin="$1"; td=$(mktemp -d)
trap 'rm -rf -- "$td"' EXIT
export HOME="$td" XDG_CONFIG_HOME="$td/config" XDG_DATA_HOME="$td/data" XDG_CACHE_HOME="$td/cache" XDG_DATA_DIRS="$td/share" XDG_CONFIG_DIRS="$td/sys" XDG_RUNTIME_DIR="$td/run" XDG_CURRENT_DESKTOP=X-Generic
unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS APPIMAGE KDE_FULL_SESSION DESKTOP_SESSION GNOME_DESKTOP_SESSION_ID
mkdir -p "$XDG_DATA_HOME/applications" "$XDG_CONFIG_HOME" "$td/run"; chmod 700 "$td/run"
for n in deeptiz-browser other; do
 printf '[Desktop Entry]\nType=Application\nName=%s\nExec=/usr/bin/true %%U\nTerminal=false\nMimeType=x-scheme-handler/http;x-scheme-handler/https;\n' "$n" >"$XDG_DATA_HOME/applications/$n.desktop"
done
test -x /usr/bin/xdg-mime
xdg-mime default other.desktop x-scheme-handler/http x-scheme-handler/https
if "$bin" query; then exit 90; fi
xdg-mime default deeptiz-browser.desktop x-scheme-handler/http
if "$bin" query; then exit 91; fi
"$bin" set; "$bin" query
test "$(xdg-mime query default x-scheme-handler/http)" = deeptiz-browser.desktop
test "$(xdg-mime query default x-scheme-handler/https)" = deeptiz-browser.desktop
mkdir "$td/mock"; for f in xdg-mime xdg-settings; do printf '#!/bin/sh\nexit 1\n' >"$td/mock/$f"; chmod +x "$td/mock/$f"; done
if PATH="$td/mock:$PATH" "$bin" set; then exit 92; fi
echo 'PASS isolated native XDG / partial mismatch / both schemes / unsupported desktop'
