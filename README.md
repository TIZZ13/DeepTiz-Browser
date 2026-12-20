<p align="center">
  <img src="assets/logo-256.png" width="112" alt="DeepTiz Browser logo">
</p>

<h1 align="center">DeepTiz Browser</h1>

<p align="center">
  <a href="README.md"><b>English</b></a> · <a href="README.ru.md">Русский</a>
</p>

<p align="center">
  A calm, private, open-source web browser built on Chromium (Qt 6 WebEngine) —<br>
  matte liquid-glass interface, live wallpapers, desktop widgets, zero telemetry.
</p>

<p align="center">
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/TIZZ13/DeepTiz-Browser/actions/workflows/ci.yml/badge.svg"></a>
  <img alt="Platforms" src="https://img.shields.io/badge/platform-Linux%20%7C%20Windows%2010%2F11-2f6f8f">
  <img alt="License" src="https://img.shields.io/badge/license-GPL--3.0--or-later-success">
  <img alt="Qt" src="https://img.shields.io/badge/Qt-6.8%2B-41CD52">
  <img alt="Telemetry" src="https://img.shields.io/badge/telemetry-none-4a658e">
  <img alt="Languages" src="https://img.shields.io/badge/languages-28-7a6fa8">
  <img alt="AI-assisted" src="https://img.shields.io/badge/AI--assisted-yes-8a63d2">
  <img alt="Non-coder maintainer" src="https://img.shields.io/badge/maintainer-non--coder-f2a65a">
</p>

> [!IMPORTANT]
> **AI-assisted project, built by a non-coder.** DeepTiz Browser's code, design, documentation, and translations were created with AI coding agents. The author, [TIZZ13](https://github.com/TIZZ13), does not write code or know how to program — the project is directed, tested, and used by a human, with AI doing the implementation. See [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

<p align="center">
  <img src="docs/media/newtab.png" alt="DeepTiz Browser new tab with live Sakura wallpaper and widgets" width="900">
</p>

<p align="center">
  <img src="docs/media/live-wallpapers.gif" alt="DeepTiz live wallpapers showcase" width="760">
</p>

---

## Why DeepTiz?

DeepTiz Browser is a complete desktop browser with its own interface — not a reskinned Electron wrapper. It pairs the Chromium engine from Qt 6 WebEngine with a quiet matte-glass UI, useful built-in tools, and privacy protections enabled by default.

- **Zero telemetry** — no analytics, counters, crash uploads, or background sync.
- **Beautiful by default** — 5 dark themes, 8 static SVG landscapes, and 7 real-time animated wallpapers rendered on Canvas.
- **Useful new tab** — draggable widgets with collision physics, 3 visual styles, previews, and per-widget toggles.
- **Firefox-grade workflows** — bookmarks toolbar with folders, nested folders, separators, inline rename and drag ghost; Firefox-style downloads panel; tab folders and pinned tabs.
- **Power tools, no clutter** — command palette (Ctrl+K), Split View, screenshots, PDF export, view source, and DevTools.
- **Speaks your language** — 28 languages with English as the default; switch any time in Settings or at the end of onboarding.
- **Personal** — 17 bundled fonts including Terraria and Minecraft, typing animations and key sounds, smooth wheel scrolling with adjustable sensitivity, and a custom search-engine picker right in the new-tab search bar.
- **Open source** — GPL-3.0-or-later, reproducible CMake builds, Linux + Windows CI, and unit tests.

## AI Disclosure

DeepTiz Browser is an **AI-assisted, non-coder-maintained** open-source project:

