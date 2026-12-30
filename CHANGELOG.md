# Changelog

All notable changes to DeepTiz Browser are documented here. Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [1.2.12] — 2026-12-30 — Hotfix

### Fixed
- Fresh Windows profiles respect an explicitly configured Windows system proxy; an existing user's direct, system, HTTP or SOCKS5 choice remains unchanged.
- Bundled Linux packages include the matching NSS loader/runtime module family from the same package version, preventing mixed-library HTTPS failures.
- Tracking-query removal keeps encoded non-tracking parameters byte-for-byte; local network error diagnostics distinguish offline, DNS, proxy and certificate failures without telemetry or bypassing TLS verification.
- New Tab widgets adapt to compact, maximized, restored and fullscreen window geometry without rewriting the saved layout. AI input font alignment, reading-mode transitions and widget collisions are repaired.

The updater implementation and package selection rules are unchanged. See the release-specific verification evidence for the actual packaged artifacts, environment limitations and checksums.

## [1.2.11] — 2026-12-30

### Added
- Quiet concrete New Tab updates for eligible open public tabs and bookmarks; public GitHub releases/Steam news checks, local comparison elsewhere, configurable, no forced reloads or frozen-tab wakeups.
- DeepTiz AI widget: external Google Search AI answers, supported attachment handling, expanded reading, copying and local dialogue recall. Provider and privacy limits documented in PRIVACY.md.
- Local OS-protected password manager (Ctrl+Shift+L), consent-based saving and eligible HTTPS autofill.
- Smooth reordering of bookmark links and nested folders, four-corner widget resizing, 17 accents (10 added), five refreshed static/live wallpaper pairs and settings navigation improvements.
- First-run OS language with English fallback, verified HTTP/HTTPS Linux default assignment (eligible raw AppImage registration), illustrated Windows manual-confirmation guide.

### Fixed and changed
- Safe reuse of empty start tabs, compatible login-popup/auth callback handling, bounded and acknowledged single-instance IPC, graceful lock/socket cleanup, AppImage supervisor handling.
- Original transparent search-history appearance with an overlap-only mask for shortcut tiles, and native Escape handling on the internal start page.
- Targeted privacy/authorization, extension, download and update validation changes; ad-filter, icon/favicon, address-bar, extension polling and AI attachment optimizations; conditional Linux low-NVIDIA-VRAM software rendering.
- AppImage direct FUSE/extraction runtime, explicit Linux ABI and libsecret dependencies, supported Windows registration metadata; release package compatibility must be verified separately.

See the bilingual [.github/release-notes/v1.2.11.md](.github/release-notes/v1.2.11.md) for all six reviewed formats, the optional native Arch/CachyOS variants, actual hosted Windows/Ubuntu and isolated Debian 13/Flatpak QA, runtime requirements, media and update limitations, and corresponding third-party sources. The supplied native archives use system Qt; the independently reviewed bundled Qt runtime has proprietary H.264/AAC support disabled. The 15 OFL families are retained; legacy Terraria/Minecraft IDs migrate to Caveat/Pixelify Sans. Physical Windows 10/11 and every distribution/CPU are not certified.

## [1.2.10] — 2026-12-24

### Added
- **First-run default-browser prompt:** the welcome tour now has a 6th slide offering to make DeepTiz the default browser (Linux `xdg-settings`/`xdg-mime` with portal fallback, Windows opens default-apps settings) or skip.
- **Post-welcome quick setup page (`deeptiz://setup`):** glass-style first-run page for search engine, protection preset, theme, bookmarks bar, smooth scrolling and compact mode; skipping or finishing marks setup done and opens the new tab.
- **Unit tests and isolated probes** for automatic DoH flags, old-profile migrations, default-browser buttons, onboarding persistence, and clean-profile network defaults.

### Fixed
- **Clean out-of-the-box networking / “Страница недоступна”:** DoH now defaults to Chromium automatic mode (system DNS with DoH when available and safe fallback) instead of a pinned Cloudflare template that fails on networks where that provider is blocked. Existing default profiles migrate automatically; explicit Mullvad/custom choices are preserved; explicit Cloudflare/Quad9/custom options remain available.

## [1.2.9] — 2026-12-24

