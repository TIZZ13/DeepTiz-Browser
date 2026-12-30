#!/usr/bin/env bash
# Complete the NSS module family. linuxdeploy follows ELF DT_NEEDED, but NSS
# loads softokn/freebl/root-store modules with dlopen. Mixing an older privately
# bundled libnssutil3 with a newer host libsoftokn3 crashes the network service.
# Never modify the host, or strip/patch integrity-checked module files.
set -euo pipefail
export LC_ALL=C
APPDIR="$(realpath -e "${1:?AppDir}")"
NSS_SOURCE="$(realpath -e "${2:?Directory containing original linked libnss3}")"
DEST="$APPDIR/usr/lib"
[[ -d "$DEST" && -f "$DEST/libnss3.so" && -f "$NSS_SOURCE/libnss3.so" ]]
build_id(){ readelf -n "$1" | awk '/Build ID:/{print $3; exit}'; }
# Verify the existing linuxdeploy runtime belongs to the same NSS build even
# though linuxdeploy legitimately adjusted its RUNPATH.
for lib in libnss3.so libnssutil3.so libsmime3.so; do
    if [[ -e "$DEST/$lib" ]]; then
        [[ -f "$NSS_SOURCE/$lib" ]] || { echo "Missing original NSS library: $lib" >&2; exit 1; }
        before="$(build_id "$NSS_SOURCE/$lib")"; after="$(build_id "$DEST/$lib")"
        [[ -n "$before" && "$before" == "$after" ]] || { echo "NSS version/build mismatch: $lib" >&2; exit 1; }
    fi
done
# Mandatory provider/crypto modules, with optional legacy DB/TLS/root-store
# files from the exact same NSS package. On Ubuntu these are all present.
for lib in libsoftokn3.so libfreebl3.so libfreeblpriv3.so; do
    [[ -f "$NSS_SOURCE/$lib" ]] || { echo "Incomplete upstream NSS module family: $lib" >&2; exit 1; }
done
for lib in libsoftokn3.so libfreebl3.so libfreeblpriv3.so libnssdbm3.so libssl3.so libnssckbi.so; do
    [[ -f "$NSS_SOURCE/$lib" ]] || continue
    # Some distributions redirect their CA root integration to p11-kit.
    # Do not silently duplicate a foreign trust module without its closure
    # and corresponding source. Official Ubuntu packages use an NSS module.
    if [[ "$lib" == libnssckbi.so && -L "$NSS_SOURCE/$lib" &&
          "$(dirname "$(realpath -e "$NSS_SOURCE/$lib")")" != "$NSS_SOURCE" ]]; then
        echo "NSS root-store uses external system trust integration; build this bundle from an approved, complete runtime instead." >&2
        exit 1
    fi
    # The .chk integrity sidecars correspond to unmodified original module
    # bytes; copying a preexisting patchelf/stripped module is not acceptable.
    install -m 644 "$NSS_SOURCE/$lib" "$DEST/$lib"
    cmp -s "$NSS_SOURCE/$lib" "$DEST/$lib"
    check="${lib%.so}.chk"
    if [[ -f "$NSS_SOURCE/$check" ]]; then
        install -m 644 "$NSS_SOURCE/$check" "$DEST/$check"
        cmp -s "$NSS_SOURCE/$check" "$DEST/$check"
    fi
done
for lib in libsoftokn3.so libfreebl3.so libfreeblpriv3.so libnssdbm3.so libssl3.so libnssckbi.so; do
    [[ -f "$DEST/$lib" ]] || continue
    deps="$(LD_LIBRARY_PATH="$DEST" ldd "$DEST/$lib")" || { echo "Cannot inspect NSS module: $lib" >&2; exit 1; }
    if [[ "$deps" == *'not found'* ]]; then
        echo "Unresolved dependency in private NSS module: $lib" >&2; exit 1
    fi
done
printf 'Complete matched NSS module family: %s\n' "$NSS_SOURCE"