- The code, UI design, tests, packaging, CI workflows, media, and documentation were produced with AI coding agents.
- The repository owner **TIZZ13 is not a programmer and does not write code manually**; tasks are described, reviewed, tested in daily use, and iterated together with AI.
- AI-generated code is not guaranteed to be bug-free or secure. Reviews, independent audits, bug reports, and pull requests from experienced developers are very welcome.
- Full statement: [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## Screenshots

| Settings drawer | Command palette |
| --- | --- |
| ![Settings panel](docs/media/settings.png) | ![Command palette](docs/media/command-palette.png) |

| Downloads panel | First-run welcome |
| --- | --- |
| ![Downloads](docs/media/downloads.png) | ![Welcome](docs/media/welcome.png) |

<p align="center">
  <img src="docs/media/splash.png" alt="DeepTiz Browser startup splash" width="820">
</p>

## Features

### Appearance & New Tab
- 5 dark themes (**Abyss, Midnight, Slate, Ocean, Carbon**) and 7 muted accents.
- **Static wallpapers**: 8 SVG landscapes + custom image (PNG/JPG/WebP/BMP up to 30 MB) + no wallpaper.
- **Live wallpapers**: Aurora Lake, Lunar Peaks, Misty Forest, Sunset Surf, Blooming Sakura, Warm Dunes, Summer Meadow — smooth Canvas scenes with stars, snow, leaves, birds, petals, dust, caravans, and dandelion seeds. They pause when hidden and respect reduced-motion/animation settings.
- **New-tab widgets**: Clock, Calendar, Quote, Day progress, Focus timer (25 min), Stopwatch, Note, New Year countdown.
  - 3 styles: **DeepTiz** (matte dark glass), **Apple Glass** (light frosted glass), **Minimal**.
  - Drag & drop with translucent ghost, collision blocking, bounce feedback, keyboard nudging, and saved layout.
  - Enable/disable individual widgets; live previews in Settings → Appearance → New tab.
- **Font picker**: 17 fonts (Inter, Terraria, Minecraft, JetBrains Mono, Unbounded, Russo One, Play, Comfortaa, Caveat, Pacifico, Lobster, Oswald, Philosopher, Lora, Handjet, Press Start 2P, Pixelify Sans), normalized for consistent visual size and applied to browser chrome, internal pages, widgets, and websites.
- **Typing animations & key sounds**: 5 animation styles and 5 synthesized key sounds, live-adjustable volume. Works in address bar, Find bar, new tab, widgets note, and text fields on any website (bypasses site CSP via constructable stylesheets).
- **Startup splash** with time-of-day greeting (Good morning / day / evening / night), animated scenery, and local time-aware mood.
- **First-run onboarding**: 5 slides covering features, mouse/keyboard shortcuts, privacy, and language selection (English default).

### Browsing
- **Command palette** (`Ctrl+K` / `Ctrl+Shift+P`): search open tabs, bookmarks, history, browser actions, URLs, and Google/Yandex queries; keyboard-driven.
- **Split View**: two tabs side by side with a draggable divider, smooth reveal, click-to-focus panes; close with `Alt+Ctrl+U`.
- **Tabs**: tab folders, inline rename, pin/unpin (Essentials), drag with ghost, middle-click close, reopen closed tab, vertical sidebar mode.
- **Bookmarks toolbar like Firefox**: folders and nested folders, separators `|`, insert separator before/after any item, rename, move to folder, drag & drop; bookmarks open in a new tab.
- **Bookmarks page** with search and quick actions; **history page** with search and grouping; **downloads page** with search, type badges, file scanning, pause/resume/cancel/remove.
- **Firefox-style downloads panel**: click the download button in the toolbar; progress indicator right on the button; auto-opens when a download starts; smooth fade/slide open and close.
- **Address bar suggestions** from history and bookmarks via `QCompleter`.
- **Search engine picker** directly in the new-tab search bar (Google/Yandex) with a dropdown; magnifier button submits. The new-tab default is English and search engine can be changed in Settings → Search too.
- **Zoom**: `Ctrl+=` / `Ctrl+-` / `Ctrl+0`, and `Ctrl+wheel` with a Firefox-style percentage pill.
- **Fonts, scrolling & animations**: smooth 60 fps wheel scrolling (8 ms frame-delivered deltas, native scroll animator disabled), 25–300% wheel sensitivity, smooth UI transitions throughout.
- **Tooling**: page screenshot (`Ctrl+Shift+S`), save as PDF, view source (`Ctrl+U`), DevTools (`F12` / `Ctrl+Shift+I`), command palette, export/import bookmarks (Netscape HTML / JSON) and settings (JSON).
- **Startup behavior**: new tab, homepage, or restore session; session auto-saves every 20 seconds and on close.

### Privacy & Security
- **No telemetry**: Chromium metrics, crash reporter, breakpad, domain reliability, component updater, field trials, background networking, client-side phishing detection, network time queries, and Optimization Guide model downloads are disabled.
- Built-in ad/tracker blocker: hosts list, EasyList/EasyPrivacy/PGL/hosts lists (optional update), Adblock Plus network rules (`$third-party`, `$domain`, resource types, exceptions), custom filters.
- HTTPS-only mode, tracking-parameter stripping, Referer trimming, DNT & Sec-GPC, hyperlink audit blocking, DNS prefetch toggle, DoH (Quad9/Cloudflare/Mullvad/custom), proxy modes (HTTP/SOCKS5).
- Anti-fingerprinting: deterministic Canvas/Audio noise, WebGL/navigator normalization, UTC timezone, WebRTC disabled.
- Strict internal pages: isolated `deeptiz://` scheme, strict CSP, and a `QWebChannel` bridge that validates the calling page and window on every RPC.
- Local heuristic download scanner (PE/ELF/Mach-O signatures, double extensions, MIME mismatch, Office VBA macros, active PDF content, suspicious scripts, EICAR). No file is uploaded.
- Private windows use an isolated off-the-record profile; optional clear-on-exit; per-site adblock/JS switches.
- **Local-only cookies**: no cookies are bundled or shared between users; each profile starts clean. Google/Yandex set their own cookies normally; if a captcha appears, solve it once in the page.
- One-click **local** import of the user's own Google/Yandex cookies from an installed Firefox (Windows & Linux paths); files never leave the device. Only Google/YouTube and Yandex-owned cookie exchanges are exempt from third-party blocking so sign-in works.

### Localization
- **28 languages**: English (default), Русский, Қазақша, Беларуская, Português, Deutsch, Українська, Español, Français, Italiano, Polski, Türkçe, 中文, 日本語, 한국어, العربية, हिन्दी, Bahasa Indonesia, Nederlands, Svenska, Čeština, Română, Eesti, Latviešu, Lietuvių, Tiếng Việt, فارسی, עברית.
- Language names are always shown in their native language. Select the language on the last onboarding slide or in **Settings → Appearance → Browser language**. Applies live to pages, widgets, menus, and tooltips.

## Install

### Windows 10/11
Download from [Releases](https://github.com/TIZZ13/DeepTiz-Browser/releases):
- **`DeepTiz-Browser-1.0.0-win64-setup.exe`** — installer with Start Menu and Desktop shortcuts, uninstaller, and bundled Qt WebEngine runtime.
- **`DeepTiz-Browser-1.0.0-win64.zip`** — portable build.

System requirements: Windows 10/11 x64, GPU with WebGL, **2 GB RAM**. Memory usage is kept low automatically: background tabs are frozen and unloaded based on available RAM, renderer processes are capped on low-memory systems, and interface translations are loaded only for the active language.

### Linux
Download from Releases:
- **`DeepTiz-Browser-1.0.0-linux-amd64.deb`**
  ```bash
  sudo apt install ./DeepTiz-Browser-1.0.0-linux-amd64.deb
  ```
  Installs `/usr/bin/deeptiz-browser`, desktop entry (application menu shortcut), hicolor icons, AppStream metadata, and docs. Dependencies include Qt 6 Widgets/WebEngine/WebChannel/Svg/Network/Concurrent/Sql.
- **`DeepTiz-Browser-1.0.0-linux-x64.tar.gz`** — portable archive with `usr/` layout.

A desktop shortcut is created in the application menu; you can also copy `assets/deeptiz-browser.desktop` to `~/.local/share/applications/` for a per-user install.

Requirements: Linux x64, GPU with WebGL, **2 GB RAM**.

## Build from Source

Requirements:
- CMake ≥ 3.21, Ninja, C++20 compiler
- Qt 6.8+ with **Widgets, WebEngineWidgets, WebEngineCore, WebChannel, Svg, Network, Concurrent, Sql**
- Linux only: `KF6WindowSystem` optional (for KDE blur/contrast); without it the app still builds and runs.
- Windows: Visual Studio 2022 x64 with Qt 6 MSVC 2022 x64 + `qtwebengine` module.

### Linux
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/deeptiz-browser
```
Package:
```bash
BUILD_DIR=build DIST_DIR=dist ./packaging/linux/package.sh
# dist/DeepTiz-Browser-1.0.0-linux-x64.tar.gz
# dist/DeepTiz-Browser-1.0.0-linux-amd64.deb
```

### Windows
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.3\msvc2022_64" -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
pwsh packaging/windows/package.ps1 -BuildDir build -Configuration Release
```
The script runs `windeployqt` and creates `dist/DeepTiz-Browser-1.0.0-win64.zip`. The Inno Setup script `packaging/windows/deeptiz.iss` builds the `.exe` installer (Start Menu + Desktop shortcut).

### Continuous Integration & Releases
- `.github/workflows/ci.yml`: builds and tests Linux and Windows on every push/PR, uploads packages.
- `.github/workflows/release.yml`: triggered by tags `v*`, builds both platforms and publishes a GitHub Release with `.deb`, `.tar.gz`, `.zip`, and `setup.exe`.

## Keyboard Shortcuts

| Action | Shortcut |
| --- | --- |
| New tab / New window / Private window | `Ctrl+T` / `Ctrl+N` / `Ctrl+Shift+N` |
| Close tab / Reopen closed tab | `Ctrl+W` / `Ctrl+Shift+T` |
| Next / Previous tab | `Ctrl+Tab` / `Ctrl+Shift+Tab` |
| Select tab 1–9 | `Ctrl+1…9` |
| Address bar | `Ctrl+L` or `F6` |
| Command palette | `Ctrl+K` or `Ctrl+Shift+P` |
| Find on page | `Ctrl+F` |
| Bookmark current page | `Ctrl+D` |
| History / Bookmarks / Downloads | `Ctrl+H` / `Ctrl+Shift+O` / `Ctrl+J` |
| Settings | `Ctrl+,` |
| Toggle bookmarks bar | `Ctrl+Shift+B` |
| Close Split View | `Alt+Ctrl+U` |
| Screenshot / PDF / View source / DevTools | `Ctrl+Shift+S` / palette / `Ctrl+U` / `F12` |
| Zoom in / out / reset | `Ctrl+=` / `Ctrl+-` / `Ctrl+0` |
| Zoom with mouse | `Ctrl + Wheel` |
| Back / Forward | `Alt+←` / `Alt+→` |
| Full screen | `F11` |
| Quit | `Ctrl+Q` |

## Project Structure

```
assets/            logos, icons, Windows .rc/.ico, desktop entry, AppStream metadata
docs/              architecture and README media (screenshots, GIF)
packaging/         Linux (.deb/tar.gz) and Windows (windeployqt/Inno Setup) packaging
resources/
  pages/           internal deeptiz:// pages (newtab, settings, history, bookmarks, downloads, welcome, error)
  scripts/         typingfx.js, livewall.js, widgets.js, fontfx.js, i18n/<lang>.js, stealth/antifp
  i18n/            per-language dictionaries (meta.json + <lang>.json), generated by tools/build_i18n.py
  fonts/           17 bundled fonts (TTF + WOFF2) and OFL notices
  icons/ wallpapers/ sites/ images/
src/               C++20 sources (window, tabs, bridge, i18n, stores, theme, settings, tools)
tests/             core unit tests (run with ctest)
tools/             helper scripts (build_i18n.py regenerates localization assets)
.github/           CI, release workflow, issue/PR templates
```

More details: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Documentation
- [Architecture](docs/ARCHITECTURE.md)
- [Contributing](CONTRIBUTING.md)
- [Privacy Policy](PRIVACY.md)
- [Security Policy](SECURITY.md)
- [Changelog](CHANGELOG.md)
- [Third-Party Notices](THIRD_PARTY_NOTICES.md)
- [Support](SUPPORT.md)

## Data Locations
- **Linux**: `~/.config/deeptiz-browser/` (settings, bookmarks, history, favicons, filters) and `~/.local/share/deeptiz-browser/` (profile, cache).
- **Windows**: `%APPDATA%\DeepTiz Browser\` and `%LOCALAPPDATA%\DeepTiz Browser\`.

## Extensions, updates and security

- **Extensions (Web Store-compatible subset).** In **Settings → Extensions** you can install `.crx`/`.zip` packages or paste a Chrome Web Store link/ID. Content scripts, CSS and basic `chrome.runtime`/`chrome.storage` APIs run in an isolated world. Qt WebEngine does not support full Chrome extension APIs (background service workers, popups, native messaging), so some extensions are partially compatible — the UI reports unsupported parts.
- **Automatic updates.** Background update checks use GitHub Releases and can be disabled in **Settings → About**. Downloads are verified with SHA-256 from the release's `SHA256SUMS`; Windows installers are checked with Authenticode when signed. The release pipeline generates checksums and, when secrets are configured, GPG signatures for Linux assets and Authenticode signatures for Windows binaries — see [docs/CODE_SIGNING.md](docs/CODE_SIGNING.md).
- **Chromium/Qt security updates.** `.github/qt-version` pins the Qt 6.8 LTS WebEngine/Chromium build. A weekly workflow (`.github/workflows/upstream-security.yml`) checks for newer Qt 6.8 patch releases and opens a PR after CI runs on Linux and Windows — see [docs/UPSTREAM_UPDATES.md](docs/UPSTREAM_UPDATES.md).
- **Farble anti-fingerprinting.** Canvas, WebGL and AudioContext get deterministic per-session, per-site micro-noise instead of being blocked, so pages keep working while fingerprints cannot be linked across sites or sessions.

## Known Limitations
- Bundled third-party fonts (e.g. Terraria/Minecraft) should be reviewed for redistribution terms before broad public distribution; see `THIRD_PARTY_NOTICES.md`.
- DRM-protected streaming (Widevine) is not bundled by Qt WebEngine.
- Browser extensions, cross-device sync, reader mode, and a password manager are planned for future releases.
- Localizations beyond English/Russian/German major terms benefit from native-speaker review — PRs welcome!

## Contributing
Issues and pull requests are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) and the [Code of Conduct](CODE_OF_CONDUCT.md) first. For security issues, follow [SECURITY.md](SECURITY.md) instead of opening a public issue.

## License
DeepTiz Browser is free software licensed under the **GNU General Public License v3.0 or later** — see [LICENSE](LICENSE). Third-party components retain their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<p align="center"><sub>Built with Qt 6 WebEngine, C++20, and care for calm software · © 2026 TIZZ13</sub></p>