### Added
- **Search history:** new local search-query history (`config/search_history.json`, max 1000 entries) with case-insensitive deduplication, automatic move-to-front, repeat-count tracking, per-query and global removal, and clearing together with browsing history / clear-on-exit. Private windows never record or show search history.
- **Search-history UI:** transparent glass dropdown under the new-tab search field (recent/matching queries, keyboard ↑/↓/Enter/Esc/Delete, per-row delete on hover; clear action on the History page), search queries included in address-bar suggestions and Ctrl+K command palette, a «Поисковые запросы» tab with search/delete/clear on the History page, Ctrl+Shift+H to open that tab directly, and a query counter in Settings → Data. The welcome/onboarding shortcut and feature lists now mention search history.

## [1.2.8] — 2026-12-24 (intermediate changes; no separate public release)

### Fixed
- **YouTube click/F5 freeze:** removed the `--disable-frame-rate-limit` Chromium flag (kept `--disable-gpu-vsync`), which stalled YouTube's module loader and left the watch page as a 12-character skeleton after reloading; also exempted `/generate_204` connectivity probes from adblock rules (EasyPrivacy's `/generate_204?$image` was blocking `www.youtube.com/generate_204?...`, stalling the player after clicking a video). Verified with isolated profile copies: click playback starts, F5 reload hydrates the full watch page.
- **Protection preset not selected after restart:** privacy presets are now persisted as `privacyPreset` (`standard`/`strict`/`maximum`/`custom`), migrated from existing boolean keys, marked custom when a privacy option changes, and validated; tests added.
- **External app browser login / single instance:** a second launch forwards URLs/arguments to the running instance over a local socket, and external custom-scheme redirects (`mailto:`, `roblox-studio-auth:`) open via the system handler.
- **Cloudflare DoH:** uses the IP endpoint `https://1.1.1.1/dns-query` to avoid DNS bootstrap failures when the system resolver is blocked.
- **Extensions:** real `chrome.tabs` (`query/get/create/update/remove/reload/goBack/goForward/sendMessage/executeScript` plus basic events), `chrome.windows` (`getAll/getCurrent/getLastFocused/get/create/update/remove` plus events, `populate: true`), and `chrome.scripting` (`executeScript` with `func`/`files`/`args`/`world`, `insertCSS`, `removeCSS`); content-script ↔ background messaging and `tabs.sendMessage`; extension fetch bridge UA updated to Chrome 140. Documented the honest support matrix in `docs/EXTENSIONS.md` and `PRIVACY.md`.
- **Telemetry/privacy audit:** audited project telemetry/analytics paths; documented known project-initiated network endpoints (GitHub updates, filter lists, Chrome Web Store, DoH) and the Chromium flags that disable metrics/crash reporting/background networking.

## [1.2.7] — 2026-12-23

### Fixed
- **Single-instance guard:** the app now keeps a lock file in its data directory and, on Linux, also scans other `deeptiz-browser` processes for the same profile (catching older builds that predate the lock). If another instance is running, the new launch exits and tells the user to fully close the old windows/process first. Two concurrent instances sharing one Chromium profile made the new-tab page take ~3.2 s and YouTube pages/video fail to load; reproduced in an isolated test. The message is Russian for Russian UI, English otherwise.
- Retained the 1.2.6 fixes: Cloudflare DoH default with one-time Quad9→Cloudflare migration, HTTPS RR `alpn=h3` enabling HTTP/3/QUIC to googlevideo when TCP TLS is blocked, and removal of inherited `--disable-web-security`.

## [1.2.6] — 2026-12-23

### Fixed
- **YouTube freezing on networks that throttle googlevideo:** Chromium now uses Cloudflare DoH by default (existing Quad9 defaults are migrated once to `https://cloudflare-dns.com/dns-query`). This provides the HTTPS/SVCB DNS record with `alpn=h3`, so Qt WebEngine connects to `googlevideo` over HTTP/3 (QUIC) like Firefox when plain TCP 443 TLS is blocked/throttled by an ISP/DPI. Verified on an isolated real-profile copy: migrated settings play 720p YouTube in real time with 0 dropped frames and receive `videoplayback` HTTP 200 responses where the previous Quad9 setup received none.
- **Strip inherited unsafe flag:** `Settings::applyChromiumFlags` now removes `--disable-web-security` (and `--disable-web-security=...`) tokens from inherited `QTWEBENGINE_CHROMIUM_FLAGS` before appending application flags.

## [1.2.5] — 2026-12-23

