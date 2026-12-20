# Privacy Policy

DeepTiz Browser does not collect telemetry, analytics, crash reports, or user identifiers.

## Stored locally
- `settings.json` — browser preferences.
- `bookmarks.json`, `history.json` — bookmarks and history (no history in private windows).
- `favicons/` — local favicon cache.
- Chromium profile in the data directory (`~/.local/share/deeptiz-browser` on Linux, `%LOCALAPPDATA%\DeepTiz Browser` on Windows): cookies, cache, site local storage.

## Network requests
- Requests to websites you open.
- Search queries to your selected engine (Google or Yandex).
- DNS / DoH requests to your chosen provider (if DoH is enabled).
- Filter-list updates (EasyList, EasyPrivacy, PGL, hosts) only when filter updates are enabled.
- Optional Firefox cookie import reads Firefox files locally; nothing is uploaded.
- DeepTiz ships no cookies and never injects shared or hardcoded identifiers. Google/Yandex cookies are issued by those services during normal browsing; imported cookies remain in the local profile only.
- Third-party cookie protection permits cookie exchange only among Google/YouTube domains and among Yandex domains so sign-in works; unrelated third-party cookies stay blocked.

## Disabled in Chromium
Metrics/metrics-reporting, crash-reporter, breakpad, domain reliability, component-update, field-trial config, background networking, client-side phishing detection, `NetworkTimeServiceQuerying`, Optimization Guide model downloads, sync, translate, and `--no-pings`.

## Data controls
Clear cache, cookies, history, and site data in **Settings → Data & downloads**. Private windows use a separate temporary profile. All downloaded files are scanned locally by `src/filescanner.cpp`; nothing is sent to a cloud.

## Open source
The full source is available under GPL-3.0-or-later at https://github.com/TIZZ13/DeepTiz-Browser — you can audit every network path yourself.

## Update checks and extensions

- **Automatic updates.** When "Automatically check for and download updates in the background" is enabled (Settings → About, default on), DeepTiz requests the latest release metadata from the GitHub Releases API (`api.github.com/repos/TIZZ13/DeepTiz-Browser/releases/latest`), downloads `SHA256SUMS` and the platform update file from GitHub release assets, verifies the SHA-256 checksum and (on Windows) the Authenticode signature before offering installation. This contacts GitHub and reveals your IP address to GitHub like any HTTPS request. Disable the switch to prevent automatic checks; manual checks happen only when you press "Check for updates".
- **Extensions.** Installing an extension from Chrome Web Store downloads the CRX package from Google (`clients2.google.com`). Extension files and local extension storage are kept under the browser data directory (`extensions/`). Enabled extension content scripts run in an isolated JavaScript world and may perform network requests on pages they match, just like page content. Review extensions before installing. DeepTiz supports a compatible subset of Web Extensions (content scripts, CSS, basic runtime/storage APIs); background service workers, popups and native messaging are not supported by Qt WebEngine.
