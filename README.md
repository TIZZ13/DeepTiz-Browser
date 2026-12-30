<p align="center">
  <img src="assets/logo-256.png" width="112" alt="DeepTiz Browser logo">
</p>

<h1 align="center">DeepTiz Browser</h1>

<h3 align="center">
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.12">⬇ Download DeepTiz Browser 1.2.12 — Hotfix</a>
  · <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.11">Previous 1.2.11</a>
</h3>

<p align="center">
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.12/DeepTiz-Browser-1.2.12-win64-setup.exe">Windows Setup</a>  ·
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.12/DeepTiz-Browser-1.2.12-win64.zip">Windows ZIP</a>  ·
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.12/DeepTiz-Browser-1.2.12-linux-amd64.deb">Ubuntu/Debian DEB</a>  ·
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.12/DeepTiz-Browser-1.2.12-linux-x64.AppImage">AppImage</a>  ·
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.12/DeepTiz-Browser-1.2.12-linux-x64.flatpak">Flatpak</a>  ·
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.12/DeepTiz-Browser-1.2.12-linux-x64.tar.gz">Linux tar.gz</a>
</p>

<p align="center">
  <a href="README.md"><b>English</b></a> · <a href="README.ru.md">Русский</a>
</p>

<p align="center">
  A calm, private, open-source web browser built on Chromium (Qt 6 WebEngine) —<br>
  matte liquid-glass interface, live wallpapers, desktop widgets, no browser-project analytics.
</p>

<p align="center">
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/TIZZ13/DeepTiz-Browser/actions/workflows/ci.yml/badge.svg"></a>
  <img alt="Platforms" src="https://img.shields.io/badge/platform-Linux%20%7C%20Windows%2010%2F11-2f6f8f">
  <img alt="License" src="https://img.shields.io/badge/license-GPL--3.0--or-later-success">
  <img alt="Qt" src="https://img.shields.io/badge/Qt-6.12%2B-41CD52">
  <img alt="Browser-project analytics" src="https://img.shields.io/badge/project%20analytics-none-4a658e">
  <img alt="Languages" src="https://img.shields.io/badge/languages-28-7a6fa8">
  <img alt="AI-assisted" src="https://img.shields.io/badge/AI--assisted-yes-8a63d2">
  <img alt="Non-coder maintainer" src="https://img.shields.io/badge/maintainer-non--coder-f2a65a">
  <img alt="Status" src="https://img.shields.io/badge/status-early%20beta-f2a65a">
  <img alt="Independent audit" src="https://img.shields.io/badge/independent%20audit-not%20yet-critical">
  <img alt="Build provenance" src="https://img.shields.io/badge/build%20provenance-verify%20asset-2f6f8f">
</p>

> [!IMPORTANT]
> **AI-assisted project, built by a non-coder.** DeepTiz Browser's code, design, documentation, and translations were created with AI coding agents. The author, [TIZZ13](https://github.com/TIZZ13), does not write code or know how to program — the project is directed, tested, and used by a human, with AI doing the implementation. See [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