### Fixed
- **Restored the v1.2.0 startup order around the splash:** the persistent Qt WebEngine profile/context is again prepared before the window is shown, the window opens the initial tab, and only then the unchanged 1-second splash from 1.2.0 starts. Removed the 1.2.4 60 ms early-window experiment, where Chromium profile/tab initialization could block the UI thread after the splash timer had started and make the animation freeze, skip or jump.
- Deferred local-start work (extension state/content-script wrappers, background extension pages, cookie refresh and external adblock filter reload) now runs after `splashFinished` (or after first page load plus 250 ms / 2 s fallback when the splash is skipped). External start URLs still initialize proxy/VPN extensions before networking.

### Kept
- Lazy `ExtensionManager` loading, refresh on deferred load, cached proxy-extension detection keyed to installed extension manifests, and all 1.2.3 wallpapers and memory/startup improvements.

## [1.2.4] — 2026-12-23

### Changed
- **Restored the original startup splash** (1.0 s animations/outro timing, original click/Esc skip behavior). Shortening it in 1.2.3 was a mistake; the splash was not the cause of slow Windows launches.
- **Native window and splash now appear before heavy engine initialization:** `AppCore` no longer creates `QWebEngineProfile`/`BrowserContext` in its constructor. The window is shown with its splash first, and a 60 ms event-loop timer then creates the persistent context and runs `openInitial()` while the splash is already on screen. External `http(s)` startup URLs still initialize proxy/VPN extensions and filters before page networking; private windows create their private context through the same deferred path.
- **Lazy extension loading:** `ExtensionManager` no longer parses `extensions/state.json` and manifests in its constructor; `ensureLoaded()` loads state once on demand and emits `changed` to refresh content scripts, pinned icons and background pages. On local new-tab/welcome starts this work now happens in deferred startup work after the first page is ready, avoiding construction of multi-megabyte injected script wrappers (including a ~797 KB browsec storage object in the test profile) before the window appears. Extension mutators and UI actions load state automatically.
- **Cached early proxy-extension detection:** the pre-QApplication check that decides whether to reserve a local proxy port now caches its result in `extensions/.proxy-permission`, keyed by installed extension directories and manifest size/mtime, so later cold starts do not parse the full extension state before the window is shown. Frequent storage saves in `state.json` no longer invalidate the cache; installing/removing an extension or changing a manifest does.
- Kept all 1.2.3 improvements: eight static gradient/abstract wallpapers, worker-thread adblock filter reading, lazy font/i18n startup, deferred cookies/background pages/filter reload, and live-wallpaper/extension-cache memory limits.
- Verified with build and unit tests (`ctest` 1/1). Launch timings were measured on isolated Linux/XCB profiles only; Windows behavior is improved structurally (native window appears before profile/context creation and extension parsing) but was not benchmarked on Windows hardware in this environment. Qt WebEngine initialization still takes time and remains multi-process (hundreds of MB RAM; 23 MB is not achievable).

## [1.2.3] — 2026-12-22

### Added
- Eight new static SVG wallpapers in Firefox-style gradient/abstract aesthetics: **Sunset Glow** (warm sunset with glowing sun and plum hills), **Cotton Candy** (pastel lavender/pink/cream mesh gradient), **Midnight Neon** (dark navy with cyan/magenta glow and light beams), **Emerald Mist** (deep teal mountains with mint glow and fog), **Peach Dawn** (soft peach morning with layered hills), **Berry Neon** (magenta/violet abstract ribbons), **Mint Breeze** (fresh aqua waves), and **Lavender Haze** (violet haze and mountains). Registered in the internal asset handler, new-tab wallpaper picker (16 static + 7 live + custom/none), Settings → Appearance, and translated labels for all 28 languages.

### Changed
- **Faster launch and cleanup:** startup splash shortened from 1.0 s to 0.26 s (Esc/Space/click dismisses instantly); for local start pages (new tab, welcome, internal restored tabs) extension background pages, cookie loading and external adblock filter parsing now start ~250 ms after the first page is painted (with a 2 s fallback) instead of competing with the first frame; external start URLs still initialize proxy/VPN extensions and filters immediately before networking.
- **Background-thread adblock loading:** reading and parsing EasyList/EasyPrivacy/PGL/StevenBlack files (~6 MB in the test profile) now happens entirely in a worker thread instead of reading files on the UI thread.
- **Startup micro-optimizations:** font-id normalization no longer loads the default English i18n dictionary (only the selected UI font is registered), and extension background profiles cap memory HTTP cache at 16 MB.
- **Live wallpaper memory/CPU savings:** Canvas live wallpapers now throttle rendering to ~60–70 fps (the browser runs uncapped by default) and cap backing-store resolution at 2560×1600, cutting GPU/canvas memory on high-DPI screens.
- Measured on Linux/XCB with an isolated realistic profile (Browsec + downloaded filter lists + live Sakura wallpaper): new-tab `loadFinished` improved from ~1.10 s to ~0.82 s, and the splash overlay no longer covers the window for a fixed second. Qt WebEngine/Chromium remains multi-process and cannot match 23 MB browsers; realistic sessions still use hundreds of MB, so memory savings are incremental while background tabs remain frozen/unloaded automatically.

