# Privacy Policy

DeepTiz Browser does not collect telemetry, analytics, crash reports, or user identifiers.

## Stored locally
- `settings.json` — browser preferences.
- `bookmarks.json`, `history.json` — bookmarks and history (no history in private windows).
- `favicons/` — local favicon cache.
- Chromium profile in the data directory (`~/.local/share/deeptiz-browser` on Linux, `%LOCALAPPDATA%\DeepTiz Browser` on Windows): cookies, cache, site local storage.
- Extension files and extension storage under the browser data directory (`extensions/`).

## Network requests
- Requests to websites you open.
- Search queries to your selected engine (Google or Yandex).
- DNS / DoH requests to your chosen provider (if DoH is enabled); system DNS is used as a fallback if DoH is unreachable.
- Filter-list updates (EasyList, EasyPrivacy, PGL, hosts) only when filter updates are enabled.
- Optional Firefox cookie import reads Firefox files locally; nothing is uploaded.
- DeepTiz ships no cookies and never injects shared or hardcoded identifiers. Google/Yandex cookies are issued by those services during normal browsing; imported cookies remain in the local profile only.
- Third-party cookie protection permits cookie exchange only among Google/YouTube domains and among Yandex domains so sign-in works; unrelated third-party cookies stay blocked.
- Installed extensions may contact the network endpoints they use, just like web pages. Extensions you enable can use content scripts, extension/background pages, and a native fetch bridge, so their network traffic is controlled by the extension code, not by DeepTiz.

## Disabled in Chromium
Metrics/metrics-reporting, crash-reporter, breakpad, domain reliability, component-update, field-trial config, background networking, client-side phishing detection, `NetworkTimeServiceQuerying`, Optimization Guide model downloads, sync, translate, and `--no-pings`.

## Anti-fingerprinting and compatibility values
Optional anti-fingerprinting adds deterministic local noise to Canvas/WebGL/Audio and normalizes navigator/WebGL values for consistency; the values are generated locally and nothing is uploaded. For Google/YouTube sign-in compatibility, older Qt WebEngine builds that report Chromium below 140 normalize User-Agent/client hints to a reduced Chrome 140 version, and the anti-fingerprinting layer reports platform-consistent WebGL renderer strings. This is local compatibility data, not a network request. Challenge/captcha frames and Google auth hosts are exempted where needed to keep sign-in and captcha verification working.

## Data controls
Clear cache, cookies, history, and site data in **Settings → Data & downloads**. Private windows use a separate temporary profile. All downloaded files are scanned locally by `src/filescanner.cpp`; nothing is sent to a cloud.

## Open source
The full source is available under GPL-3.0-or-later at https://github.com/TIZZ13/DeepTiz-Browser — you can audit every network path yourself. The project is early-stage, AI-assisted, and has not yet had an independent audit; see [SECURITY.md](SECURITY.md).

## Update checks and extensions

- **Automatic updates.** When "Automatically check for and download updates in the background" is enabled (Settings → About, default on), DeepTiz requests the latest release metadata from the GitHub Releases API (`api.github.com/repos/TIZZ13/DeepTiz-Browser/releases/latest`), downloads `SHA256SUMS` and the platform update file from GitHub release assets, and verifies the SHA-256 checksum before offering installation. On Windows it verifies the Authenticode signature when the installer is signed; current official release installers are unsigned, see [SECURITY.md](SECURITY.md). This contacts GitHub and reveals your IP address to GitHub like any HTTPS request. Disable the switch to prevent automatic checks; manual checks happen only when you press "Check for updates". Release assets are accompanied by GitHub build provenance attestations generated in CI; the browser does not send additional data to GitHub for this.
- **Extensions.** Installing an extension from the Chrome Web Store by link/ID downloads the CRX package from Google (`clients2.google.com`). Extension files and local extension storage are kept under the browser data directory (`extensions/`). Extensions are trusted local code. Enabled extension content scripts run in an isolated JavaScript world on pages they match and may perform network requests like page content. Extension popups, options pages, and background pages run from `deeptiz://<extension-id>/...` in the local extension runtime; they can use local storage and runtime messaging, make requests through a native fetch bridge (outside page CORS restrictions), and—if they declare the `proxy` permission—use the built-in local loopback proxy for PAC proxy routing. Review extensions before installing and enable only what you trust.

  **Implemented extension surface:** CRX/ZIP/folder installation, content scripts and CSS, popups/options pages, toolbar icons, manifest `_locales` localization and `chrome.i18n.getMessage`, background pages, runtime messaging, `chrome.storage.local` persistence (`storage.sync` and `storage.session` currently alias local storage; there is no Google sync), `chrome.alarms` timers in extension pages, `chrome.proxy.settings` PAC scripts via the local proxy, and a compatibility shim with stubbed methods for some other APIs.

  **Not implemented (reported as unsupported in the Extensions UI):** native messaging, full blocking `webRequest`/header rewriting, a `declarativeNetRequest` rule engine, `chrome.identity`/OAuth, `chrome.cookies`, downloads/history/bookmarks/management APIs, offscreen documents, devtools/side panel APIs, and functional `chrome.tabs`/`chrome.windows`/`chrome.scripting` methods. Qt WebEngine does not provide the full Chrome extension platform; extensions that depend on these APIs may not work or may work only partially.
