# Native x86-64 baseline link provenance (public preview)

The native executable uses the normal GNU C Library startup code and dynamically links the user's system libraries. The preview does not distribute Qt, Chromium, FFmpeg, proprietary codecs, or a replacement glibc runtime. The build was performed on a CachyOS x86-64-v4 host. A compiler configured for generic x86-64 application instructions can nevertheless inherit the host's v4 startup-object ABI requirement. The preview therefore used genuine, unmodified baseline starter objects from the official Arch Linux build of the same upstream glibc revision; it did not remove, edit or forge ELF GNU properties. The final executable was explicitly inspected with `readelf -n` and reports x86-64-baseline both as needed and used. This is **binary baseline verification, not a physical test of an older CPU or every Arch derivative**. Actual browser runtime tests were carried out on the compatible CachyOS host with its system Qt/WebEngine libraries.

## Exact official build inputs and licensing

- Official package: `glibc-2.44+r95+ga19add984c22-1-x86_64.pkg.tar.zst`, 10,888,667 bytes, SHA-256 `be03bd0d30cc6acd155a542bb4f8cf42f095903598ebacf683b0af939df5743e`.
- Detached signature SHA-256 `3e4b0a42d7b4e6e37f7fbb0bd73a726a945a546f67b41b31139a7454a78a6d2b`; verified against the installed official Arch Linux keyring package `1:20261204-1`. Signature fingerprint `05C7775A9E8B977407FE08E69D4C5AA15426DA0A` (Arch packager Frederik Schwan, account freswa; signature timestamp 2026-12-08). The fingerprint was checked against the Arch revoked-key list.
- Official package source and metadata: [Arch Linux glibc](https://archlinux.org/packages/core/x86_64/glibc/), [exact packaging recipe](https://gitlab.archlinux.org/archlinux/packaging/packages/glibc/-/raw/2.44%2Br95%2Bga19add984c22-1/PKGBUILD) SHA-256 `04aaad56bd012957137249dbabe9823d6112d27707cbd2e4c649bef4a010915a`. Upstream git revision `a19add984c222ca8da3a788990126a05e358b97f`, [GNU C Library source](https://forge.sourceware.org/glibc/glibc-mirror/src/commit/a19add984c222ca8da3a788990126a05e358b97f).
- Unmodified extracted startup objects, used only at link time:
  - `usr/lib/Scrt1.o`: `98d76691c6d97233c9e1a062f32ea2d7a89f047632156d1bf7b811727fb19921`
  - `usr/lib/crti.o`: `caf7f0c99019735e97e9bfabf52c376e86e1ef92d1b53a63c36a5bc2688e8fcc`
  - `usr/lib/crtn.o`: `71236f0a232a3686adf2319f3ae172831e8fd8166b9f0764ed184bc4df11be3c`
- Original source files: [start.S](https://forge.sourceware.org/glibc/glibc-mirror/src/commit/a19add984c222ca8da3a788990126a05e358b97f/sysdeps/x86_64/start.S) SHA-256 `1e34ef1e7e26f0c65a8193d0aff50dfbf97b72b1f6061c86a952b5a0c7c949f9`; [crti.S](https://forge.sourceware.org/glibc/glibc-mirror/src/commit/a19add984c222ca8da3a788990126a05e358b97f/sysdeps/x86_64/crti.S) `ed20278c1b18e5e934e6cda2ed90ab22cbca8e95f2fe5bbab0a2db3d4564356c`; [crtn.S](https://forge.sourceware.org/glibc/glibc-mirror/src/commit/a19add984c222ca8da3a788990126a05e358b97f/sysdeps/x86_64/crtn.S) `803bbf87994325428223d39de0f789e3356c0e0876924efe594cab5cce46f770`.

These three startup source files are copyrighted by the Free Software Foundation, Inc. under the GNU LGPL version 2.1 or later and contain a special exception expressly permitting the compiled versions to be linked into other programs and those linked programs distributed without restrictions arising from the use of these files. The source notices and complete LGPL 2.1 text are reproduced in [CRT-LICENSES.txt](CRT-LICENSES.txt); the exact upstream license file [COPYING.LESSERv2](https://forge.sourceware.org/glibc/glibc-mirror/src/commit/a19add984c222ca8da3a788990126a05e358b97f/COPYING.LESSERv2) SHA-256 `20e50fe7aae3e56378ebf0417d9de904f55a0e61e4df315333e632a4d3555d95`. The source and package recipe are available at the links above. The startup objects are not separately distributed in the native DeepTiz package. The dynamic libc and other runtime libraries remain the responsibility of the user's compatible distro package system. Other compiler runtime notices apply as usual. This records the actual upstream license terms and build inputs, not an independent legal certification.

## Reproducing the baseline build

Use a normal x86-64 baseline toolchain if available. To reproduce the verified link on an optimized CachyOS host, prepare the explicit starter-object prefix from the exact signed official package in temporary scratch. This does not install a package or alter system glibc:

```bash
work="$(mktemp -d)"
mkdir -p "$work/gnupg" "$work/crt"
chmod 700 "$work/gnupg"
pkg='glibc-2.44+r95+ga19add984c22-1-x86_64.pkg.tar.zst'
url="https://geo.mirror.pkgbuild.com/core/os/x86_64/$pkg"
curl --fail --location "$url" -o "$work/$pkg"
curl --fail --location "$url.sig" -o "$work/$pkg.sig"
printf '%s  %s\n' 'be03bd0d30cc6acd155a542bb4f8cf42f095903598ebacf683b0af939df5743e' "$work/$pkg" | sha256sum -c -
printf '%s  %s\n' '3e4b0a42d7b4e6e37f7fbb0bd73a726a945a546f67b41b31139a7454a78a6d2b' "$work/$pkg.sig" | sha256sum -c -
GNUPGHOME="$work/gnupg" gpg --batch --dearmor --output "$work/archlinux.gpg" /usr/share/pacman/keyrings/archlinux.gpg
gpgv --homedir "$work/gnupg" --keyring "$work/archlinux.gpg" --status-fd 1 "$work/$pkg.sig" "$work/$pkg"
# Confirm VALIDSIG equals 05C7775A9E8B977407FE08E69D4C5AA15426DA0A
# and check Arch's current revoked-key list before proceeding.
for file in Scrt1.o crti.o crtn.o; do
  bsdtar -xOf "$work/$pkg" "usr/lib/$file" > "$work/crt/$file"
  readelf -n "$work/crt/$file"
  gcc -B"$work/crt/" -print-file-name="$file"
done
# Compare the three extracted object SHA-256 digests with the values above.
# If the mirror no longer carries this exact historical package, use Arch Linux's
# official archive of packages and require the very same digests/signature.
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DDEEPTIZ_BUILD_TESTS=ON -DDEEPTIZ_NATIVE_OPTIMIZATIONS=OFF \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_C_FLAGS='-march=x86-64 -mtune=generic' \
  -DCMAKE_CXX_FLAGS='-march=x86-64 -mtune=generic' \
  -DCMAKE_EXE_LINKER_FLAGS="-B$work/crt/"
cmake --build build --parallel 2
readelf -n build/deeptiz-browser
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
# Reject any x86-64-v2/v3/v4 needed/used note for a baseline publication.
# Set SOURCE_DATE_EPOCH from the actual reviewed source release timestamp.
BUILD_DIR=build DIST_DIR=dist SOURCE_DATE_EPOCH="$SOURCE_DATE_EPOCH" bash packaging/arch/package.sh
```

The GCC `-B` directory contains only those three startup objects, so the linker continues to use the ordinary installed system toolchain/runtime libraries. No host files, loader, system library, or package database was changed. Do not copy these objects into `/usr/lib`, force an incompatible runtime, or alter the program's ELF notes to pretend it is portable. Release binaries still require compatible system Qt 6.12.1+ and Qt WebEngine 6.140.1+ and other dependencies; validate their actual runtime and CPU requirements separately.

The ordinary compiler startup also uses components of GCC; the system GCC Runtime Library Exception 3.1 text is reproduced in CRT-LICENSES.txt for completeness. See [GCC runtime licensing](https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html).
