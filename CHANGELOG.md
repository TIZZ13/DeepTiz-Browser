# Changelog

All notable changes to DeepTiz Browser are documented here. Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added
- Extensions manager: install `.crx`/`.zip` packages or extensions from Chrome Web Store links/IDs; content scripts and CSS run in an isolated world with basic `chrome.runtime`/`chrome.storage` compatibility. Unsupported Chrome APIs are reported in the UI.
- Automatic update manager: checks GitHub Releases in the background (toggle in Settings → About), verifies `SHA256SUMS` and Windows Authenticode signatures, and can install/restart updates on Windows and Linux.
- Farble anti-fingerprinting: deterministic per-session, per-site micro-noise for Canvas (including crops and `toDataURL`/`toBlob`), WebGL `readPixels`, and AudioContext buffers without accumulating changes.
- Settings UI panels for Extensions and Updates; CLI `--install-extension <path>` for installing local `.crx`/`.zip` packages.

### Security
- Weekly upstream security workflow (`.github/workflows/upstream-security.yml`) checks the latest Qt 6.8 LTS (Chromium) patch via `tools/check_qt_update.py` and opens a PR with `.github/qt-version` updated; CI/release read the pinned Qt version from that file.
- Release pipeline generates `SHA256SUMS` and optional GPG signatures for Linux assets, and supports Authenticode signing for Windows binaries/installer via repository secrets.

### Changed
- Memory optimization for low-RAM systems (2 GB and above): localized resources are split per language and loaded on demand, saving ~35–40 MB in each internal page renderer; C++ no longer keeps all 28 translation dictionaries in memory.
- Adaptive Chromium memory limits for low-memory machines: renderer process limit and V8 heap cap scale with total RAM; background tabs are unloaded faster (30–60 s on 2–4 GB systems, down to 15 s under memory pressure) while preserving the existing tab restore behavior.
- Filter rules no longer keep the original source line for every rule; favicon cache is reduced to 4 MB on systems up to 4 GB RAM.
- Minimum RAM requirement lowered from 4 GB (8 GB recommended) to 2 GB in documentation.

## [1.0.0] — 2026-12-20

First public release for Linux and Windows 10/11.

> **Project transparency:** DeepTiz Browser is an AI-assisted project. Code, UI, documentation, translations, tests, and media were created with AI coding agents. The author/maintainer (TIZZ13) is not a programmer and does not write code manually. See [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

### Added
- Standalone Qt 6 WebEngine browser with matte liquid-glass UI, 5 dark themes, and 7 muted accents.
- Static wallpapers (8 SVG landscapes + custom images) and 7 smooth live Canvas wallpapers.
- New-tab widgets: Clock, Calendar, Quote, Day progress, Focus timer, Stopwatch, Note, New Year countdown; 3 styles, drag & drop with collision bounce, per-widget toggles and previews, saved layouts.
- Command palette (`Ctrl+K`), Split View (`Alt+Ctrl+U`), pinned tabs, tab folders, rename.
- Firefox-style bookmarks toolbar (folders, nested folders, separators, rename, drag ghost) and downloads panel with progress on toolbar button.
- 28 interface languages (English default) with onboarding language picker and Settings card; live switching.
- 17 selectable fonts (Terraria, Minecraft, Inter, etc.) normalized to consistent size across UI, pages, widgets, and websites.
- Typing animations (5 styles), synthesized key sounds (5 packs), smooth scrolling, wheel sensitivity, `Ctrl+wheel` zoom pill, new-tab search-engine picker.
- Startup splash with time-of-day greeting and first-run onboarding.
- Privacy suite: ad/tracker blocker, HTTPS-only, anti-fingerprinting, WebRTC off, DoH/proxy, zero telemetry, Firefox cookie import, local download scanner.
- Tools: screenshot, PDF export, view source, DevTools; export/import bookmarks (Netscape HTML/JSON) and settings (JSON); address bar suggestions; session autosave.
- Tests (`ctest`), Linux `.deb`/`.tar.gz` packaging, Windows `windeployqt` zip + Inno Setup installer, GitHub Actions CI and release workflows.

### Known limitations
- Windows binaries are built by GitHub Actions with Qt 6.8 MSVC 2022 x64 + WebEngine.
- DRM/Widevine is not bundled by Qt WebEngine.
- Extensions, cross-device sync, reader mode, and a password manager are planned for future releases.
- Some locale translations beyond major terms may benefit from native-speaker review.

[1.0.0]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.0.0
