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
