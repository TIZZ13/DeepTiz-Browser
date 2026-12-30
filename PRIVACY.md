# Privacy Policy

DeepTiz Browser has no built-in browser-project analytics, telemetry collection service, or intentional crash-report upload service. Its source configures Chromium to limit several metrics and background services. This is not a promise of zero network traffic, anonymity, or absence of third-party collection. Ordinary websites, the chosen search/DNS service, browser and filter updates, eligible public GitHub/Steam bookmark checks, enabled extensions and user-initiated AI requests may contact their respective providers directly. Those providers can receive ordinary connection metadata such as an IP address and process data under their own policies. See the controls and individual request categories below. No independent security or privacy audit has been completed.

## Stored locally
- `settings.json` — browser preferences.
- `bookmarks.json`, `history.json`, `search_history.json` — bookmarks, browsing history and local search-query history (no history in private windows).
- `favicons/` — local favicon cache.
- Chromium profile in the data directory (`~/.local/share/deeptiz-browser` on Linux, `%LOCALAPPDATA%\DeepTiz Browser` on Windows): cookies, cache, site local storage.
- Extension files and extension storage under the browser data directory (`extensions/`).

## Network requests
- Requests to websites you open, including normal page subresources and media.
- Search queries to your selected engine (Google or Yandex).
- DNS / DoH requests: by default DoH uses Chromium automatic mode — the system resolver plus DoH when available, with fallback to system DNS if DoH is unreachable; no fixed DoH provider is contacted by default. If you explicitly choose a provider, requests go to Cloudflare (`https://1.1.1.1/dns-query`), Mullvad (`https://dns.mullvad.net/dns-query`), Quad9 (`https://dns.quad9.net/dns-query`) or your custom HTTPS template. No DoH requests are sent when DoH is disabled.
- Filter-list updates only when filter lists are enabled and a list is missing or older than five days: EasyList (`https://easylist.to/easylist/easylist.txt`), EasyPrivacy (`https://easylist.to/easylist/easyprivacy.txt`), Peter Lowe's list (`https://pgl.yoyo.org/adservers/serverlist.php?hostformat=hosts&showintro=0&mimetype=plaintext`) and StevenBlack hosts (`https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts`). These requests contact those hosts, reveal your IP address and User-Agent to them, and are local adblock data only; disable filter lists/updates to stop them.
- **DeepTiz AI widget (optional, user-initiated):** when you submit a question in the DeepTiz AI new-tab widget, DeepTiz opens Google Search in a hidden Qt WebEngine page using its own separate temporary off-the-record profile without the normal signed-in browsing session (in-memory cookies/cache only, no persistent cookies, cookies/cache cleared after every query) isolated from the normal browser profile, enters the question into the search box, opens the results page and extracts the Google AI Overview / AI Mode answer (Google's Gemini-powered search AI). The question, any hidden context/instruction text, cookies and usual request metadata (IP address, User-Agent, client hints) are therefore sent to Google (`www.google.com`) and processed under Google's privacy policy. This is an unofficial, key-free extraction rather than a Google API; Google may rate-limit, show CAPTCHA/verification or change the page and the widget may return a retry message. To keep replies natural and continuous, DeepTiz stores a hidden local file `config/ai_memory.json` with your full saved dialogue (all stored turns, complete question and answer text, no fixed turn cap or text truncation; the file grows with use under a 512 MB safety guard) and rolling style/profanity statistics and rolling informal/lowercase/profanity style scores. It is not displayed as a chat history in the UI; private windows keep a temporary per-tab in-memory copy until closed that is neither read from nor written to disk, clearing history and clear-on-exit preserve the file, and only explicit clear-all browsing data removes it. Only genuine follow-up questions include a compact hidden context summary (the latest turn, short 140/180-character snippets) derived from that file in the text submitted to Google (standalone questions are sent without prior turns); recognized direct identity questions, recall questions and simple greetings are answered locally without contacting Google, and recall questions themselves are not recorded; other identity-related requests may append a short persona instruction. All stored turns are kept without a fixed turn cap or text truncation (with a 512 MB safety guard for the local file), and saves merge across tabs rather than overwriting old history. Recall can search the entire saved history locally, list all saved questions or exchanges, repeat the first or Nth question back, or return full stored answers with complete text. DeepTiz does not add telemetry. Local post-processing may remove Google boilerplate and adapt wording to the user's style, including adding colloquial or profane wording when requested or occasionally mirroring the user's profanity. This brand/style guard is best-effort, not a cryptographic guarantee. Answers are streamed into the widget and animated with the selected letter-typing style. You can attach images, documents or text files (up to 20 MB) to an AI widget question via the paperclip button, drag-and-drop or clipboard paste: images/screenshots are first sent to Yandex Images (`yandex.ru/images/search`) for OCR text and object-tag analysis, and the extracted text/tags are included in the Google text query; if Yandex returns no usable OCR/tags, the image is uploaded to Google AI Mode through the same ephemeral anonymous profile, while text/code files and textual PDFs are extracted locally (`pdftotext`) and included as hidden text in the query; attachment data is held only in memory for the current request and cleared after it finishes. Avoid entering passwords, financial or other sensitive data in the AI widget. Answers are also post-processed by an automatic anti-impersonation guard: provider misspellings (e.g. «гемени», «джемини»), self-identification sentences such as «под капотом я — модель Gemini…» / “under the hood I am a Gemini model…” and first-person Gemini/Google/OpenAI leaks are rewritten to the DeepTiz AI persona while retaining other useful content, style and profanity adaptation; ordinary questions about Google/Gemini products are not denied. The rewrite is limited to direct first-person self-identifications/provider leaks, so ordinary usage questions about Google Drive/Sheets and third-person comparisons or facts (for example «Моя любимая модель — Claude…») remain intact. Recall answers (including everyday Russian/English wording) are produced locally and are not recorded as turns; for a mixed identity-plus-other-request question only the non-identity part is submitted to Google, while the canonical DeepTiz identity answer is prepended locally and the combined output still passes the leak and style sanitizers.
- **Login compatibility and anti-fingerprinting:** anti-fingerprint spoofing is skipped on Twitch and Arkose/captcha challenge hosts so sign-in forms can validate the browser; when WebRTC is disabled, `RTCPeerConnection` and related APIs remain defined as inert no-network stubs even on those skipped hosts (preventing browser-support false negatives without creating STUN/ICE traffic); and external custom schemes are handed to the system URL handler only for user-clicked links or allowlisted authentication callback schemes (`codex:`, `chatgpt:`, `claude:`, `gemini:`, `roblox-studio-auth:`, `vscode:`, `cursor:`, `obsidian:`), so ChatGPT desktop OAuth (`codex://`) works while dangerous protocols, unrequested JS redirects and duplicate launches are blocked or throttled. These choices affect only the listed compatibility/authentication surfaces.
- Optional Firefox cookie import reads Firefox files locally; nothing is uploaded.
- DeepTiz ships no cookies and never injects shared or hardcoded identifiers. Google/Yandex cookies are issued by those services during normal browsing; imported cookies remain in the local profile only.
- Third-party cookie protection permits cookie exchange only among Google/YouTube domains and among Yandex domains so sign-in works; unrelated third-party cookies stay blocked.
- Installed extensions may contact the network endpoints they use, just like web pages. Extensions you enable can use content scripts, extension/background pages, and a native fetch bridge, so their network traffic is controlled by the extension code, not by DeepTiz. The extension fetch bridge sends a platform-appropriate Chrome 140 User-Agent (matching the browser platform, e.g. `Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36 DeepTiz/1.0` on Linux) (extensions can override headers) and does not add analytics.

## Disabled in Chromium
DeepTiz launches Qt WebEngine with flags that disable metrics and metrics reporting, crash reporter, Breakpad, domain reliability, component updates, field-trial config, background networking, client-side phishing detection, sync, default apps, `NetworkTimeServiceQuerying`, `OptimizationHints`/`OptimizationHintsFetching`/`OptimizationGuideModelDownloading`/`OptimizationGuideOnDeviceModel`, `AutofillServerCommunication`, `InterestFeedContentSuggestions`, `MediaRouter`, `SpeculationRules`, `BackForwardCache`, `SpareRendererForSitePerProcess`, translate, and pings (`--disable-background-networking --disable-component-update --disable-domain-reliability --disable-sync --disable-breakpad --disable-crash-reporter --disable-metrics --disable-metrics-reporting --disable-client-side-phishing-detection --disable-default-apps --disable-component-extensions-with-background-pages --disable-field-trial-config --no-first-run --no-default-browser-check --no-pings`). The browser does not add analytics or telemetry code of its own; automatic update checks, filter updates and extension installation are the explicit network features listed above. Qt WebEngine itself may still perform Chromium network operations required to load pages (DNS, connections, safe browsing disabled above, and extension/page requests).

## Anti-fingerprinting and compatibility values
Optional anti-fingerprinting adds deterministic local noise to Canvas/WebGL/Audio and normalizes navigator/WebGL values for consistency; the values are generated locally and nothing is uploaded. For Google/YouTube sign-in compatibility, older Qt WebEngine builds that report Chromium below 140 normalize User-Agent/client hints to a reduced Chrome 140 version, and the anti-fingerprinting layer reports platform-consistent WebGL renderer strings. This is local compatibility data, not a network request. Challenge/captcha frames and Google auth hosts are exempted where needed to keep sign-in and captcha verification working.

## Data controls
Clear cache, cookies, history, and site data in **Settings → Data & downloads**. Private windows use a separate temporary profile. The built-in download scanner uses local heuristics in `src/filescanner.cpp`; it does not upload files to a cloud and must not be treated as an antivirus or a guarantee of safety.

## Open source
The project source for published tags is available under GPL-3.0-or-later at https://github.com/TIZZ13/DeepTiz-Browser. Code review can help inspect project network behavior but does not independently prove every runtime path or third-party component. The project is early-stage, AI-assisted, and has not yet had an independent audit; see [SECURITY.md](SECURITY.md).

## Update checks and extensions

- **Automatic updates.** When "Automatically check for and download updates in the background" is enabled (Settings → About, default on), DeepTiz requests the latest release metadata from the GitHub Releases API (`api.github.com/repos/TIZZ13/DeepTiz-Browser/releases/latest`), downloads `SHA256SUMS` and the platform update file from GitHub release assets, and verifies the SHA-256 checksum before offering installation. On Windows it verifies the Authenticode signature when the installer is signed; current official release installers are unsigned, see [SECURITY.md](SECURITY.md). This contacts GitHub and reveals your IP address to GitHub like any HTTPS request. Disable the switch to prevent automatic checks; manual checks happen only when you press "Check for updates". This preview uses a verification-only workflow and separately reviewed assets; verify provenance attestations only where actually present. The browser does not submit user analytics for provenance.
- **Extensions.** Installing an extension from the Chrome Web Store by link/ID downloads the CRX package from Google (`clients2.google.com`). Extension files and local extension storage are kept under the browser data directory (`extensions/`). Extensions are trusted local code. Enabled extension content scripts run in an isolated JavaScript world on pages they match and may perform network requests like page content. Extension popups, options pages, and background pages run from `deeptiz://<extension-id>/...` in the local extension runtime; they can use local storage and runtime messaging, make requests through a native fetch bridge (outside page CORS restrictions), and—if they declare the `proxy` permission—use the built-in local loopback proxy for PAC proxy routing. Review extensions before installing and enable only what you trust.

  **Implemented extension surface:** CRX/ZIP/folder installation, content scripts and CSS, popups/options pages, toolbar icons, manifest `_locales` localization and `chrome.i18n.getMessage`, background pages, runtime messaging between background/extension pages and content scripts, `chrome.storage.local` persistence (`storage.sync` and `storage.session` currently alias local storage; there is no Google sync), `chrome.alarms` timers in extension pages, `chrome.proxy.settings` PAC scripts via the local proxy, native `fetch` bridge, and functional `chrome.tabs`, `chrome.windows` and `chrome.scripting` methods: `tabs.query/get/create/update/remove/reload/goBack/goForward/sendMessage/executeScript` (plus basic tab events), `windows.getAll/getCurrent/getLastFocused/get/create/update/remove` (plus basic window events), and `scripting.executeScript/insertCSS/removeCSS` (main frame, `func`/`files`/`args`, isolated or `MAIN` world). See [docs/EXTENSIONS.md](docs/EXTENSIONS.md) for the detailed support matrix and limitations.

  **Not implemented (reported as unsupported in the Extensions UI where applicable):** native messaging, full blocking `webRequest`/header rewriting, a `declarativeNetRequest` rule engine, `chrome.identity`/OAuth, `chrome.cookies`, downloads/history/bookmarks/management APIs, `contextMenus`, `notifications`, offscreen documents, devtools/side panel APIs, `scripting.registerContentScripts`/`updateContentScripts`/`unregisterContentScripts`/`getRegisteredContentScripts`, and some Chrome-specific tab/window methods and events. Qt WebEngine does not provide the full Chrome extension platform; extensions that depend on these APIs may not work or may work only partially.

- **Isolated DeepTiz AI page:** the hidden Google Search page for DeepTiz AI runs in its own temporary off-the-record profile, separate from the normal browsing profile; your Google cookies from regular tabs are not sent to it. The provider still sees submitted data and connection metadata; the separate profile is not network anonymity.

- **AI identity/leak guard and natural wording:** DeepTiz AI post-processing blocks first-person Gemini/Google self-identification (including after greetings, punctuation or emojis and phrases like «Меня зовут Gemini»), suppresses leaking streamed fragments, returns a canonical DeepTiz AI persona, weaves explicit/mirrored profanity naturally through sentences, and strips Google follow-up tails.


### Saved logins / password manager

DeepTiz asks before saving a login. Saved credentials are stored locally through the system's Secret Service (including the isolated Secret portal in Flatpak), or a Windows DPAPI-protected vault bound to the current account. There is no plaintext fallback or synchronization. Automatic fill is limited to the exact HTTPS origin, main document, and same-origin form action; private windows do not save or fill credentials. The password manager does not submit forms for you. Clearing history/cookies does not delete saved logins; manage or delete them separately under Passwords and logins.

### Bookmark updates (optional)

When enabled (the default), a public GitHub repository or Steam store app must
be both bookmarked and opened normally before it becomes eligible. Importing
a list of links alone sends nothing. In private browsing all these checks pause.
A separate client contacts only GitHub's release API (public repository name)
or Valve's news API (numeric app ID), without browser cookies, authentication,
referrers, history, query strings from bookmarks, or a DeepTiz service. As
with any direct connection, the provider sees the connecting IP address.
Checks are normally daily per item, delayed at startup, one at a time, with a
local limit, deadlines and backoff. The first result is only a baseline. Later
changes are marked inside bookmarks; there are no pop-ups, sounds, or system
notifications. Settings → Tab and bookmark updates stops pending and future checks
and removes the locally stored update state. Bookmarks themselves are retained.

Other ordinary public bookmarks are compared **only when you visit them**,
not by a crawler. DeepTiz takes a short, bounded sample of meaningful visible
headings, the page title and, when explicitly provided, a product price with
its currency. The local baseline contains only digests of the bookmark URL
and this sample, plus an unread flag. No snapshot, price, headings, addresses
or page text are written into the comparison database or sent to DeepTiz.
The first comparable visit is quiet. A changed sample adds a generic page-
updated badge; a later foreground visit with unchanged content clears it.
Maximum 512 local baselines. Unsupported formats, noisy markup, private/
no-store responses, credential/query URLs, local or account/checkout pages
and private browsing are skipped. This is not a full-page change detector and
cannot identify every change on dynamic, personalized or script-only pages.

### Updates on the New Tab page

A normal New Tab may show one understated card with concrete changes such as
a new public title, section heading, explicitly published price in the same
currency, GitHub release or Steam developer announcement. There is no tab dot,
sound, desktop notification or spontaneous sidebar activity. No card or space
is added when there is no comparable change. The same setting (“Tab and
bookmark updates”) controls both this card and saved-bookmark updates.

Ordinary open tabs do not need to be bookmarked. Their short comparable
values and unread notice live only in that tab's memory, not browsing
history or any new database. Opening a page for the first time is quiet.
A normal reload/revisit or a relevant change on an already-live public page
may update the card; DeepTiz does not poll arbitrary sites, force reloads, or
wake frozen/discarded tabs to find changes. An inactive/frozen tab cannot
know what changed on its server until it normally receives a fresh page.
Private and sensitive pages are excluded. Explicitly opening an update returns
to the existing tab where possible; dismissing it needs no page navigation.
The separate saved-public GitHub/Steam checks described above are not extended
to arbitrary open sites.