> [!NOTE]
> **Early-stage AI-assisted project, no independent security audit.** Verify published file SHA-256; signatures and provenance attestations are meaningful only when actually available and verifiable. See [Known Limitations](#known-limitations) and [SECURITY.md](SECURITY.md).

<p align="center">
  <img src="docs/media/newtab.png" alt="DeepTiz Browser new tab with live Sakura wallpaper and widgets" width="900">
</p>

<p align="center">
  <img src="docs/media/live-wallpapers.gif" alt="DeepTiz live wallpapers showcase" width="760">
</p>

---

## Why DeepTiz?

DeepTiz Browser is a feature-rich desktop browser with its own interface — not a reskinned Electron wrapper. It pairs the Chromium engine from Qt 6 WebEngine with a quiet matte-glass UI, useful built-in tools, and privacy protections enabled by default.

- **No browser-project analytics**. Websites, selected network services, updates, extensions and AI can contact their own providers; see [PRIVACY.md](PRIVACY.md).
- **Beautiful by default** — 5 dark themes, 17 accent colours, 20 static (including seasonal) and 11 live wallpapers.
- **Useful new tab** — draggable widgets (including DeepTiz AI Q&A) with collision physics, 3 visual styles, previews, and per-widget toggles.
- **Firefox-grade workflows** — bookmarks toolbar with folders, nested folders, separators, inline rename and drag ghost; Firefox-style downloads panel; tab folders and pinned tabs.
- **Power tools, no clutter** — command palette (Ctrl+K), Split View, screenshots, PDF export, view source, and DevTools.
- **Speaks your language** — 28 interface languages. First run follows the supported primary OS language or falls back to English; an existing manual language choice is preserved.
- **Personal** — 15 OFL font families (see [FONT_LICENSES.md](FONT_LICENSES.md)), typing animations and key sounds, adjustable smooth scrolling and a new-tab search-engine picker.
- **Open source** — GPL-3.0-or-later, source builds with CMake, Linux/Windows CI and automated tests.

## AI Disclosure

DeepTiz Browser is an **AI-assisted, non-coder-maintained** open-source project:

- The code, UI design, tests, packaging, CI workflows, media, and documentation were produced with AI coding agents.
- The repository owner **TIZZ13 is not a programmer and does not write code manually**; tasks are described, reviewed, tested in daily use, and iterated together with AI.
- AI-generated code is not guaranteed to be bug-free or secure. Reviews, independent audits, bug reports, and pull requests from experienced developers are very welcome.
- Full statement: [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## What's new in 1.2.12 — Hotfix

- Fresh Windows profiles respect a configured system proxy; existing user choices are preserved.
- Matching NSS modules repair mixed-runtime HTTPS failures in bundled Linux packages. Tracking removal preserves encoded non-tracking URL parameters; local diagnostics distinguish offline, DNS, proxy and certificate failures without bypassing certificate checks.
- New Tab widgets adapt to resized, maximized, restored and fullscreen windows without overwriting the saved layout. AI input alignment, reading-mode transitions and collision handling are repaired.
- The existing updater and all 28 interface languages remain. Exact package verification, limitations, SHA-256 and test links accompany [release 1.2.12](https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.12).

## What's new in 1.2.11

- Quiet, concrete tab and bookmark updates on New Tab, without forced reloads, pop-ups or waking sleeping tabs.
- DeepTiz AI: a ninth widget with attachments up to 20 MiB, expanded reading and answer/code copy, and local context. Online answers come from Gemini-powered Google Search AI Overview / AI Mode; image handling may contact external providers. This is not an independently trained model.
- Local login and password manager (Ctrl+Shift+L), consent-based saving, OS-protected storage and autofill for eligible HTTPS forms.
- Smooth bookmark-link/nested-folder reordering, safe free-start-tab reuse, four-corner widget resizing, 17 accents and five refreshed static/live wallpaper pairs.
- First run follows the supported primary OS language or falls back to English; verified Linux HTTP/HTTPS default associations and a Windows guide with confirmation in Windows Settings.
- Startup/shutdown and clear-glass search-history/Escape fixes, targeted filter/icon/attachment optimizations, update validation and packaging improvements.

See the [bilingual 1.2.11 release notes](.github/release-notes/v1.2.11.md). Earlier versions are documented in [CHANGELOG.md](CHANGELOG.md) and the [release archive](https://github.com/TIZZ13/DeepTiz-Browser/releases). Actual platform/format support depends on verification of the published packages.

## Screenshots

Illustrative interface screenshots; individual elements may differ from the latest build.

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
- 5 dark themes (**Abyss, Midnight, Slate, Ocean, Carbon**) and 17 muted accent colours.
- **Static wallpapers**: 20 built-in SVG scenes (8 landscapes, 8 gradients/abstract, 4 seasonal), custom image up to 30 MB, or no wallpaper.
- **Live wallpapers**: 11 options including seasonal scenes; pause when hidden and respect animation/reduced-motion settings.
- **New-tab widgets**: Clock, Calendar, Quote, Day progress, Focus timer, Stopwatch, Note, New Year countdown, and DeepTiz AI. AI uses Google Search AI; local dialogue is stored separately from site history. Data handling and clearing are described in [PRIVACY.md](PRIVACY.md).
  - 3 styles: **DeepTiz** (matte dark glass), **Apple Glass** (light frosted glass), **Minimal**.
  - Drag & drop with translucent ghost, collision blocking, bounce feedback, keyboard nudging, and saved layout/size.
  - Enable/disable individual widgets; live previews in Settings → Appearance → New tab.
- **Font picker** (15 reviewed OFL families) in browser UI, internal pages and supported website fields; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for each asset’s redistribution status.
- **Typing animations & key sounds**: 5 animation styles and 5 key sounds, adjustable volume; supported browser and website text fields (custom controls may differ).
- **Startup splash:** time-of-day greeting and animated scenery; click/Esc skips it. Actual startup duration depends on the system.
- **First-run onboarding**: six slides covering features, shortcuts, privacy, the supported primary OS language (English fallback), and an offer to choose the default browser. Optional quick setup follows; existing manual language selection is preserved.

### Browsing
- **Command palette** (`Ctrl+K` / `Ctrl+Shift+P`): search open tabs, bookmarks, history, browser actions, URLs, and Google/Yandex queries; keyboard-driven.
- **Split View**: two tabs side by side with a draggable divider, smooth reveal, click-to-focus panes; close with `Alt+Ctrl+U`.
- **Tabs**: tab folders, inline rename, pin/unpin (Essentials), drag with ghost, middle-click close, reopen closed tab, vertical sidebar mode.
- **Bookmarks toolbar like Firefox**: folders and nested folders, separators `|`, insert separator before/after any item, rename, move to folder, drag & drop; bookmarks open in a new tab.
- **Bookmarks page** with search and quick actions; **history page** with search and grouping; **downloads page** with search, type badges, file scanning, pause/resume/cancel/remove.
- **Firefox-style downloads panel**: click the download button in the toolbar; progress indicator right on the button; auto-opens when a download starts; smooth fade/slide open and close.
- **Address bar suggestions** from history and bookmarks via `QCompleter`.
- **Search engine picker** directly in the new-tab search bar (Google/Yandex) with a dropdown; magnifier button submits. The search engine can be changed in Settings → Search too.
- **Zoom**: `Ctrl+=` / `Ctrl+-` / `Ctrl+0`, and `Ctrl+wheel` with a Firefox-style percentage pill.
- **Fonts, scrolling & animations**: smooth wheel scrolling with 25–300% sensitivity; actual frame rate depends on hardware and page.
- **Tooling**: page screenshot (`Ctrl+Shift+S`), save as PDF, view source (`Ctrl+U`), DevTools (`F12` / `Ctrl+Shift+I`), command palette, export/import bookmarks (Netscape HTML / JSON) and settings (JSON).
- **Startup behavior**: new tab, homepage, or restore session; session auto-saves every 20 seconds and on close.

### Privacy & Security
- Local password manager (`Ctrl+Shift+L`): consent-based saving, exact HTTPS-origin autofill, OS-protected storage (Secret Service / DPAPI), no plaintext fallback or private-window filling.
- **No browser-project analytics.** Startup flags limit Chromium metrics, crash reporting and several background services. This does not guarantee absence of all network traffic; disabled components are not a replacement for Google Safe Browsing. See [PRIVACY.md](PRIVACY.md).
- Built-in ad/tracker blocker: hosts list, EasyList/EasyPrivacy/PGL/hosts lists (optional update), Adblock Plus network rules (`$third-party`, `$domain`, resource types, exceptions), custom filters.
- HTTPS-only mode, tracking-parameter stripping, Referer trimming, DNT & Sec-GPC, hyperlink audit blocking, DNS prefetch toggle, DoH (automatic by default with system fallback, or explicit Quad9/Cloudflare/Mullvad/custom), proxy modes (HTTP/SOCKS5).
- Anti-fingerprinting: deterministic Canvas/Audio noise, WebGL/navigator normalization, UTC timezone, WebRTC disabled.
- Strict internal pages: isolated `deeptiz://` scheme, strict CSP, and a `QWebChannel` bridge that validates the calling page and window on every RPC.
- Local heuristic download scanner (PE/ELF/Mach-O signatures, double extensions, MIME mismatch, Office VBA macros, active PDF content, suspicious scripts, EICAR). No file is uploaded.
- Private windows use an isolated off-the-record profile; optional clear-on-exit; per-site adblock/JS switches.
- Cookies are not bundled or shared between users. Compatibility exceptions may help sign-in and challenges, but CAPTCHA and account access are not guaranteed. Firefox cookie import is manual.
- One-click **local** import of the user's own Google/Yandex cookies from an installed Firefox (Windows & Linux paths); files never leave the device. Only Google/YouTube, Yandex-owned and captcha/challenge domains are exempt from third-party cookie blocking so sign-in and captcha verification work.

### Extensions
- Install `.crx`/`.zip` packages or extensions by Chrome Web Store link/ID; manage them from the Chrome-like puzzle menu, pin them to the toolbar, open popups/options pages.
- Extension pages load from `deeptiz://<extension-id>/...` with correct MIME types, icons, `_locales` manifest localization and `chrome.i18n.getMessage`.
- Background service workers/pages run in a dedicated runtime with `chrome.runtime` messaging, persistent `chrome.storage.local` (`storage.sync` and `storage.session` behave as local-only aliases — there is no Google sync), `chrome.alarms` timers, `chrome.i18n`, and a native `fetch` bridge from extension pages without CORS blocking.
- Some extensions using PAC through `chrome.proxy.settings` are supported; provider/account availability and compatibility can change.
- `chrome.tabs`, `chrome.windows` and `chrome.scripting` now provide real browser functionality: tab/window listing, creation, updates, removal, navigation, content-script messaging, `executeScript` (`func`/`files`/`args`), CSS injection/removal and basic tab/window events. Some methods remain partial (top frame only, polling-based events, no tab groups/zoom/capture APIs; see [docs/EXTENSIONS.md](docs/EXTENSIONS.md)).
- Other compatibility APIs are still minimal shims or no-op stubs rather than full Chrome implementations: `chrome.webRequest`, `chrome.declarativeNetRequest`, `chrome.contextMenus`, `chrome.notifications`, `chrome.history`, `chrome.bookmarks`, `chrome.downloads`, `chrome.privacy`, `chrome.browsingData` and `chrome.webNavigation` are incomplete or placeholders. Extension code is trusted local code (it can make arbitrary network requests via the fetch bridge and use the local PAC proxy); install only extensions you trust.
- Not implemented: native messaging, full Chrome blocking `webRequest`/header rewriting, dynamic `declarativeNetRequest` rule engines, `chrome.identity`/OAuth, `chrome.cookies`, offscreen documents, devtools/side panel APIs, `scripting.registerContentScripts` and some Chrome-only internals. The Extensions UI reports unsupported capabilities accurately (background pages, proxy, alarms, tabs, windows and scripting are supported and not flagged).

### Localization
- **28 languages**: English, Русский, Қазақша, Беларуская, Português, Deutsch, Українська, Español, Français, Italiano, Polski, Türkçe, 中文, 日本語, 한국어, العربية, हिन्दी, Bahasa Indonesia, Nederlands, Svenska, Čeština, Română, Eesti, Latviešu, Lietuvių, Tiếng Việt, فارسی, עברית.
- Language names are always shown in their native language. Select the language on the language-selection onboarding slide or in **Settings → Appearance → Browser language**. Applies live to pages, widgets, menus, and tooltips.

## Install DeepTiz Browser 1.2.12

Download from [the 1.2.12 release page](https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.12). Check the attached `SHA256SUMS` before running a file; SHA-256 verifies integrity, not the publisher's identity. On Linux, run `sha256sum --check --ignore-missing SHA256SUMS`; on Windows, use `Get-FileHash -Algorithm SHA256 <filename>` in PowerShell.

### Windows x64

Qt 6.12 supports Windows 10 version 1809 or later and Windows 11 x86-64. [Previous 1.2.11 hosted Windows x64 CI](https://github.com/TIZZ13/DeepTiz-Browser/actions/runs/52706532362) passed CTest 2/2, real extracted ZIP launch, installed Setup launch, JavaScript fixture and system-runtime checks; a physical Windows 10/11 machine has not yet been tested.

- `DeepTiz-Browser-1.2.12-win64-setup.exe` — standard installer and Start Menu shortcut.
- `DeepTiz-Browser-1.2.12-win64.zip` — extract the complete ZIP into a new directory and run `deeptiz-browser.exe` (do not run it directly inside the ZIP).

Both require the current supported **Microsoft Visual C++ v14 Redistributable (x64), 14.52.37025+**. If it is not already present or is too old, install it directly from [Microsoft's official instructions](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-180) ([official x64 download](https://aka.ms/vc14/vc_redist.x64.exe)). The package does not redistribute or automatically install Microsoft's prerequisite. The app installer is unsigned; verify its checksum. Close any running DeepTiz instance before upgrading and do not run two versions on the same profile.

### Linux x86-64

Choose the format appropriate for your distribution. The bundled direct DEB/AppImage runtime was built on Ubuntu 24.04 (glibc 2.39); the DEB declares libc6 >= 2.38. Older systems are not guaranteed. Flatpak instead uses its shared runtime. [Previous 1.2.11 Linux CI](https://github.com/TIZZ13/DeepTiz-Browser/actions/runs/52712269396) passed CTest 3/3 and real browser launches from AppImage, installed DEB (launcher and direct executable), and extracted native tar with the matching Qt/KDE SDK on Ubuntu 24.04 x86-64. Clean signed Debian 13 installation and ordinary-user launch also passed; a seeded competing default was successfully changed to DeepTiz for HTTP and HTTPS in both DEB entry points and AppImage extraction fallback. Synthetic VP9/Opus video decoded 20 frames; packaged H.264/AAC remained unsupported. The binary's ELF ISA is x86-64 baseline, not a physical older-CPU test. Native and bundled runtimes have different dependencies; do not force installation or replace the distribution's Qt libraries. No guarantee is made for every distribution, CPU, display driver or desktop environment.

- **Debian/Ubuntu package** `DeepTiz-Browser-1.2.12-linux-amd64.deb`:

```bash
sudo apt install ./DeepTiz-Browser-1.2.12-linux-amd64.deb
```

- **AppImage** `DeepTiz-Browser-1.2.12-linux-x64.AppImage`:

```bash
chmod +x ./DeepTiz-Browser-1.2.12-linux-x64.AppImage
./DeepTiz-Browser-1.2.12-linux-x64.AppImage
```

AppImage requires compatible host graphics, SQLite (libsqlite3.so.0) and NSPR runtime libraries.

Use a compatible Linux system with its usual graphics and sandbox support; do not disable the browser sandbox to work around an incompatible environment.

- **Flatpak** `DeepTiz-Browser-1.2.12-linux-x64.flatpak`:

```bash
flatpak install --user --bundle ./DeepTiz-Browser-1.2.12-linux-x64.flatpak
flatpak run --user io.github.tizz13.DeepTizBrowser
```

The required shared Flatpak runtime is `org.kde.Platform/x86_64/6.11` from the official Flathub repository; install it through Flatpak if needed. The previous 1.2.11 standalone Flatpak bundle was installed and actually launched on the Ubuntu hosted runner using the shared KDE 6.11 runtime and the packaged exact Qt 6.12.1 / Qt WebEngine 6.140.1. The in-app update route was disabled as expected; install newer Flatpak bundles manually.

- **Native portable archive** `DeepTiz-Browser-1.2.12-linux-x64.tar.gz` — requires compatible system Qt 6.12.1+ and Qt WebEngine 6.140.1+, platform modules, KF6WindowSystem, libsecret, xdg-utils and related libraries. It does not install or bundle the Qt runtime. For a separate trial profile:

```bash
trial="$HOME/.local/opt/deeptiz-1.2.12-trial"
mkdir -p "$trial" "$trial/profile-home"
tar -xzf ./DeepTiz-Browser-1.2.12-linux-x64.tar.gz -C "$trial"
HOME="$trial/profile-home" \
XDG_CONFIG_HOME="$trial/profile-home/.config" \
XDG_DATA_HOME="$trial/profile-home/.local/share" \
XDG_CACHE_HOME="$trial/profile-home/.cache" \
"$trial/usr/bin/deeptiz-browser"
```

- **Optional Arch/CachyOS-specific builds**, only if attached: native `deeptiz-browser-1.2.11-1-x86_64.pkg.tar.zst` (`sudo pacman -U ./deeptiz-browser-1.2.11-1-x86_64.pkg.tar.zst`) and archived `DeepTiz-Browser-1.2.11-arch-x64.tar.gz`. These use a compatible system Qt; they are not cross-distribution archives. The Arch-specific tar has a distinct manual-download name so the older updater cannot select it instead of the canonical portable Linux tar. These optional files belong to the previous 1.2.11 release.

### Updates, media and corresponding sources

The existing in-app updater is unchanged. For compatible installations it checks the stable release and verifies file checksums; Windows uses Setup, AppImage uses its matching AppImage, system Linux packages use the DEB route, and the portable Linux route updates the executable only (the matching system runtime must already be present). Standalone Flatpak bundles update by installing the newer bundle. An actual published 1.2.10 installation selected and installed the final 1.2.11 Setup via a local test endpoint, preserved a synthetic bookmark/profile marker, and matched every one of 113 payload files. Automatic reopening was not observed within the 15-second check; manually open DeepTiz again if needed. A separate test of the actual published 1.2.10 portable Linux updater with the verified 1.2.11 native Arch archive under the canonical filename replaced the old executable with the expected SHA-256 and exited cleanly. Automatic reopening was not observed within 14 seconds in two trials; a manual launch of 1.2.11 passed. The old DEB and AppImage selectors chose their corresponding names in controlled route tests; these were not full end-to-end upgrades of those packages.

The official Qt WebEngine runtime in bundled packages has proprietary H.264/AAC support disabled. Sites requiring those codecs or DRM may not work. Native system-runtime builds depend on the user's actual Qt/WebEngine codec configuration. The public release includes 15 reviewed OFL font families; old Terraria and Minecraft Rus font preferences map to Caveat and Pixelify Sans (see [FONT_LICENSES.md](FONT_LICENSES.md)).

The exact unchanged corresponding third-party source archive is retained in [release 1.2.11](https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.11). Revised 1.2.12 rebuilding instructions, manifest and packaging recipes accompany the hotfix: `DeepTiz-Browser-1.2.11-third-party-sources.tar`, `QT-6.12.1-WebEngine-6.140.1-SOURCE-LICENSE-TEXTS.zip`, `DeepTiz-Browser-1.2.12-packaging-recipes.zip`, `THIRD-PARTY-SOURCE-MANIFEST.sha256` and `THIRD-PARTY-SOURCE-REBUILD.md`. These are for reviewing, rebuilding and replacing libraries; they are not additional installers required to run the browser. Review the packaged runtime notices and exact release verification report. The project is AI-assisted and has not received an independent security audit.

## Build from Source

Requirements:
- CMake ≥ 3.21, Ninja, C++20 compiler
- Qt 6.12+ with **Widgets, WebEngineWidgets, WebEngineCore, WebChannel, Qml, Svg, Network, Concurrent, Sql**
- Linux only: `pkg-config`, libsecret-1 development headers (`libsecret-1-dev` on Debian/Ubuntu), `xdg-utils` for association tests; `KF6WindowSystem` optional (for KDE blur/contrast); without it the app still builds and runs.
- Windows: Visual Studio 2022 x64 with Qt 6 MSVC 2022 x64 + `qtwebengine` module.

### Linux
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDEEPTIZ_BUILD_TESTS=ON -DDEEPTIZ_NATIVE_OPTIMIZATIONS=OFF
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/deeptiz-browser
```
Package:
```bash
BUILD_DIR=build DIST_DIR=dist ./packaging/linux/package.sh
# dist/DeepTiz-Browser-1.2.12-linux-x64.tar.gz
# dist/DeepTiz-Browser-1.2.12-linux-amd64.deb

# Developer example: rebuild the runtime and verify linked-library rights first; for exact released packaging see the attached source/rebuild instructions.
./packaging/linux/appimage.sh --verify-runtime
BUILD_DIR=build DIST_DIR=dist ./packaging/linux/appimage.sh
# dist/DeepTiz-Browser-1.2.12-linux-x64.AppImage

# Legacy developer Flatpak example; the released current-WebEngine package uses the verified reproducible recipe attached to the release.
flatpak-builder --user --force-clean --disable-rofiles-fuse --default-branch=stable \
  --repo=flatpak-repo build-flatpak packaging/flatpak/io.github.tizz13.DeepTizBrowser.yml
flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
  flatpak-repo dist/DeepTiz-Browser-1.2.12-linux-x64.flatpak \
  io.github.tizz13.DeepTizBrowser stable
```

### Windows
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.12.1\msvc2022_64" -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
pwsh packaging/windows/package.ps1 -BuildDir build -Configuration Release
```
The developer script runs `windeployqt` and creates a base `dist/DeepTiz-Browser-1.2.12-win64.zip`. Released packages use the reviewed packaging recipe, runtime prerequisites and corresponding-source notices attached to the release. The Inno Setup script `packaging/windows/deeptiz.iss` builds the `.exe` installer (Start Menu + Desktop shortcut).

### Continuous Integration & Releases
- `.github/workflows/ci.yml`: Linux/Windows source builds and tests; no automatically distributed binaries.
- `.github/workflows/release.yml`: manual source/build/test verification only, with no asset upload or release publication. Verified assets are published by a separate explicit maintainer action.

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
packaging/         Linux (.deb/tar.gz/AppImage/Flatpak) and Windows (windeployqt/Inno Setup) packaging
resources/
  pages/           internal deeptiz:// pages (newtab, settings, history, bookmarks, downloads, welcome, setup, error)
  scripts/         typingfx.js, livewall.js, widgets.js, fontfx.js, i18n/<lang>.js, stealth/antifp
  i18n/            per-language dictionaries (meta.json + <lang>.json), generated by tools/build_i18n.py
  fonts/           TTF/WOFF2 font files; redistribution verification and notices required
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
- **Linux**: `~/.config/deeptiz-browser/` (settings, bookmarks, history, local AI data, favicons) and `~/.local/share/deeptiz-browser/` (profile, filters, data/cache). Passwords use the system Secret Service.
- **Windows**: `%APPDATA%\DeepTiz Browser\` and `%LOCALAPPDATA%\DeepTiz Browser\`.
- **Flatpak**: `~/.var/app/io.github.tizz13.DeepTizBrowser/` (`config/deeptiz-browser/` and `data/deeptiz-browser/`).

## Extensions, updates and security

- **Extensions.** In **Settings → Extensions** you can install `.crx`/`.zip` packages or paste a Chrome Web Store link/ID. Popups, options pages, icons, manifest localization, content scripts/CSS, background pages, runtime messaging, `storage.local` (local-only sync/session aliases), alarms, i18n, native fetch bridge and `chrome.proxy` PAC routing are supported. `chrome.tabs` (`query/get/create/update/remove/reload/goBack/goForward/sendMessage/executeScript` and basic events), `chrome.windows` (`getAll/getCurrent/getLastFocused/get/create/update/remove` and basic events) and `chrome.scripting` (`executeScript/insertCSS/removeCSS`) now perform real browser actions in the top frame; `webRequest`/`declarativeNetRequest`/`contextMenus`/`notifications`/`history`/`bookmarks`/`downloads`/`privacy` remain incomplete shims or stubs. Native messaging, identity, cookies, offscreen and devtools APIs are not implemented. See [docs/EXTENSIONS.md](docs/EXTENSIONS.md) and [PRIVACY.md](PRIVACY.md) for the exact scope.
- **Automatic updates and release verification.** GitHub release checks can be disabled in Settings → About. The updater verifies SHA-256 against `SHA256SUMS`, plus Windows Authenticode when signed. Verify signatures and provenance for each actual asset when available. Standalone Flatpak bundles update by installing a newer downloaded bundle. See [docs/CODE_SIGNING.md](docs/CODE_SIGNING.md).
- Qt WebEngine may lag current upstream Chromium. Native CI pins Qt in `.github/qt-version`; Flatpak uses its own runtime. Engine updates depend on Qt/Flathub; see [docs/UPSTREAM_UPDATES.md](docs/UPSTREAM_UPDATES.md).
- **Farbling and compatibility.** Local Canvas/WebGL/Audio noise and normalization reduce some fingerprinting signals; they do not guarantee unlinkability or anonymity. Some sites are exempt for compatibility.

## Known Limitations
- **Early-stage, AI-assisted project:** first public release December 2026, single non-coder maintainer directing AI agents, no independent security audit yet. Treat it as an early-beta browser: keep backups, test before relying on it for sensitive work, and review code or extensions if you need assurance.
- **Trust model:** verify the actual asset signature and provenance if present; SHA-256 from the same GitHub release is an integrity check, not independent publisher identity. Review the source and build provenance for greater assurance. Unsigned binaries may trigger SmartScreen.
- Qt WebEngine may lag current upstream Chromium. Native CI pins Qt in `.github/qt-version`; Flatpak uses its own runtime. Engine updates depend on Qt/Flathub; see [docs/UPSTREAM_UPDATES.md](docs/UPSTREAM_UPDATES.md).
- **DRM-protected streaming (Widevine)** is not bundled by Qt WebEngine — Netflix, Spotify and similar DRM services will not play.
- **Chrome extension compatibility is broad but incomplete:** native messaging, full blocking `webRequest`/header rewriting, dynamic `declarativeNetRequest` rule engines, `chrome.identity` OAuth, `chrome.cookies`, offscreen documents, devtools/side panel and some Chrome-only APIs are not implemented; other APIs (`webRequest`, `declarativeNetRequest`, `contextMenus`, `notifications`, `history`, `bookmarks`, `downloads`, `privacy`, `browsingData`) remain partial shims or no-op stubs. `chrome.tabs`, `chrome.windows` and `chrome.scripting` have working core methods but limit scripting/messaging to the top frame, poll events (~400 ms) and do not implement every Chrome method. Extensions are trusted local code with network/PAC privileges — install only extensions you trust.
- **Cross-device sync and a dedicated webpage reader mode** are not implemented. A local OS-protected password manager is available, subject to keyring and form support.
- Public 1.2.11 excludes Andy Bold/Terraria and Minecraft Rus; see FONT_LICENSES.md for remaining families and bundled license notices.
- Standalone GitHub Flatpak bundles update by downloading a new bundle (`flatpak install --user --or-update`); `flatpak update` updates runtimes and applications with a configured remote. In-app updates are not used in Flatpak.
- Captcha providers can still change their verification heuristics; if a site refuses a captcha, try a private window or clear site cookies for that search engine.
- Localizations beyond English/Russian/German major terms benefit from native-speaker review — PRs welcome!

## Contributing
Issues and pull requests are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) and the [Code of Conduct](CODE_OF_CONDUCT.md) first. For security issues, follow [SECURITY.md](SECURITY.md) instead of opening a public issue.

## License
DeepTiz Browser is free software licensed under the **GNU General Public License v3.0 or later** — see [LICENSE](LICENSE). Third-party components retain their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<p align="center"><sub>Built with Qt 6 WebEngine, C++20, and care for calm software · © 2026 TIZZ13</sub></p>
