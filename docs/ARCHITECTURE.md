# Architecture

DeepTiz Browser is a C++20/Qt 6 desktop application built around `QWebEngineView` (Chromium). The UI is fully custom Qt Widgets/QSS plus HTML/CSS/JS internal pages served through a private `deeptiz://` URL scheme.

## High-level components

| Area | Files | Responsibility |
| --- | --- | --- |
| Core | `src/appcore.*`, `src/main.cpp` | Lifecycle, theme/font/language application, startup/onboarding, settings broadcast |
| Windows & tabs | `src/browserwindow.*`, `src/browsertab.*`, `src/tabstrip.*` | Frameless glass window, tab strip/folders/pinned tabs, Split View, DevTools, screenshots/PDF, download & settings overlays, toast/zoom pills |
| Context & networking | `src/browsercontext.*`, `src/requestinterceptor.*`, `src/adblocker.*`, `src/filterupdater.*`, `src/firefoximport.*` | Profiles, HTTP/HTTPS interception, ad/tracker rules, DoH/proxy, cookie import, challenge/captcha cookie and script handling, injected scripts |
| Extensions | `src/extensionmanager.*`, `src/extensionruntime.*`, `src/extensionpopup.*`, `src/extensionspanel.*` | CRX/ZIP installation, manifest/icon/locale parsing, extension pages, popups/options, background page runtime, storage/messaging/fetch bridge, API shims |
| Proxy | `src/localproxy.*` | Loopback HTTP CONNECT/HTTP proxy on a reserved port, QJSEngine PAC evaluation, DIRECT/HTTP/HTTPS upstream routing (TLS, Basic auth), retry/failure cache |
| Internal pages | `src/internalpages.*`, `resources/pages/*` | `deeptiz://` scheme handler, CSP, assets, localization injection, `QWebChannel` bridge |
| Bridge | `src/bridge.*` | Validated RPC for settings, bookmarks, history, downloads, files, onboarding, exports |
| Stores | `src/stores.*` | JSON persistence for bookmarks (folders/separators/import-export) and history |
| UI widgets | `src/toolbar.*`, `src/widgets.*`, `src/commandpalette.*`, `src/downloadspanel.*`, `src/settingspanel.*`, `src/splashoverlay.*` | Address bar with suggestions, bookmarks bar, downloads panel, settings drawer, palette, splash |
| Theming & fonts | `src/theme.*`, `src/fonts.*` | 5 palettes, QSS generation, 17 font registry, WOFF2 data for injected `FontFace` |
| Localization | `src/i18n.*`, `resources/i18n/`, `tools/build_i18n.py` | 28 languages, per-language dictionaries loaded on demand, live broadcast to internal pages and Qt chrome |
| Privacy tooling | `src/filescanner.*`, `src/browsercontext.*` | Local download scanning, anti-fingerprinting/stealth injection |

## Security boundaries
- Remote websites cannot access the `deep` QWebChannel object: `PageBridge::allowed()` requires the page URL to be `deeptiz://` and either a valid internal tab or a browser-owned internal view.
- Internal pages are served with a strict CSP and never allow framing; navigations from the settings drawer are restricted to `deeptiz://`.
- Extension pages are isolated under `deeptiz://<extension-id>/...`; only enabled extensions' manifests/files are served, path traversal is rejected, and extension privileges are limited to the compatibility shims documented in the README.
- Local proxy binds only to `127.0.0.1` on an ephemeral reserved port; external upstreams come from the active extension PAC script and proxy credentials are read from extension storage. Chromium's sandbox and WebRTC restrictions stay enabled.
- Settings changed via RPC are validated against `Settings::defaults()` and internal-only keys are blocked.
- Chromium sandbox remains enabled; background networking/telemetry switches are set in `Settings::buildChromiumFlags` before `QApplication` starts.

## Rendering & UX
- **Live wallpapers**: `resources/scripts/livewall.js` — Canvas 2D scenes with cached layers, sprite particles, DPR-aware sizing (pixel budget capped), pause on hidden tab/reduced motion.
- **Widgets**: `resources/scripts/widgets.js` and `resources/pages/widgets.css` — DOM widgets with pointer-event dragging, collision checks, keyboard nudging, layouts normalized to viewport and stored in `newTabWidgetsLayout`.
- **Typing effects**: `resources/scripts/typingfx.js` — constructable stylesheets (CSP-safe) and a mirrored overlay synchronized with site inputs; `TypingLineEdit` handles Qt fields.
- **Fonts on sites**: `resources/scripts/fontfx.js` — injects `FontFace` from base64 WOFF2 and a global constructable stylesheet while excluding icon fonts.
- **Internal page i18n**: `resources/pages/common.js` — translates DOM text/attributes using only the active language dictionary (meta in `window.__DT_I18N`, dictionaries in `window.__DT_I18N_LANG` loaded lazily from `/assets/i18n/<lang>.js`), with a MutationObserver, keeping user data untranslated and formatting numbers/dates via locale.
- **Memory management**: background tabs are frozen on switch and unloaded on an adaptive idle timer based on total/available RAM; low-memory systems also get capped renderer processes and V8 heap sizes via `Settings::buildChromiumFlags`, plus a smaller favicon cache. Readability and UI behavior stay unchanged.

## Packaging
- Linux: CMake install rules + `packaging/linux/package.sh` → `.tar.gz` and `.deb` (falls back to portable `ar`+`tar` if `dpkg-deb` is unavailable).
- Linux AppImage: `packaging/linux/appimage.sh` deploys the Qt/WebEngine runtime with linuxdeploy + plugin-qt (filtering plugins with missing deps and deploying Wayland platform plugins `libqwayland*` when available) and packs with appimagetool using a patched type2 runtime that launches without FUSE/libfuse2/fusermount; strips are skipped for modern `.relr.dyn` binaries. The release job builds it on Ubuntu 24.04 (current CI runner; this does not establish support for all host distributions).
- Linux Flatpak: the developer recipe is `packaging/flatpak/io.github.tizz13.DeepTizBrowser.yml`. The verified public 1.2.11 bundle instead uses the shared `org.kde.Platform//6.11` runtime and packages the exact private Qt 6.12.1 / Qt WebEngine 6.140.1 runtime, not an older WebEngine BaseApp. The app ID and desktop entry remain unchanged.
- Windows: `packaging/windows/package.ps1` runs `windeployqt` and builds a portable zip; `packaging/windows/deeptiz.iss` builds an Inno Setup installer with Desktop/Start Menu shortcuts.
- CI: `.github/workflows/ci.yml` and the manually triggered `.github/workflows/release.yml` are source build/test workflows, not automatic publication. The separately authorized final [Windows QA](https://github.com/TIZZ13/DeepTiz-Browser/actions/runs/52706532362) and [Linux QA](https://github.com/TIZZ13/DeepTiz-Browser/actions/runs/52712269396) built and tested exact source commit `e76209ed5697dc54827eed152394c765f1a83adc` and uploaded verified candidate artifacts only; publication is a separate maintainer step.

The public 1.2.11 release provides six reviewed Windows/Linux formats plus the optional manual-native Arch/CachyOS variants. The canonical native Linux tar and Arch packages link to compatible system Qt; the direct DEB/AppImage, Flatpak and Windows builds use a corresponding Qt runtime with proprietary codecs disabled. Exact final packaging overlays, checksums, source notices and rebuild recipes accompany the release. Refer to the release notes for tested environments and compatibility limits; a tag/check never automatically publishes binaries.
