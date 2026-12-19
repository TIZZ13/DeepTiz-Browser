# Architecture

DeepTiz Browser is a C++20/Qt 6 desktop application built around `QWebEngineView` (Chromium). The UI is fully custom Qt Widgets/QSS plus HTML/CSS/JS internal pages served through a private `deeptiz://` URL scheme.

## High-level components

| Area | Files | Responsibility |
| --- | --- | --- |
| Core | `src/appcore.*`, `src/main.cpp` | Lifecycle, theme/font/language application, startup/onboarding, settings broadcast |
| Windows & tabs | `src/browserwindow.*`, `src/browsertab.*`, `src/tabstrip.*` | Frameless glass window, tab strip/folders/pinned tabs, Split View, DevTools, screenshots/PDF, download & settings overlays, toast/zoom pills |
| Context & networking | `src/browsercontext.*`, `src/requestinterceptor.*`, `src/adblocker.*`, `src/filterupdater.*`, `src/firefoximport.*` | Profiles, HTTP/HTTPS interception, ad/tracker rules, DoH/proxy, cookie import, injected scripts |
| Internal pages | `src/internalpages.*`, `resources/pages/*` | `deeptiz://` scheme handler, CSP, assets, localization injection, `QWebChannel` bridge |
| Bridge | `src/bridge.*` | Validated RPC for settings, bookmarks, history, downloads, files, onboarding, exports |
| Stores | `src/stores.*` | JSON persistence for bookmarks (folders/separators/import-export) and history |
| UI widgets | `src/toolbar.*`, `src/widgets.*`, `src/commandpalette.*`, `src/downloadspanel.*`, `src/settingspanel.*`, `src/splashoverlay.*` | Address bar with suggestions, bookmarks bar, downloads panel, settings drawer, palette, splash |
| Theming & fonts | `src/theme.*`, `src/fonts.*` | 5 palettes, QSS generation, 17 font registry, WOFF2 data for injected `FontFace` |
| Localization | `src/i18n.*`, `resources/i18n.json` | 28 languages, source-key dictionary, live broadcast to internal pages and Qt chrome |
| Privacy tooling | `src/filescanner.*`, `src/browsercontext.*` | Local download scanning, anti-fingerprinting/stealth injection |

## Security boundaries
- Remote websites cannot access the `deep` QWebChannel object: `PageBridge::allowed()` requires the page URL to be `deeptiz://` and either a valid internal tab or a browser-owned internal view.
- Internal pages are served with a strict CSP and never allow framing; navigations from the settings drawer are restricted to `deeptiz://`.
- Settings changed via RPC are validated against `Settings::defaults()` and internal-only keys are blocked.
- Chromium sandbox remains enabled; background networking/telemetry switches are set in `Settings::buildChromiumFlags` before `QApplication` starts.

## Rendering & UX
- **Live wallpapers**: `resources/scripts/livewall.js` — Canvas 2D scenes with cached layers, sprite particles, DPR-aware sizing, pause on hidden tab/reduced motion.
- **Widgets**: `resources/scripts/widgets.js` and `resources/pages/widgets.css` — DOM widgets with pointer-event dragging, collision checks, keyboard nudging, layouts normalized to viewport and stored in `newTabWidgetsLayout`.
- **Typing effects**: `resources/scripts/typingfx.js` — constructable stylesheets (CSP-safe) and a mirrored overlay synchronized with site inputs; `TypingLineEdit` handles Qt fields.
- **Fonts on sites**: `resources/scripts/fontfx.js` — injects `FontFace` from base64 WOFF2 and a global constructable stylesheet while excluding icon fonts.
- **Internal page i18n**: `resources/pages/common.js` — translates DOM text/attributes from `window.__DT_I18N` with a MutationObserver, keeps user data untranslated, and formats numbers/dates via locale.

## Packaging
- Linux: CMake install rules + `packaging/linux/package.sh` → `.tar.gz` and `.deb` (falls back to portable `ar`+`tar` if `dpkg-deb` is unavailable).
- Windows: `packaging/windows/package.ps1` runs `windeployqt` and builds a portable zip; `packaging/windows/deeptiz.iss` builds an Inno Setup installer with Desktop/Start Menu shortcuts.
- CI: `.github/workflows/ci.yml` (Linux + Windows build/test/package); `.github/workflows/release.yml` publishes assets on `v*` tags.
