> Public native prerelease: the precompiled static runtime is intentionally not distributed. The following source snapshot, license, checksums and private rebuild recipe are retained for review; do not treat them as authority to redistribute linked dependencies. AppImage packages are not part of this preview.

# DeepTiz AppImage runtime, FUSE-first

This directory contains the full upstream MIT-licensed source archive pinned to
[AppImage/type2-runtime commit fedfad51acc2860b2916a1eef32ba4a500ff31ef](https://github.com/AppImage/type2-runtime/tree/fedfad51acc2860b2916a1eef32ba4a500ff31ef),
our source patch, manifest and the resulting **unstripped x86-64 static-pie
runtime**. The official source archive SHA-256 is e27ea3c837e9c660e1a9a2993b673ae93bbb53077330efba8654031e302d4e8e.
The normal packager verifies the executable SHA before any deployment.

Behavior: use the existing FUSE mount first, if available. If the device is
missing, denied, or mounting fails before AppRun starts, fall back to upstream's
locally unpacked mode. Actual browser exit codes never trigger a second launch.
Normal temporary extraction has a unique private directory and is removed after
the browser exits; explicit NO_CLEANUP keeps upstream's requested cache.
Standalone AppImage commands remain available.

The verified build used a signed Alpine 3.21.0 miniroot inside rootless
bubblewrap, with no host package installation; libfuse 3.15.0 (upstream
mount.c patch) and squashfuse 0.5.2 were fetched by the official upstream build
script with its pinned SHA-256. See alpine-build-packages.txt for the exact
installed package versions; alpine-build-direct.txt pins the direct dependencies.
The runtime source version marker is fedfad5-deeptiz-fallback-v2.
No Qt or DeepTiz source code is changed, and there is no new runtime network
request/dependency. FUSE is optional at execution time.

Verification:
```bash
./packaging/linux/appimage.sh --verify-runtime
(cd packaging/linux/runtime && sha256sum --check SHA256SUMS)
./packaging/linux/runtime/rebuild-runtime.sh --check-source
```
An optional isolated source reconstruction can be run with
`./packaging/linux/runtime/rebuild-runtime.sh /absolute/path/to/new-runtime`.
It obtains only official signed build dependencies and never overwrites the
vendored file. Exact package mirror availability and debug paths can affect
binary reproducibility; a rebuilt candidate must pass QA before changing the
vendored SHA. Ordinary packaging and browser users need none of these tools.

LICENSE.upstream is the runtime's original license. The pinned upstream archive
contains its source and build recipe. The linked upstream components and source
notices are documented at:
- [libfuse 3.15.0, LGPL](https://github.com/libfuse/libfuse/tree/fuse-3.15.0)
- [squashfuse 0.5.2, BSD](https://github.com/vasi/squashfuse/tree/0.5.2)
- [musl libc, MIT](https://musl.libc.org/)
- [Zstandard](https://github.com/facebook/zstd), [zlib](https://zlib.net/),
  [mimalloc](https://github.com/microsoft/mimalloc).
The upstream recipe specifies the exact dependency sources and checksums needed
to reconstruct/relink the modified static runtime.
