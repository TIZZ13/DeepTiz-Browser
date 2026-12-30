# Third-Party Notices

DeepTiz Browser is distributed under the GNU General Public License v3.0 or later (see `LICENSE`).

## Libraries
- **Qt 6** (Widgets, WebEngine, WebChannel, Svg, Network, Concurrent, Sql) — LGPL-3.0 / GPL-3.0 / commercial (The Qt Company). Dynamically linked.
- **Chromium / Qt WebEngine** — BSD-3-Clause and other open-source Chromium licenses; shipped as part of Qt WebEngine.
- **KF6WindowSystem** (Linux, optional) — LGPL-2.1+.
- **Inter** — SIL Open Font License 1.1 (`resources/fonts/OFL.txt`).
- **Fonts in the public 1.2.11 builds:** 15 SIL OFL 1.1 families (Inter, Caveat, Comfortaa, Handjet, JetBrains Mono, Lora, Lobster, Oswald, Pacifico, Philosopher, Pixelify Sans, Play, Press Start 2P, Russo One, Unbounded). See [FONT_LICENSES.md](FONT_LICENSES.md) for individual copyright/RFN notices and the complete OFL text. Andy Bold/Terraria and Minecraft Rus are **not included** in the public source or binaries because redistribution rights were not established. Legacy font IDs fall back to Caveat and Pixelify Sans.
- **Filter lists** (EasyList, EasyPrivacy, PGL/yoyo.org, StevenBlack hosts) are downloaded at runtime and are not bundled.

## Icons
- Original SVG icons in `resources/icons/` and the DeepTiz logo (`assets/logo*.png`, `resources/images/`).

## Additional components

- **miniz** (3.x, `src/third_party/miniz`) — MIT / Unlicense dual license, Copyright RAD Game Tools, Valve, Rich Geldreich, Tenacious Software. Used for ZIP/CRX archive extraction in the extensions manager. Complete license: [src/third_party/miniz/LICENSE](src/third_party/miniz/LICENSE); binary packages include `miniz-LICENSE.txt`.

- **GNU C Library startup objects**, baseline Arch x86-64 link input from the exact signed distribution package: LGPL-2.1-or-later with the startup linking exception. No replacement libc is distributed. See [CRT-PROVENANCE.md](CRT-PROVENANCE.md) and [CRT-LICENSES.txt](CRT-LICENSES.txt) for exact sources, checksums, license and GCC runtime exception.

Native Linux tar and Arch/CachyOS packages do not distribute Qt, Chromium, FFmpeg or proprietary codec libraries; they depend on a compatible system runtime and its licensing/codec availability. The reviewed public Windows, direct DEB/AppImage and private-Qt Flatpak distributions contain Qt 6.12.1 / Qt WebEngine 6.140.1 with the proprietary codec feature disabled. Full corresponding third-party sources, license texts, runtime notices and exact final package-build recipes accompany the [1.2.11 release](https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.11). Windows requires the separately obtained official Microsoft Visual C++ x64 runtime; no Microsoft redistributable installer or app-local CRT is included. Product and service names/icons belong to their respective owners; no affiliation is implied.