## [1.2.2] — 2026-12-22

### Added
- GitHub Actions build provenance attestations for release assets (`actions/attest-build-provenance@v4`) in the release workflow, verifiable with `gh attestation verify <asset> --repo TIZZ13/DeepTiz-Browser`; `SHA256SUMS` remains included. Attestations confirm the CI workflow/repository origin, not maintainer identity or an audit.
- Accurate `PRIVACY.md`, `SECURITY.md`, README, architecture, signing and upstream-update docs: project maturity/no independent audit disclosure, honest unsigned-release and updater trust model, exact extension API scope and limitations, Chromium engine lag, and removal of the false claim that Qt WebEngine cannot run extension background pages/popups.

### Changed
- Qt engine bumped from 6.8.3 (Chromium 122) to **Qt 6.12.1 WebEngine (Chromium 140)** in `.github/qt-version`, CI/release builds and docs; local Linux/Windows builds verified on 6.12.1. Because `aqtinstall` 3.3.0 does not yet resolve the new Qt 6.12 WebEngine extension repository layout, CI installs base Qt via `install-qt-action` and fetches/verifies the official WebEngine extension archives with `tools/install_qt_webengine.py`.
- Flatpak manifest and release pipeline moved from Flathub `org.kde.Platform` / `org.kde.Sdk` / `io.qt.qtwebengine.BaseApp` 6.8 to **6.11** (the newest BaseApp branch available on Flathub).
- Chromium now starts with `--disable-gpu-vsync --disable-frame-rate-limit` by default so high-refresh displays and games are no longer capped at 60 Hz; set `DEEPTIZ_LOCK_FPS=1` to restore the old vsync/frame-rate cap.
- Extension UI diagnostics no longer falsely report background pages, `chrome.proxy` or `chrome.alarms` as unsupported; remaining unsupported APIs are still reported accurately.

### Fixed
- Pointer Lock (MouseLock) on local pages (`file://`, `deeptiz://`, `localhost` / `127.x` / `::1`) is now granted automatically even when "Автоматически отклонять разрешения" is enabled. Browser games and local tools capture the mouse correctly; other permissions keep the existing policy.

## [1.2.1] — 2026-12-21

### Added
- Vertical tabs panel opacity setting (`verticalTabsOpacity`, 0–100%, default 100%) with a live “Прозрачность панели вкладок” slider in Settings → Appearance → Tabs and panels. The sidebar background opacity is independent of the global panel opacity and looks the same on Windows and Linux.

### Fixed
- Google/YouTube sign-in (“This browser or app may not be secure”): high-entropy client-hint headers (`Sec-CH-UA-Platform-Version`, `Sec-CH-UA-Arch`, `Sec-CH-UA-Bitness`, `Sec-CH-UA-Model`, `Sec-CH-UA-WoW64`, `Sec-CH-UA-Form-Factors`, `Sec-CH-UA-Full-Version-List`) now exactly match the JavaScript `navigator.userAgentData` values; Linux platform-version no longer includes the kernel suffix; fingerprint farbling is skipped on Google account/auth hosts; anti-fingerprinting overrides are wrapped in Proxies so patched native methods still report `[native code]`; removed the broken fake PDF-plugin override that triggered Google's rejection.
- Internal “Страница недоступна” error page on many sites: DoH changed from secure-only to automatic fallback mode (system DNS works if the DoH provider is unavailable/blocked), the local proxy now retries every resolved IPv4/IPv6 address for a host before failing, V8 `--max-old-space-size` heap caps that crashed heavy renderers on low-RAM machines were removed, server HTTP 4xx/5xx pages (Cloudflare challenges, 404, etc.) and aborted navigations are no longer replaced by the internal error page when load-failure signals arrive late.

