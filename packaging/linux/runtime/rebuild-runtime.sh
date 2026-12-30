#!/usr/bin/env bash
# Optional auditable rebuild of the vendored runtime. Normal AppImage packaging
# uses the already SHA-verified binary; it does not invoke this build or install anything.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMMIT=fedfad51acc2860b2916a1eef32ba4a500ff31ef
ALPINE_SHA=55ea3e5a7c2c35e6268c5dcbb8e45a9cd5b0e372e7b4e798499a526834f7ed90
ALPINE_URL=https://dl-cdn.alpinelinux.org/alpine/v3.21/releases/x86_64/alpine-minirootfs-3.21.0-x86_64.tar.gz
(cd "$HERE" && sha256sum --check SHA256SUMS)
TMP=$(mktemp -d)
trap 'rm -rf -- "$TMP"' EXIT
mkdir "$TMP/source"
tar --no-same-owner --strip-components=1 -xzf "$HERE/type2-runtime-fedfad5.tar.gz" -C "$TMP/source"
(cd "$TMP/source" && patch --fuzz=0 -p1 < "$HERE/runtime-fallback.patch")
printf '%s\n' fedfad5-deeptiz-fallback-v2 > "$TMP/source/src/runtime/version"
if [[ "${1:-}" == --check-source ]]; then
    echo "Verified source archive at $COMMIT and applied patch with zero fuzz."
    exit 0
fi
OUT="${1:?Usage: rebuild-runtime.sh /path/to/NEW-runtime-file or --check-source}"
OUT=$(realpath -m "$OUT")
if [[ -e "$OUT" ]]; then echo "Refusing to overwrite an existing artifact: $OUT" >&2; exit 1; fi
for tool in bwrap curl gpg tar make; do command -v "$tool" >/dev/null || { echo "Missing build tool: $tool" >&2; exit 1; }; done
curl --fail --location --proto '=https' --proto-redir '=https' "$ALPINE_URL" -o "$TMP/alpine.tgz"
curl --fail --location --proto '=https' --proto-redir '=https' "$ALPINE_URL.asc" -o "$TMP/alpine.tgz.asc"
printf '%s  %s\n' "$ALPINE_SHA" "$TMP/alpine.tgz" | sha256sum --check
mkdir -m 700 "$TMP/gnupg"
gpg --batch --homedir "$TMP/gnupg" --import "$TMP/source/scripts/chroot/ncopa.asc"
gpg --batch --homedir "$TMP/gnupg" --verify "$TMP/alpine.tgz.asc" "$TMP/alpine.tgz"
mkdir "$TMP/miniroot"
tar --no-same-owner --exclude='./dev/*' --exclude='dev/*' -xzf "$TMP/alpine.tgz" -C "$TMP/miniroot"
mkdir -p "$TMP/miniroot/source"
# Restrict upstream dependency installation to the libraries, avoid creating
# devices/setting unrelated owners, and cap compile parallelism in the temp root.
python3 - "$TMP/source/scripts/common/install-dependencies.sh" <<'PYBUILD'
import pathlib,sys
p=pathlib.Path(sys.argv[1]);s=p.read_text()
for a,b in [
 ('tar xf fuse-3.*.tar.xz','tar xf fuse-3.*.tar.xz --no-same-owner'),
 ('tar xf 0.5.2.tar.gz','tar xf 0.5.2.tar.gz --no-same-owner'),
 ('meson setup --prefix=/usr ..','meson setup --prefix=/usr -Dutils=false -Dexamples=false -Dtests=false ..'),
 ('ninja -v install','ninja -j2 -v install'),
 ('make -j"$(nproc)"','make -j2')]:
 if s.count(a)!=1: raise SystemExit('Upstream build layout changed: '+a)
 s=s.replace(a,b)
p.write_text(s)
PYBUILD
mapfile -t PACKAGES < "$HERE/alpine-build-direct.txt"
# Network is used only while obtaining signed build dependencies inside this
# rootless build namespace. No host files except DNS are mounted into it.
bwrap --unshare-user --uid 0 --gid 0 --unshare-pid --die-with-parent --new-session --clearenv \
 --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin:/usr/local/bin \
 --bind "$TMP/miniroot" / --proc /proc --dev /dev --tmpfs /tmp \
 --ro-bind /etc/resolv.conf /etc/resolv.conf --bind "$TMP/source" /source --chdir /source \
 /bin/sh -c 'set -eu; apk add --no-cache "$@"; bash scripts/common/install-dependencies.sh; cd src/runtime; make -j2 runtime; file runtime; printf "AI\002" | dd of=runtime bs=1 count=3 seek=8 conv=notrunc' rebuild "${PACKAGES[@]}"
# Upstream's type-2 magic is set after compilation; neither the runtime nor app
# is stripped. Keep a rebuilt binary separate until it passes the full QA.
install -m 0755 "$TMP/source/src/runtime/runtime" "$OUT"
sha256sum "$OUT"
echo "Rebuilt candidate only. Do not replace vendored runtime until route, integrity and browser QA pass."
