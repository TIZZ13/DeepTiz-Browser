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
  <img alt="Qt" src="https://img.shields.io/badge/Qt-6.12%2B-41CD52">
  <img alt="Telemetry" src="https://img.shields.io/badge/telemetry-none-4a658e">
  <img alt="Languages" src="https://img.shields.io/badge/languages-28-7a6fa8">
  <img alt="AI-assisted" src="https://img.shields.io/badge/AI--assisted-yes-8a63d2">
  <img alt="Non-coder maintainer" src="https://img.shields.io/badge/maintainer-non--coder-f2a65a">
  <img alt="Status" src="https://img.shields.io/badge/status-early%20beta-f2a65a">
  <img alt="Independent audit" src="https://img.shields.io/badge/independent%20audit-not%20yet-critical">
  <img alt="Build provenance" src="https://img.shields.io/badge/build%20provenance-GitHub%20attested-2f6f8f">
</p>

> [!IMPORTANT]
> **AI-assisted project, built by a non-coder.** DeepTiz Browser's code, design, documentation, and translations were created with AI coding agents. The author, [TIZZ13](https://github.com/TIZZ13), does not write code or know how to program — the project is directed, tested, and used by a human, with AI doing the implementation. See [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

> [!NOTE]
> **Early-stage project, first public release December 2026.** There is no independent security audit yet, official prebuilt binaries are currently unsigned (no GPG `.asc` or Windows Authenticode unless optional repository secrets are configured), and some features are intentionally incomplete. Release files include `SHA256SUMS` and GitHub Actions build provenance attestations from 1.2.2 onward. See [Known Limitations](#known-limitations) and [SECURITY.md](SECURITY.md).

<p align="center">
  <img src="docs/media/newtab.png" alt="DeepTiz Browser new tab with live Sakura wallpaper and widgets" width="900">
</p>

<p align="center">
  <img src="docs/media/live-wallpapers.gif" alt="DeepTiz live wallpapers showcase" width="760">
</p>

---

## Why DeepTiz?

DeepTiz Browser is a feature-rich desktop browser with its own interface — not a reskinned Electron wrapper. It pairs the Chromium engine from Qt 6 WebEngine with a quiet matte-glass UI, useful built-in tools, and privacy protections enabled by default.

- **Zero telemetry** — no analytics, counters, crash uploads, or background sync.
- **Beautiful by default** — 5 dark themes, 16 static SVG wallpapers (8 landscapes + 8 gradients/abstract), and 7 real-time animated wallpapers rendered on Canvas.
- **Useful new tab** — draggable widgets with collision physics, 3 visual styles, previews, and per-widget toggles.
- **Firefox-grade workflows** — bookmarks toolbar with folders, nested folders, separators, inline rename and drag ghost; Firefox-style downloads panel; tab folders and pinned tabs.
- **Power tools, no clutter** — command palette (Ctrl+K), Split View, screenshots, PDF export, view source, and DevTools.
- **Speaks your language** — 28 languages with English as the default; switch any time in Settings or during onboarding.
- **Personal** — 17 bundled fonts including Terraria and Minecraft, typing animations and key sounds, smooth wheel scrolling with adjustable sensitivity, and a custom search-engine picker right in the new-tab search bar.
- **Open source** — GPL-3.0-or-later, reproducible CMake builds, Linux + Windows CI, and unit tests.

## AI Disclosure

DeepTiz Browser is an **AI-assisted, non-coder-maintained** open-source project:

- The code, UI design, tests, packaging, CI workflows, media, and documentation were produced with AI coding agents.
- The repository owner **TIZZ13 is not a programmer and does not write code manually**; tasks are described, reviewed, tested in daily use, and iterated together with AI.
- AI-generated code is not guaranteed to be bug-free or secure. Reviews, independent audits, bug reports, and pull requests from experienced developers are very welcome.
- Full statement: [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## What's new in 1.2.10

- **Clean out-of-the-box networking:** DNS-over-HTTPS now defaults to Chromium's automatic mode — system DNS with DoH when available, with safe fallback — instead of a fixed provider. Clean profiles and existing default profiles are migrated automatically; explicit Cloudflare/Mullvad/Quad9/custom choices are preserved. Fixes “Страница недоступна” on clean networks where a pinned DoH provider was blocked.
- **First-run default-browser prompt:** the welcome tour ends with a new slide offering to make DeepTiz Browser the default browser (on Linux via the desktop portal/xdg settings; on Windows it opens the default-apps settings page), plus “Not now”. Existing profiles skip the first-run prompts.
- **Quick setup after welcome:** a new glass-style setup page offers search engine, protection preset, theme, bookmarks bar, smooth scrolling and compact mode before opening the new tab; it can be skipped and is not shown again after completion.

## What's new in 1.2.9

- **Search history:** queries you search from the new tab or address bar are now stored locally in `search_history.json` (up to 1000, deduplicated case-insensitively with repeat counts). History entries can be deleted individually or cleared with browsing history / clear-on-exit; private windows never record or display them.
- **Search-history UI:** a transparent glass dropdown under the new-tab search field shows recent and matching queries (↑/↓/Enter/Esc/Delete, per-row delete on hover); search queries also appear in address-bar suggestions and the Ctrl+K command palette. The History page has a dedicated «Search queries» tab with search, delete and clear, opened directly with Ctrl+Shift+H, and Settings shows the count. The welcome tour lists the shortcut and feature.

## What's new in 1.2.8

- **YouTube click/F5 freeze fixed:** removed the `--disable-frame-rate-limit` Chromium flag that stalled YouTube's module loader after reload, and exempted `/generate_204` probes from adblock rules (EasyPrivacy's generic rule was blocking `www.youtube.com/generate_204?...`). Verified on isolated profile copies: clicking a video starts playback and F5 reloads the full watch page.
- **Protection preset stays selected:** the chosen preset is now persisted explicitly (`privacyPreset`, with migration from existing settings) instead of being recalculated only from individual switches; changing a privacy option marks the preset as custom.
- **External login links & single instance:** a second launch forwards URLs/arguments over a local socket to the running instance, and custom OAuth callback schemes open through the system handler.
- **Cloudflare DoH on 1.1.1.1:** uses the IP endpoint `https://1.1.1.1/dns-query` to avoid bootstrap failures when the system resolver is blocked.
- **Extensions:** functional `chrome.tabs`, `chrome.windows` and `chrome.scripting` (query/get/create/update/remove/reload, executeScript/insertCSS/removeCSS, content-script ↔ background messaging and basic events) with the honest support matrix in `docs/EXTENSIONS.md`. Added a telemetry/privacy audit to `PRIVACY.md`.

## What's new in 1.2.6

- **YouTube freeze fix on throttled networks:** when your ISP/DPI blocks TLS on TCP 443 to `googlevideo` servers, Chromium could not fetch video segments and playback stalled after a few seconds. DeepTiz now uses Cloudflare DoH by default and automatically migrates the old Quad9 default, so it receives the `HTTPS` DNS record (`alpn=h3`) and connects to `googlevideo` over HTTP/3 (QUIC) — the same path Firefox uses. Verified: 720p YouTube playback runs in real time with 0 dropped frames on a profile whose previous Quad9 configuration could not get `videoplayback` responses at all.
- **Safer Chromium flags:** inherited `--disable-web-security` is stripped from `QTWEBENGINE_CHROMIUM_FLAGS` before launching Qt WebEngine.
- **Updating from 1.2.5:** users on 1.2.5 and newer receive 1.2.6 automatically via “Check for updates”.

## What's new in 1.2.5

- **Splash restored to the exact v1.2.0 startup order:** Qt WebEngine profile/context preparation again finishes before the window is shown, then the window opens the initial tab and the original 1-second splash starts, so its animation no longer freezes, skips or jumps on Windows cold starts. The 1.2.4 early-window/60 ms experiment was removed.
- **Heavy extension work still waits:** lazy extension state/content-script loading, background extension pages, cookie refresh and external adblock filter reload are deferred until the splash finishes (or until the first page is ready when the splash is skipped). External start URLs still initialise proxy/VPN extensions before networking. The 1.2.4 lazy-loading and cached proxy-check improvements are kept.
- **Updating from 1.2.4:** users on 1.2.4 and newer receive 1.2.5 automatically via “Check for updates”.

## What's new in 1.2.4

- **Splash screen restored:** the original 1-second splash and its click/Esc skip behavior are back. Shortening it in 1.2.3 was a mistake and did not address slow launches.
- **Window and splash appear before Chromium initialization:** on startup the native browser window and splash are shown first; creating the persistent Qt WebEngine profile/context and running the first page load are kicked off from a short 60 ms event-loop timer while the splash is already on screen. This targets the Windows cold-start feel where the app took time to show anything at all. *(Removed in 1.2.5 because it could make the splash freeze or jump; 1.2.5 restores the v1.2.0 ordering while keeping lazy extensions and the proxy cache.)*
- **Extension state is parsed lazily:** loading `extensions/state.json`, manifests and building content-script wrappers (nearly 800 KB of extension state and several MB of injected script strings in a real profile) is deferred until after the first local page is ready, then refreshes pinned icons, content scripts and background pages. Extension actions still load state immediately.
- **Cached proxy-extension check:** the pre-window check used to reserve the local proxy reads a small cached marker keyed by installed extension directories and manifest stats instead of re-parsing the extension state on every cold start (storage saves no longer invalidate it).
- **Updating from 1.2.3:** users on 1.2.3 and newer receive 1.2.4 automatically via “Check for updates”.

## What's new in 1.2.3

- **8 new static gradient/abstract wallpapers:** Sunset Glow, Cotton Candy, Midnight Neon, Emerald Mist, Peach Dawn, Berry Neon, Mint Breeze and Lavender Haze join the static collection in Settings → Appearance → Wallpapers (labels localized in all 28 languages).
- **Faster launch:** splash overlay cut from 1.0 s to 0.26 s and dismisses instantly on click/Esc; for local start pages extension background pages, cookie loading and external adblock filter file parsing now wait until ~250 ms after the first page is painted (external start URLs still initialize proxy/VPN extensions immediately). Adblock filter files are now read in the worker thread instead of the UI thread, and font-id normalization no longer loads the i18n dictionary at startup.
- **Memory/CPU trims:** live wallpaper Canvas throttles to ~60–70 fps when vsync/frame cap is disabled and caps backing resolution at 2560×1600; extension background profiles cap their in-memory HTTP cache at 16 MB. In an isolated Linux test with Browsec + filter lists + live wallpaper, new-tab load finished in ~0.82 s instead of ~1.1 s. Qt WebEngine is still a multi-process Chromium engine, so total RAM remains hundreds of MB — 23 MB is not achievable with this engine, though idle tabs keep freezing/unloading automatically.
- **Updating from 1.2.2:** users on 1.2.2 and newer receive 1.2.3 automatically via “Check for updates”.

## What's new in 1.2.2

- **Newer Chromium engine:** Linux, Windows and CI builds now use **Qt 6.12.1 WebEngine (Chromium 140)** instead of Qt 6.8.3 (Chromium 122), and Flatpak bundles move to the current Flathub BaseApp/KDE runtime **6.11**. It is a much newer baseline, but still behind the newest upstream Chrome — see Known Limitations.
- **Verifiable release provenance:** every release asset is attested by GitHub Actions build provenance (`actions/attest-build-provenance`). Verify any downloaded file with `gh attestation verify <file> --repo TIZZ13/DeepTiz-Browser`. Attestations prove which repository workflow produced the file; they are not a security audit or proof of maintainer identity. Official binaries remain unsigned unless signing secrets are configured, and `SHA256SUMS` is still included.
- **Pointer Lock on local pages:** local pages and browser games (`file://`, `deeptiz://`, `localhost`/`127.x`/`::1`) are automatically granted MouseLock even when “Автоматически отклонять разрешения” is enabled; other permissions keep the existing policy.
- **Uncapped frame pacing by default:** Chromium now starts with `--disable-gpu-vsync --disable-frame-rate-limit` so high-refresh displays and games are no longer capped to 60 Hz. Set `DEEPTIZ_LOCK_FPS=1` to restore the old vsync/frame-rate cap.
- **Honest docs and extension diagnostics:** PRIVACY.md, SECURITY.md, README, architecture and signing docs now match the implementation and state limitations plainly. The Extensions panel no longer falsely reports background pages, proxy or alarms as unsupported; remaining unsupported APIs are listed accurately and partial compatibility shims are labeled as stubs. The old misleading claim that Qt WebEngine cannot run extension background pages/popups was removed from PRIVACY.md.
- **Updating from 1.2.1:** users on 1.2.1 and newer receive 1.2.2 automatically via “Check for updates”.

## What's new in 1.2.1

- **Google/YouTube sign-in fixed properly:** high-entropy client-hint headers (`Sec-CH-UA-Platform-Version`, `Sec-CH-UA-Full-Version-List`, `Sec-CH-UA-Arch/Bitness/Model/WoW64/Form-Factors`) are now overridden to exactly match the JavaScript `navigator.userAgentData` values (the previous platform-version mismatch and missing Google Chrome brand were flagged by Google), and intrusive fingerprint farbling (timezone/Canvas/WebGL/Audio overrides) is skipped on Google account/auth hosts. Anti-fingerprinting overrides now wrap native functions in Proxies so they still look native to integrity checks, and the broken fake PDF-plugin override that triggered “This browser or app may not be secure” was removed.
- **Vertical tabs opacity setting:** new “Tab panel opacity” slider in Settings → Appearance → Tabs and panels (`verticalTabsOpacity`, 0–100%, default 100%). The sidebar background now has its own opacity independent of other panels and looks the same on Windows and Linux; changes apply live.
- **Many sites showing “Страница недоступна” fixed:** DNS-over-HTTPS now uses automatic fallback mode instead of secure-only (if the DoH provider is blocked/unavailable, system DNS is used), the built-in local proxy tries every resolved IPv4/IPv6 address before failing a connection, aggressive V8 heap-size caps that crashed heavy pages on low-RAM PCs were removed, and the internal error page no longer replaces real server HTTP 4xx/5xx pages (Cloudflare challenges, 404, etc.) or aborted navigations when load-failure signals arrive late.
- **Updating from 1.2.0:** users on 1.2.0 and newer receive 1.2.1 automatically via “Check for updates”.

## What's new in 1.2.0 (Hot Fix)

- **Linux AppImage launch fixes.** The bundled runtime now starts without FUSE/libfuse2/fusermount by using its extract-and-run path automatically (no `--appimage-extract-and-run` needed). The AppImage bundles Qt Wayland platform plugins (`libqwayland-egl`/`libqwayland-generic`/`libqwayland`), shell/decoration plugins and the Wayland EGL client-buffer integration plugins (`wayland-graphics-integration-client`) so Wayland-only desktops work with accelerated rendering, and it is built on Ubuntu 22.04 for a lower glibc requirement (works on Debian 12, Ubuntu 22.04+ and Fedora 36+).
- **Flatpak bundle improvement.** The `.flatpak` embeds the Flathub runtime repository URL so `flatpak install --user ./DeepTiz-Browser-1.2.10-linux-x64.flatpak` can resolve the required KDE/Qt WebEngine runtimes.
- **Gemini prompt input fixed:** removed the floating duplicated ghost-glyph overlay for `contenteditable` rich editors and stopped attaching the typing mirror to hidden/off-screen/transparent clipboard textareas used by rich composers (Google AI Mode, Gemini/Quill). Typing animations stay inline for visible regular inputs and textareas; AI chat/search inputs now show plain native text without floating or top-left duplicated letters.
- **No more flash of default settings:** internal pages now receive their saved state synchronously in the HTML (`window.__DT_BOOT_STATE`), so theme, wallpaper, font, language and settings controls are applied before the first paint instead of flashing defaults while QWebChannel loads.
- **Deeper Windows 11 speedups:** the local proxy (when a VPN/proxy extension is actually installed) now runs on its own worker thread instead of relaying traffic through the UI thread, and extension background pages start after the first window appears. Combined with direct Chromium networking when no proxy extension exists and deferred startup work, launch, tab opening and page loading are much faster.
- **Typing animation fixes:** fixed the typing overlay being deactivated after a quarter-second because the visibility check mistook its own transparent text-fill for an invisible field; typing animations now work again in the settings preview, new-tab search and website inputs, and changing the style live also updates the built-in settings side panel (previously it kept the initial animation). The typing style and sound pickers are now in-browser glass dropdowns instead of native OS menus.
- **Auto-hiding vertical tabs sidebar:** when vertical tabs are enabled, the sidebar now stays hidden and slides in smoothly from the left edge when you hover the left side of the window, hiding again when the pointer leaves. The width slider in Settings → Appearance → Tabs and panels now goes from 44 to 460 px; narrow modes show compact icon tabs, and a small close × button appears on hover in the corner of every tab (including icon-only mode) so tabs can be closed with one click, not only via right-click.
- **More New Year wallpapers:** two more static scenes (Festive City, Holiday Lights) and two more live scenes (Festive City live, New Year Fireworks) join the collection — 4 static + 4 live New Year wallpapers total.
- **Smoother, faster tabs (Hot Fix 1.2.0):** drag running tabs to reorder them left/right (with an insertion indicator, animated slide, and context-menu “Move tab left/right” actions); newly opened tabs slide/fade into the tab strip with an animated layout transition; startup splash is now 1 second.
- **Minimal + New Year widget style:** a festive variant of the Minimal cards with twinkling garlands, corner Christmas trees, falling snow and warm gold borders; opt-in in Settings → Appearance → Widgets.
- **New Year wallpapers:** two static New Year scenes (New Year Night, Winter Fairytale) and two live Canvas scenes (New Year Snowfall, Winter Fairytale live) with snow, garlands, fireworks and aurora.
- **Faster launch, tabs and installer (Hot Fix 1.2.0):** splash shortened from 2.9 s to 0.56 s, only the selected UI font is registered at startup instead of all 17, extension runtime initializes after the first window opens, internal assets are cached per profile, the 127 KB Russian dictionary is skipped on internal pages, `livewall.js` (118 KB) loads only when a live wallpaper is actually selected, and the Windows installer now uses fast LZMA2 compression for much quicker setup.
- **Windows 11 performance:** the loopback local proxy is now started only when an installed extension declares the `proxy` permission (for example Browsec VPN); for regular browsing Chromium talks to the network directly without relaying every connection through a Qt-local proxy. The blocking cookie-load wait at startup (up to 450 ms) was removed, so the browser window and tabs open noticeably faster.
- **Windows Google/YouTube sign-in:** Qt 6.8.3 WebEngine reports Chromium 122 and antifingerprinting exposed Linux Mesa WebGL strings on Windows, which made Google reject sign-in as insecure. The effective UA/client hints are normalized to reduced Chrome 140 with realistic full-version hints, and WebGL now reports Windows ANGLE/D3D11 renderers; verified against Google's sign-in flow with a Windows/Chromium-122 profile (no more “This browser or app may not be secure”).
- **Windows auto-update fixed:** official installers are currently unsigned; the updater now accepts an unsigned installer after the release `SHA256SUMS` hash matches (tampered or invalid signatures are still rejected). Users on 1.1.3 or older need to install 1.1.4+ manually once; 1.1.4+ users receive new releases automatically via “Check for updates”.
- **Faster tab/page loading on Windows:** the built-in local proxy now resolves DNS asynchronously with a cache and sets TCP_NODELAY on relay sockets, so opening tabs no longer blocks the UI thread on synchronous DNS lookups.
- **YouTube/Google sign-in fixed:** automatic Firefox cookie import on first launch was removed (manual only), Google/YouTube auth cookies are allowed across their auth hops, stale auth cookies are cleared reliably on `CookieMismatch` without a retry loop, and `userAgentData` now matches the real platform and Chrome version on Windows and Linux.
- **Clearer Linux install instructions** below (download directory, Flatpak vs `.deb`, AppImage permissions).

## What's new in 1.1.0

- **Chrome-like extensions, for real.** Install `.crx`/`.zip` packages or extensions by Chrome Web Store ID, manage them from the puzzle menu, pin toolbar buttons, open full extension popups and options pages. Extension pages now live on their own `deeptiz://<id>/...` origin with proper MIME types, working icons, manifest localization (`_locales` / `__MSG_*__`) and `chrome.i18n`, plus `chrome.runtime`, `chrome.storage`, `chrome.alarms` and related compatibility layers (some early shims such as `chrome.tabs` and `chrome.scripting` were partial at that time; current tabs/windows/scripting support is documented below).
- **Background pages and real proxy/VPN extensions.** DeepTiz now runs extension background service workers/pages, bridges runtime messages and storage updates between popup and background, supports native `fetch` for extension pages without CORS walls, and understands `chrome.proxy.settings` PAC scripts through a built-in local proxy (PAC evaluated with QJSEngine, DIRECT/HTTP/HTTPS upstream, TLS tunnels, Basic auth). **Browsec VPN works for real**: switching it on routes browser traffic through the selected Browsec server and changes the visible IP; switching it off returns to direct traffic. Free guest mode is tested; premium locations require signing in to your Browsec account in the extension popup.
- **Captcha and cookies fixed.** Search captcha pages now load and pass correctly: reCAPTCHA, Cloudflare Turnstile/challenge-platform, hCaptcha, Arkose, GeeTest and Yandex SmartCaptcha frames are detected and excluded from anti-fingerprinting, stealth, font and typing injections; their third-party cookies are allowed; requests on challenge frames are no longer rewritten. Cookie persistence across restarts was verified end-to-end. No shared or bundled cookies were added.
- **Visual settings apply instantly.** Theme, accent, font, wallpaper and widget choices update immediately on click or slider drag; the native window and open new-tab/settings pages receive push updates via `PageBridge::settingsChanged` instead of waiting for polling. Settings are applied before the disk save.
- **More secure updates and packaging.** Signed/checksummed updates now recognize AppImage and Flatpak installs (Flatpak defers to `flatpak update`), plus new **Linux AppImage** and **Linux Flatpak** downloads alongside `.deb`, `.tar.gz`, Windows setup `.exe` and portable `.zip`.
- **Performance and hardening since 1.0.0:** Farble deterministic anti-fingerprinting for Canvas/WebGL/Audio, per-language on-demand translations, adaptive low-RAM renderer limits and tab unloading, hardened update/extensions/settings code and stricter internal-page CSP.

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
- **Static wallpapers**: 16 SVG artworks — 8 landscapes plus 8 gradient/abstract scenes (Sunset Glow, Cotton Candy, Midnight Neon, Emerald Mist, Peach Dawn, Berry Neon, Mint Breeze, Lavender Haze) + custom image (PNG/JPG/WebP/BMP up to 30 MB) + no wallpaper.
- **Live wallpapers**: Aurora Lake, Lunar Peaks, Misty Forest, Sunset Surf, Blooming Sakura, Warm Dunes, Summer Meadow — smooth Canvas scenes with stars, snow, leaves, birds, petals, dust, caravans, and dandelion seeds. They pause when hidden and respect reduced-motion/animation settings.
- **New-tab widgets**: Clock, Calendar, Quote, Day progress, Focus timer (25 min), Stopwatch, Note, New Year countdown.
  - 3 styles: **DeepTiz** (matte dark glass), **Apple Glass** (light frosted glass), **Minimal**.
  - Drag & drop with translucent ghost, collision blocking, bounce feedback, keyboard nudging, and saved layout.
  - Enable/disable individual widgets; live previews in Settings → Appearance → New tab.
- **Font picker**: 17 fonts (Inter, Terraria, Minecraft, JetBrains Mono, Unbounded, Russo One, Play, Comfortaa, Caveat, Pacifico, Lobster, Oswald, Philosopher, Lora, Handjet, Press Start 2P, Pixelify Sans), normalized for consistent visual size and applied to browser chrome, internal pages, widgets, and websites.
- **Typing animations & key sounds**: 5 animation styles and 5 synthesized key sounds, live-adjustable volume. Works in address bar, Find bar, new tab, widgets note, and text fields on any website (bypasses site CSP via constructable stylesheets).
- **Startup splash** (1 s; click/Esc skips the intro) with time-of-day greeting (Good morning / day / evening / night), animated scenery, and local time-aware mood.
- **First-run onboarding**: 6 slides covering features, mouse/keyboard shortcuts, privacy, language selection (English default), and an offer to make DeepTiz the default browser. After welcome, a quick setup page helps choose search engine, protection preset, theme and interface options; both first-run steps are skipped for existing profiles.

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
- HTTPS-only mode, tracking-parameter stripping, Referer trimming, DNT & Sec-GPC, hyperlink audit blocking, DNS prefetch toggle, DoH (automatic by default with system fallback, or explicit Quad9/Cloudflare/Mullvad/custom), proxy modes (HTTP/SOCKS5).
- Anti-fingerprinting: deterministic Canvas/Audio noise, WebGL/navigator normalization, UTC timezone, WebRTC disabled.
- Strict internal pages: isolated `deeptiz://` scheme, strict CSP, and a `QWebChannel` bridge that validates the calling page and window on every RPC.
- Local heuristic download scanner (PE/ELF/Mach-O signatures, double extensions, MIME mismatch, Office VBA macros, active PDF content, suspicious scripts, EICAR). No file is uploaded.
- Private windows use an isolated off-the-record profile; optional clear-on-exit; per-site adblock/JS switches.
- **Local-only cookies, captcha-friendly**: no cookies are bundled or shared between users; each profile starts clean. Cookies are persisted in the profile between restarts. Captcha and challenge frames (reCAPTCHA, Turnstile/Cloudflare, hCaptcha, Arkose, GeeTest, SmartCaptcha) are detected and allowed to keep their cookies and run unmodified, so search captchas can be solved normally.
- One-click **local** import of the user's own Google/Yandex cookies from an installed Firefox (Windows & Linux paths); files never leave the device. Only Google/YouTube, Yandex-owned and captcha/challenge domains are exempt from third-party cookie blocking so sign-in and captcha verification work.

### Extensions
- Install `.crx`/`.zip` packages or extensions by Chrome Web Store link/ID; manage them from the Chrome-like puzzle menu, pin them to the toolbar, open popups/options pages.
- Extension pages load from `deeptiz://<extension-id>/...` with correct MIME types, icons, `_locales` manifest localization and `chrome.i18n.getMessage`.
- Background service workers/pages run in a dedicated runtime with `chrome.runtime` messaging, persistent `chrome.storage.local` (`storage.sync` and `storage.session` behave as local-only aliases — there is no Google sync), `chrome.alarms` timers, `chrome.i18n`, and a native `fetch` bridge from extension pages without CORS blocking.
- Proxy/VPN extensions using `chrome.proxy.settings` PAC scripts work through the built-in local proxy (DIRECT/HTTP/HTTPS upstream, TLS, Basic auth). Verified with **Browsec VPN**: free guest mode changes the external IP; premium locations require a Browsec account sign-in.
- `chrome.tabs`, `chrome.windows` and `chrome.scripting` now provide real browser functionality: tab/window listing, creation, updates, removal, navigation, content-script messaging, `executeScript` (`func`/`files`/`args`), CSS injection/removal and basic tab/window events. Some methods remain partial (top frame only, polling-based events, no tab groups/zoom/capture APIs; see [docs/EXTENSIONS.md](docs/EXTENSIONS.md)).
- Other compatibility APIs are still minimal shims or no-op stubs rather than full Chrome implementations: `chrome.webRequest`, `chrome.declarativeNetRequest`, `chrome.contextMenus`, `chrome.notifications`, `chrome.history`, `chrome.bookmarks`, `chrome.downloads`, `chrome.privacy`, `chrome.browsingData` and `chrome.webNavigation` are incomplete or placeholders. Extension code is trusted local code (it can make arbitrary network requests via the fetch bridge and use the local PAC proxy); install only extensions you trust.
- Not implemented: native messaging, full Chrome blocking `webRequest`/header rewriting, dynamic `declarativeNetRequest` rule engines, `chrome.identity`/OAuth, `chrome.cookies`, offscreen documents, devtools/side panel APIs, `scripting.registerContentScripts` and some Chrome-only internals. The Extensions UI reports unsupported capabilities accurately (background pages, proxy, alarms, tabs, windows and scripting are supported and not flagged).

### Localization
- **28 languages**: English (default), Русский, Қазақша, Беларуская, Português, Deutsch, Українська, Español, Français, Italiano, Polski, Türkçe, 中文, 日本語, 한국어, العربية, हिन्दी, Bahasa Indonesia, Nederlands, Svenska, Čeština, Română, Eesti, Latviešu, Lietuvių, Tiếng Việt, فارسی, עברית.
- Language names are always shown in their native language. Select the language on the last onboarding slide or in **Settings → Appearance → Browser language**. Applies live to pages, widgets, menus, and tooltips.

## Install

### Windows 10/11
Download from [Releases](https://github.com/TIZZ13/DeepTiz-Browser/releases):
- **`DeepTiz-Browser-1.2.10-win64-setup.exe`** — installer with Start Menu and Desktop shortcuts, uninstaller, and bundled Qt WebEngine runtime.
- **`DeepTiz-Browser-1.2.10-win64.zip`** — portable build.

System requirements: Windows 10/11 x64, GPU with WebGL, **2 GB RAM**. Memory usage is kept low automatically: background tabs are frozen and unloaded based on available RAM, renderer processes are capped on low-memory systems, and interface translations are loaded only for the active language.

### Linux
Before running the commands below, open a terminal in the folder where you downloaded the file (usually `~/Downloads` or `~/Pobrane`), or drag-and-drop the downloaded file into the terminal after typing the command. Pick **one** format:

- **Flatpak (recommended for any distribution: Fedora, Arch, Debian, Ubuntu, openSUSE, Bazzite, SteamOS with Flatpak).**
  ```bash
  flatpak install --user ./DeepTiz-Browser-1.2.10-linux-x64.flatpak
  flatpak run io.github.tizz13.DeepTizBrowser
  ```
  The bundle embeds the Flathub runtime repo; if Flatpak asks to install the runtime, confirm it (or run `flatpak install --user flathub org.kde.Platform//6.11 io.qt.qtwebengine.BaseApp//6.11` first). Flatpak updates are delivered through `flatpak update` (the in-app updater shows a note instead of replacing Flatpak files). The error “No such file or directory” means the `.flatpak` file is not in the current folder — `cd` to your Downloads folder first.
- **AppImage (single file, works without FUSE/libfuse2; any x64 distribution with glibc 2.35+).**
  ```bash
  chmod +x DeepTiz-Browser-1.2.10-linux-x64.AppImage
  ./DeepTiz-Browser-1.2.10-linux-x64.AppImage
  ```
  The AppImage includes a custom runtime that extracts and starts without FUSE; if your file manager opens it in a text editor instead of running, use the terminal commands above.
- **Debian/Ubuntu `.deb` (only for distributions that have `apt`).**
  ```bash
  sudo apt install ./DeepTiz-Browser-1.2.10-linux-amd64.deb
  ```
  Installs `/usr/bin/deeptiz-browser`, desktop entry (application menu shortcut), hicolor icons, AppStream metadata, and docs. Dependencies include Qt 6 Widgets/WebEngine/WebChannel/Qml/Svg/Network/Concurrent/Sql. On Fedora/Arch/openSUSE use Flatpak or AppImage instead — `apt` does not exist there.
- **`DeepTiz-Browser-1.2.10-linux-x64.tar.gz`** — portable archive with `usr/` layout (requires system Qt 6 WebEngine installed).

A desktop shortcut is created in the application menu; you can also copy `assets/deeptiz-browser.desktop` to `~/.local/share/applications/` for a per-user install.

Requirements: Linux x64, GPU with WebGL, **2 GB RAM**.

## Build from Source

Requirements:
- CMake ≥ 3.21, Ninja, C++20 compiler
- Qt 6.12+ with **Widgets, WebEngineWidgets, WebEngineCore, WebChannel, Qml, Svg, Network, Concurrent, Sql**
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
# dist/DeepTiz-Browser-1.2.10-linux-x64.tar.gz
# dist/DeepTiz-Browser-1.2.10-linux-amd64.deb

# AppImage (downloads linuxdeploy/appimagetool into build/appimage-tools on first run)
BUILD_DIR=build DIST_DIR=dist ./packaging/linux/appimage.sh
# dist/DeepTiz-Browser-1.2.10-linux-x64.AppImage

# Flatpak bundle (requires flatpak-builder and org.kde.Platform/org.kde.Sdk/io.qt.qtwebengine.BaseApp 6.11)
flatpak-builder --user --force-clean --disable-rofiles-fuse --default-branch=stable \
  --repo=flatpak-repo build-flatpak packaging/flatpak/io.github.tizz13.DeepTizBrowser.yml
flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
  flatpak-repo dist/DeepTiz-Browser-1.2.10-linux-x64.flatpak \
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
The script runs `windeployqt` and creates `dist/DeepTiz-Browser-1.2.10-win64.zip`. The Inno Setup script `packaging/windows/deeptiz.iss` builds the `.exe` installer (Start Menu + Desktop shortcut).

### Continuous Integration & Releases
- `.github/workflows/ci.yml`: builds and tests Linux and Windows on every push/PR, uploads packages.
- `.github/workflows/release.yml`: triggered by tags `v*`, builds Linux `.deb`/`.tar.gz`/`.AppImage`/`.flatpak` and Windows `.zip`/`setup.exe`, then publishes a GitHub Release with `SHA256SUMS`.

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
- **Flatpak**: `~/.var/app/io.github.tizz13.DeepTizBrowser/` (`config/deeptiz-browser/` and `data/deeptiz-browser/`).

## Extensions, updates and security

- **Extensions.** In **Settings → Extensions** you can install `.crx`/`.zip` packages or paste a Chrome Web Store link/ID. Popups, options pages, icons, manifest localization, content scripts/CSS, background pages, runtime messaging, `storage.local` (local-only sync/session aliases), alarms, i18n, native fetch bridge and `chrome.proxy` PAC routing are supported. `chrome.tabs` (`query/get/create/update/remove/reload/goBack/goForward/sendMessage/executeScript` and basic events), `chrome.windows` (`getAll/getCurrent/getLastFocused/get/create/update/remove` and basic events) and `chrome.scripting` (`executeScript/insertCSS/removeCSS`) now perform real browser actions in the top frame; `webRequest`/`declarativeNetRequest`/`contextMenus`/`notifications`/`history`/`bookmarks`/`downloads`/`privacy` remain incomplete shims or stubs. Native messaging, identity, cookies, offscreen and devtools APIs are not implemented. See [docs/EXTENSIONS.md](docs/EXTENSIONS.md) and [PRIVACY.md](PRIVACY.md) for the exact scope.
- **Automatic updates and release verification.** Background update checks use GitHub Releases and can be disabled in **Settings → About**. Downloads are verified with SHA-256 from the release's `SHA256SUMS`; on Windows, signed installers must also pass Authenticode. Official binaries are currently unsigned (no GPG `.asc`, no Windows Authenticode) because optional signing secrets are not configured, so the updater accepts an unsigned Windows installer only after its `SHA256SUMS` hash matches, and SmartScreen may warn on manual installs. From 1.2.2, release files also have GitHub Actions build provenance attestations: `gh attestation verify DeepTiz-Browser-... --repo TIZZ13/DeepTiz-Browser`. Attestations prove the GitHub workflow/repository origin, not maintainer identity or absence of bugs. Windows setup, Linux system `.deb`, portable `.tar.gz` and AppImage installs are supported; Flatpak updates via `flatpak update` — see [docs/CODE_SIGNING.md](docs/CODE_SIGNING.md).
- **Chromium/Qt security updates.** `.github/qt-version` pins **Qt 6.12.1 WebEngine (Chromium 140)**; a weekly workflow (`.github/workflows/upstream-security.yml`) checks for newer Qt 6.12 patch releases and opens a PR after CI runs on Linux and Windows. Flatpak builds follow Flathub's `org.kde.Platform` / `io.qt.qtwebengine.BaseApp` 6.11 branch. Even Chromium 140 is behind upstream Chrome (~143 at release time); engine updates depend on Qt and Flathub release cadence — see [docs/UPSTREAM_UPDATES.md](docs/UPSTREAM_UPDATES.md).
- **Farble anti-fingerprinting and compatibility normalization.** Canvas, WebGL and AudioContext get deterministic per-session, per-site micro-noise instead of being blocked, so pages keep working while fingerprints cannot be linked across sites or sessions. Challenge/captcha frames are skipped so human verification keeps working. On Qt 6.12.1 the engine natively reports Chromium 140; the UA compatibility layer only upgrades older reduced UA versions (<140) and aligns client hints with `navigator.userAgentData`. When anti-fingerprinting is enabled, WebGL reports platform-appropriate generic GPU strings and the timezone is normalized; this is a compatibility/privacy layer, not an attempt to impersonate the newest Chrome version. Google/YouTube auth hosts skip intrusive farbling so sign-in works.

## Known Limitations
- **Early-stage, AI-assisted project:** first public release December 2026, single non-coder maintainer directing AI agents, no independent security audit yet. Treat it as an early-beta browser: keep backups, test before relying on it for sensitive work, and review code or extensions if you need assurance.
- **Unsigned official binaries and trust model:** official prebuilt files currently have no GPG `.asc` or Windows Authenticode signatures (optional signing secrets are not configured), so Windows SmartScreen may warn. Releases include `SHA256SUMS` and GitHub Actions build provenance attestations (1.2.2+): `gh attestation verify <file> --repo TIZZ13/DeepTiz-Browser`. For unsigned Windows updates the updater trusts a matching SHA-256 from the same GitHub release; anyone able to compromise the GitHub repository/release could publish files, so verify attestations/checksums or build from source for high-assurance use.
- **Engine lags newest Chrome:** Qt 6.12.1 WebEngine is Chromium 140 (much newer than 122, but behind Chrome ~143 at release); Flatpak uses Flathub BaseApp 6.11. Security fixes depend on Qt/Flathub releases, with a weekly upstream check.
- **DRM-protected streaming (Widevine)** is not bundled by Qt WebEngine — Netflix, Spotify and similar DRM services will not play.
- **Chrome extension compatibility is broad but incomplete:** native messaging, full blocking `webRequest`/header rewriting, dynamic `declarativeNetRequest` rule engines, `chrome.identity` OAuth, `chrome.cookies`, offscreen documents, devtools/side panel and some Chrome-only APIs are not implemented; other APIs (`webRequest`, `declarativeNetRequest`, `contextMenus`, `notifications`, `history`, `bookmarks`, `downloads`, `privacy`, `browsingData`) remain partial shims or no-op stubs. `chrome.tabs`, `chrome.windows` and `chrome.scripting` have working core methods but limit scripting/messaging to the top frame, poll events (~400 ms) and do not implement every Chrome method. Extensions are trusted local code with network/PAC privileges — install only extensions you trust.
- **Cross-device sync, reader mode, and a built-in password manager** are not implemented yet.
- Bundled third-party fonts (e.g. Terraria/Minecraft) should be reviewed for redistribution terms before broad public distribution; see `THIRD_PARTY_NOTICES.md`.
- Flatpak builds update through `flatpak update`, not the in-app updater. AppImage/portable updates find the latest GitHub Release asset matching the installation type.
- Captcha providers can still change their verification heuristics; if a site refuses a captcha, try a private window or clear site cookies for that search engine.
- Localizations beyond English/Russian/German major terms benefit from native-speaker review — PRs welcome!

## Contributing
Issues and pull requests are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) and the [Code of Conduct](CODE_OF_CONDUCT.md) first. For security issues, follow [SECURITY.md](SECURITY.md) instead of opening a public issue.

## License
DeepTiz Browser is free software licensed under the **GNU General Public License v3.0 or later** — see [LICENSE](LICENSE). Third-party components retain their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<p align="center"><sub>Built with Qt 6 WebEngine, C++20, and care for calm software · © 2026 TIZZ13</sub></p>