## [1.2.0] — 2026-12-20 — Hot Fix

### Added
- Drag-and-drop tab reordering for running tabs (horizontal and vertical tab strip) with insertion indicator, animated slide, pinned/folder-aware sibling reordering, context-menu “Move tab left/right” actions, and session order sync.
- Smooth new-tab entrance animation (fade/slide) with animated layout shift of existing tabs.
- “Минимал + Новый год” widget style: festive minimal cards with twinkling garlands, corner Christmas trees, falling snow and warm gold accents.
- Two static New Year wallpapers (`newyear-night.svg`, `winter-fairytale.svg`) and two live Canvas New Year wallpapers (`newyear`, `wintertale`) with snowfall, garlands, fireworks, cabin glow and aurora.
- Startup splash set to 1 second.
- Two more static New Year wallpapers (`newyear-city.svg`, `newyear-lights.svg`) and two more live scenes (`newyearcity`, `fireworks`) — 4 static + 4 live New Year wallpapers total.
- Auto-hiding vertical tabs sidebar: hidden by default, slides in smoothly when hovering the left edge of the browser window and slides out when the pointer leaves; width slider range extended to 44–460 px; compact icon-only tabs when narrow; small close × button appears on tab hover (including icon-only mode) for one-click closing.
- Glass in-browser dropdowns for typing style and typing sound selection (replacing native OS selects).

### Fixed
- Typing animations stopped after ~250 ms because the visibility guard treated the overlay's own transparent `-webkit-text-fill-color` (`dt-typing-on`) as invisible and deactivated the mirror; fixed for settings preview, new-tab search and website inputs; also fixed live typing-style changes in the built-in Settings side panel (its separate web page now receives `__dtTypingSet` updates too).
- Windows 11 Google/YouTube sign-in ("This browser or app may not be secure"): Google rejected the browser because Windows antifingerprinting exposed Linux Mesa WebGL vendor/renderer strings alongside a Windows platform, and Qt 6.8.3 WebEngine reports Chromium 122. WebGL now exposes realistic Windows ANGLE/D3D11 renderers, effective Chrome versions below 140 are normalized to a reduced Chrome 140 UA with realistic `140.0.7339.264` full-version high-entropy client hints, and `Sec-CH-UA-Platform` follows the effective platform. Verified against Google's sign-in flow with a Windows/Chromium-122 UA profile.
- Flash of default settings when loading tabs/settings: internal `deeptiz://` pages now receive the current full state synchronously in HTML (`window.__DT_BOOT_STATE`); `common.js`, newtab and settings apply theme, wallpaper, font, language and control values before first paint, with the async QWebChannel state kept as a live-update fallback.

### Changed
- Windows performance: local proxy only runs when an installed extension declares `proxy` permission; the proxy now runs in its own worker QThread (no UI-thread relaying), extension background pages initialize after the first window is shown, and the blocking startup cookie-load wait was removed. Normal browsing uses Chromium's direct network stack.
- Launch and new-tab speed (Linux and Windows): startup splash reduced from 2.92 s to 0.56 s; fonts register lazily (only the selected UI font instead of all 17); internal page assets are cached per profile; the unused Russian i18n dictionary is skipped; `livewall.js` loads only when a live wallpaper is selected; Windows Inno Setup installer switched from `lzma2/max` to `lzma2/fast` for faster setup.
- Consolidated as a larger Hot Fix release so 1.1.4+ apps update automatically via Check for updates.

## [1.1.6] — 2026-12-20

### Fixed
- Windows 11 performance: the built-in local loopback proxy is now enabled only when an installed extension manifest declares the `proxy` permission (e.g. Browsec VPN); normal browsing uses Chromium's direct network stack without relaying every connection through the Qt-local proxy. Removed the blocking up-to-450 ms cookie-load wait before opening windows, speeding up browser launch.
- Windows Google/YouTube sign-in: Qt 6.8.3 WebEngine uses Chromium 122, which Google rejects with "This browser or app may not be secure" even with realistic client hints. Effective Chrome versions below 140 are now normalized to a modern reduced `Chrome/140.0.0.0` UA with full version `140.0.7339.264` in high-entropy client hints/userAgentData; verified against the Google sign-in flow with a Windows/Chromium-122 UA.

## [1.1.5] — 2026-12-20

