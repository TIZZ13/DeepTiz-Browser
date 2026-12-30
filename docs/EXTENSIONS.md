# Extension compatibility matrix

DeepTiz Browser implements a Chrome-like extension runtime on top of Qt WebEngine (actual Chromium version depends on runtime/build). It is useful for many content-script, popup, background and automation extensions, but it is **not** a complete Chrome extension platform. Extensions are trusted local code: they run with local file access to their own package, can make network requests through a native fetch bridge, and can use the local PAC proxy.

The Extensions panel reports unsupported manifest features/APIs where they are detected. Support can still vary by extension version and coding style.

## Core runtime

| Area | Status | Notes |
| --- | --- | --- |
| Install `.crx` / `.zip` / Chrome Web Store ID | Supported | Downloads CRX from `clients2.google.com`; files stored under `extensions/<id>/`. |
| Manifest V2 / V3 metadata, icons, popup, options page | Supported | `_locales` and `__MSG_*__` localization resolved. |
| Content scripts and CSS | Supported | Match/exclude patterns, `run_at`, `all_frames`; scripts run in an isolated application world. |
| Background service worker / scripts / page | Supported | Background page shim runs in a dedicated extension runtime. |
| Extension pages / popup / options | Supported | Served from `deeptiz://<extension-id>/...`. |
| `chrome.runtime` messaging | Supported | Background ↔ extension pages, content ↔ background; `sendMessage`, `onMessage`, async `sendResponse`/Promise replies. `connect()` ports are stubs. |
| `chrome.runtime` lifecycle / info | Supported | `onInstalled`, `onStartup`, `getManifest`, `getURL`, `getPlatformInfo`, `id`, `lastError`. |
| `chrome.storage` | Partial | `local` is persistent; `sync` and `session` alias local (no Google sync); `onChanged` works in extension pages. |
| `chrome.i18n` | Supported | `getMessage` with substitutions, UI language; extension-page locale messages. |
| `chrome.alarms` | Supported | Timers in extension pages; `create/clear/clearAll/get/getAll/onAlarm`. |
| `chrome.proxy` | Partial | `settings` PAC scripts through the built-in local proxy; other proxy events are stubs. |
| Native `fetch` bridge | Supported | Extension pages can fetch HTTP(S) without page CORS restrictions; header override allowed except hop-by-hop headers. |
| `chrome.permissions` / `chrome.management` | Self-only | Permission requests return true; management reports only the extension itself. |
| `chrome.action` / `browserAction` | Stub | Badge/popup/title methods are no-ops or read manifest values; no dynamic toolbar badge UI. |

## `chrome.tabs`

| Method / event | Status | Notes |
| --- | --- | --- |
| `query`, `get` | Supported | Filters: `active`, `currentWindow`, `lastFocusedWindow`, `windowId`, `status`, `url`, `title`, `incognito`, `pinned`, `discarded`. `url`/`title` patterns use `*`/`?` glob matching. |
| `create`, `update`, `remove` | Supported | `url`, `active`, `windowId`, `pinned` (create/update); remove accepts ID or array. |
| `reload`, `goBack`, `goForward` | Supported | `reload` supports `bypassCache`. |
| `sendMessage` | Supported | Delivers to content scripts in the tab's top frame and returns the response; errors when no receiver exists or response times out (15 s). |
| `executeScript` (legacy MV2) | Partial | `code` or `file` in the top frame; returns the script result. No frame selection. |
| `getCurrent`, `duplicate`, `move`, `highlight`, `discard`, zoom/capture/group methods | Not implemented | Missing methods are undefined; use `windows`/`scripting` where possible. |
| Events `onCreated`, `onUpdated`, `onRemoved`, `onActivated` | Supported | Emitted by polling open windows/tabs about every 400 ms; changes may be slightly delayed. Other tab events are empty event objects. |

## `chrome.windows`

| Method / event | Status | Notes |
| --- | --- | --- |
| `getAll`, `getCurrent`, `getLastFocused`, `get` | Supported | `populate: true` includes `tabs`. Focus falls back to the last focused/active window, then the last open window. |
| `create`, `update`, `remove` | Supported | `url` (string or array), `incognito`, `focused`, `state` (normal/maximized/minimized/fullscreen), geometry fields. Window `type` is always `normal`; popup/panel/devtools windows are not created. |
| Events `onCreated`, `onRemoved`, `onFocusChanged` | Supported | Polled with the tabs events; focus changes are based on the Qt active window. |

## `chrome.scripting`

| Method | Status | Notes |
| --- | --- | --- |
| `executeScript` | Supported | Top frame only. Supports `target.tabId`, `files`, `func`, `args`, and `world` (`MAIN` or isolated application world, the default). Results contain `{frameId: 0, result}`. |
| `insertCSS`, `removeCSS` | Supported | `css` and/or `files`; styles are tagged in the DOM and removed by key. Top frame only. |
| `registerContentScripts`, `updateContentScripts`, `unregisterContentScripts`, `getRegisteredContentScripts` | Stub | Return empty/undefined; dynamic content-script registration is not implemented. |

## Not implemented or stub-only

- `chrome.cookies`, `chrome.downloads`, `chrome.history`, `chrome.bookmarks`
- `chrome.contextMenus`, `chrome.notifications`
- `chrome.webRequest` (events are event bags; no blocking/header rewriting), `chrome.declarativeNetRequest` (no rule engine), `chrome.webNavigation` (event bags only)
- `chrome.identity` / OAuth, `chrome.nativeMessaging`, `chrome.debugger`, `chrome.offscreen`
- `chrome.privacy` (returns defaults without changing browser privacy), `chrome.browsingData` (no-op)
- DevTools/side panel APIs, extension service-worker lifecycle controls, `web_accessible_resources` and `chrome_url_overrides` (reported as unsupported)
- `chrome.runtime.connect` / native ports (stubs), full frame-level scripting/messaging, popup/panel window types, and Chrome extension auto-updates

## Security and privacy

- Extensions are trusted local code. A malicious extension can read the pages its content scripts match, open tabs/windows, inject scripts/CSS and make arbitrary HTTP(S) requests through the fetch bridge.
- Extension background/proxy traffic can use the local loopback PAC proxy when it declares `proxy`.
- The extension fetch bridge uses a Chrome 140-compatible User-Agent with `DeepTiz/1.0` appended (extensions can override headers).
- Extension packages and storage live under the browser data directory; see [PRIVACY.md](../PRIVACY.md).
