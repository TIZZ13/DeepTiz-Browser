#!/usr/bin/env bash
# Called only by isolated QA runner, while the actual packaged browser's
# temporary loopback debugging port is live. Normal TLS verification remains on.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
out="${1:?evidence path}"; mkdir -p "$(dirname "$out")"
tmp="$(mktemp -d)"; server=''
trap '[[ -z "$server" ]] || kill "$server" 2>/dev/null || true; [[ -z "$server" ]] || wait "$server" 2>/dev/null || true; rm -rf -- "$tmp"' EXIT
openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj /CN=localhost -addext subjectAltName=DNS:localhost,IP:127.0.0.1 -keyout "$tmp/key.pem" -out "$tmp/cert.pem" >"$tmp/openssl.log" 2>&1
openssl s_server -accept 127.0.0.1:9447 -cert "$tmp/cert.pem" -key "$tmp/key.pem" -www -quiet >"$tmp/server.log" 2>&1 & server=$!
sleep .3; kill -0 "$server"
js=(node);if [[ $(node -p 'typeof WebSocket') != function ]];then js=(node --experimental-websocket);fi
"${js[@]}" "$HERE/linux-network-qa.mjs" "$out" 9321 https://127.0.0.1:9447/ https://example.com/ https://www.wikipedia.org/ https://www.google.com/ https://www.youtube.com/