### Changed
- Published the consolidated fixes as version 1.1.5 so apps already running 1.1.4 (which include the fixed unsigned-installer updater) detect the update via "Check for updates" and install it automatically. Includes all 1.1.4 fixes: Windows updater accepting unsigned official installers after SHA256SUMS verification, Google/YouTube sign-in realistic full Chrome client hints, and Google AI Mode/Gemini typing input fixes.

## [1.1.4] — 2026-12-20

### Fixed
- Windows automatic update failed with "The installer digital signature is invalid — installation cancelled" because release installers are unsigned while the updater required a valid Authenticode signature. The updater now distinguishes missing signatures from invalid ones: unsigned official installers are accepted after the release `SHA256SUMS` SHA-256 check succeeds, while tampered/invalid signatures are still rejected. Install 1.1.4 manually once if you are on 1.1.3 or older; subsequent updates work in-app.
- Updated `docs/CODE_SIGNING.md` to document the unsigned-installer fallback.
- Google/YouTube sign-in blocked with "This browser or app may not be secure": QtWebEngine exposes a generic reduced Chrome version (`Chrome/140.0.0.0` on Qt 6.12, `Chrome/134.0.0.0` on Qt 6.8.3) and our JS/high-entropy hints mirrored `x.0.0.0` as the full version. The browser now keeps the normal reduced UA string but derives a realistic non-zero full Chrome version for `navigator.userAgentData` and `Sec-CH-UA-Full-Version` client hints, so Google accepts the sign-in flow (verified for both Linux 140 and Windows-style 134 reduced UA).
- Gemini/rich contenteditable prompt input: removed the floating duplicated ghost-glyph typing overlay on `contenteditable` editors (Gemini/Quill), which showed a trail of repeated letters floating above the prompt; also stopped attaching the typing mirror to hidden/off-screen/transparent clipboard textareas used by rich composers such as Google AI Mode, where their top-left rect made typed text appear in the top-left corner of the page. Typing effects remain inline for visible HTML inputs/textareas and key sounds still work everywhere.

## [1.1.3] — 2026-12-20

### Fixed
- Windows tab/page loading slowdown: the built-in local proxy now resolves hostnames asynchronously via `QHostInfo` with a 5-minute DNS cache instead of blocking the UI thread in `QTcpSocket::connectToHost`, and enables `TCP_NODELAY` on client and upstream relay sockets to avoid Nagle/delayed-ACK stalls.
- YouTube/Google account sign-in: removed the automatic Firefox cookie import on first launch (import is manual in Settings only), so a fresh profile no longer starts with mismatched auth cookies; broadened Google/YouTube cookie allowlists and auth-host exceptions; `CookieMismatch` recovery now clears all known Google/YouTube auth cookies and no longer resets its retry counter on every redirect (which could loop forever).
- Fingerprint/compatibility spoofing now exposes the real platform (`Windows`/`Linux`/`macOS`) and actual Chrome version parsed from the User-Agent in `navigator.userAgentData` and `Sec-CH-UA` headers, matching `navigator.userAgent` on Windows and Linux.

## [1.1.2] — 2026-12-20

### Fixed
- AppImage Wayland rendering: bundle the Qt `wayland-graphics-integration-client` plugins (including `libqt-plugin-wayland-egl.so`) that Qt 6.8 ships separately; without them the Wayland platform plugin started with an empty client buffer integration list.

## [1.1.1] — 2026-12-20

### Fixed
- Linux AppImage not starting on systems without FUSE/libfuse2/fusermount: the bundled runtime now uses its built-in extract-and-run path directly, extracting the payload to a temporary directory and launching without a FUSE mount.
- Linux AppImage missing Wayland platform plugins: `libqwayland.so`, `libqwayland-egl.so` and `libqwayland-generic.so` are detected and deployed automatically (along with Qt Wayland shell/decoration plugins and libraries), so Wayland-only sessions work as well as X11/XWayland.
- Linux AppImage now builds on Ubuntu 22.04 (glibc 2.35 baseline instead of 2.38), improving compatibility with Debian 12, Ubuntu 22.04+ and Fedora 36+.
- Flatpak bundle embeds the Flathub runtime repository URL (`--runtime-repo`) so Flatpak can resolve/install the required `org.kde.Platform//6.8` and Qt WebEngine BaseApp runtimes.
- README clarifies Linux installation paths and commands (Flatpak from the download directory, `.deb` only for Debian/Ubuntu, AppImage works without FUSE).

## [1.1.0] — 2026-12-20

### Added
- Chrome-like extensions experience: puzzle toolbar menu, pinned extension buttons, popup/options pages, icons, action titles, manifest localization (`_locales`, `__MSG_*__`), `chrome.i18n.getMessage`, and extension pages served on their own `deeptiz://<id>/...` origin with correct MIME types.
- Extension runtime: background service worker/background pages in hidden WebEngine profiles, `chrome.runtime` messaging between popup/background/pages, `chrome.storage` change broadcasts, native `fetch` bridge for extension pages, and alarms/tabs/permissions/management/scripting/declarativeNetRequest compatibility layers.
- Real proxy/VPN extension support: built-in loopback HTTP proxy with QJSEngine PAC evaluation, DIRECT/HTTP/HTTPS upstream routing, TLS tunnels (`QSslSocket`), Basic auth credentials from extension account storage, endpoint retry and failure caching. Browsec VPN verified changing the external IP in guest mode; premium servers use the signed-in account.
- Automatic update manager: checks GitHub Releases in the background (toggle in Settings → About), verifies `SHA256SUMS` and Windows Authenticode signatures, and can install/restart updates on Windows and Linux. AppImage self-update replaces the file from `$APPIMAGE` atomically; Flatpak installs report that updates are managed via `flatpak update`.
- Linux AppImage packaging (`packaging/linux/appimage.sh`) and Flatpak packaging (`packaging/flatpak/io.github.tizz13.DeepTizBrowser.yml` + desktop/metainfo) with GitHub Release jobs for both; version bumped to 1.1.0.
- Farble anti-fingerprinting: deterministic per-session, per-site micro-noise for Canvas (including crops and `toDataURL`/`toBlob`), WebGL `readPixels`, and AudioContext buffers without accumulating changes.
- Settings UI panels for Extensions and Updates; CLI `--install-extension <path>` for installing local `.crx`/`.zip` packages.
- Unit tests for captcha/challenge URL detection.

### Fixed
- Captcha verification failing after several searches: reCAPTCHA, Cloudflare Turnstile/challenge-platform, hCaptcha, Arkose, GeeTest and SmartCaptcha URLs are detected centrally; their third-party cookies are allowed; request interception leaves challenge frames untouched; antifingerprint/stealth/font/typing scripts skip challenge frames. Persistent cookies survive browser restart (verified).
- Extension popup opening white: root-relative extension resources now resolve correctly under `deeptiz://<id>/...`, popup HTML is served as `text/html`, and manifest/i18n localization works.
- Extension popups were clipped outside the browser window and had square corners: popups and the extensions menu are clamped inside the owner window with 8 px margins, size to content, get a rounded mask/glass frame when square, and leave already-rounded pages untouched.
- Visual settings lag: `Settings::setValue` notifies listeners before saving to disk, `PageBridge::settingsChanged` pushes full state to open pages, new-tab refreshes immediately, and settings apply optimistically (including live range sliders with throttled saves).
- Extension background fetch failed with CORS errors; now bridged through `QNetworkAccessManager` with headers/body/status/response stream and abort support.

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
- Privacy suite: ad/tracker blocker, HTTPS-only, anti-fingerprinting, WebRTC off, DoH/proxy, no browser-project analytics service, Firefox cookie import, local download scanner.
- Tools: screenshot, PDF export, view source, DevTools; export/import bookmarks (Netscape HTML/JSON) and settings (JSON); address bar suggestions; session autosave.
- Tests (`ctest`), Linux `.deb`/`.tar.gz` packaging, Windows `windeployqt` zip + Inno Setup installer, GitHub Actions CI and release workflows.

### Known limitations
- Windows binaries are built by GitHub Actions with Qt 6.8 MSVC 2022 x64 + WebEngine.
- DRM/Widevine is not bundled by Qt WebEngine.
- Extensions, cross-device sync, reader mode, and a password manager are planned for future releases.
- Some locale translations beyond major terms may benefit from native-speaker review.

[1.2.1]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.1
[1.2.0]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.2.0
[1.1.6]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.1.6
[1.1.5]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.1.5
[1.1.4]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.1.4
[1.1.3]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.1.3
[1.1.2]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.1.2
[1.1.1]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.1.1
[1.1.0]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.1.0
[1.0.0]: https://github.com/TIZZ13/DeepTiz-Browser/releases/tag/v1.0.0
