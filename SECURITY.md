# Security Policy

## Supported versions
The latest 1.0.x release receives security fixes.

## Reporting a vulnerability
Please do **not** open a public issue for security problems. Use GitHub Security Advisories for `TIZZ13/DeepTiz-Browser` or contact the maintainer privately via https://github.com/TIZZ13.

Include: version, OS, reproduction steps, expected vs actual behavior, and a minimal PoC if possible.

## Security model
- Remote sites never get access to the `QWebChannel` `deep` bridge: it is only active on `deeptiz://` pages, and every RPC validates the calling page scheme and owning window.
- Internal pages use strict CSP (`default-src deeptiz:`, `object-src 'none'`, `base-uri 'none'`, `form-action 'none'`).
- Downloads are scanned locally; dangerous/suspicious files require explicit confirmation.
- The Chromium sandbox is never disabled. The app runs unprivileged and never stores secrets or tokens in the repository.
- TLS certificate errors are rejected; HTTPS-only mode is enabled by default.

## Local data protection

- On Unix-like systems DeepTiz sets a `0077` umask at startup and restricts its config, data, Chromium profile, and extensions directories to owner-only (`0700`) permissions.
- Private windows use an off-the-record Chromium profile and do not write browsing data to disk.
- Exported settings omit service state and local paths (`customWallpaperPath`, `downloadDir`), and imported settings cannot overwrite those keys.
- Extension archives and updates are unpacked with path-traversal checks; update checks enforce HTTPS (except explicit localhost testing), require `SHA256SUMS`, and verify Authenticode signatures on Windows.

## Upstream Chromium and Qt security updates

DeepTiz Browser embeds Chromium through Qt WebEngine. Security fixes, including 0-day patches, arrive via Qt patch releases. `.github/qt-version` pins the Qt 6.8 LTS version for CI and release builds. `.github/workflows/upstream-security.yml` runs weekly (and can be dispatched manually), uses `tools/check_qt_update.py` to find the newest Qt 6.8 patch, and opens a pull request updating `.github/qt-version`. The PR must pass Linux and Windows CI before merge; critical advisories should be handled by manually dispatching the workflow and cutting a release promptly. See [docs/UPSTREAM_UPDATES.md](docs/UPSTREAM_UPDATES.md).

## Code signing and automatic updates

Release assets are accompanied by `SHA256SUMS` and optional detached GPG signatures (`*.asc`). When the `GPG_PRIVATE_KEY` (and optional `GPG_PASSPHRASE`) secret is configured, `packaging/linux/sign.sh` signs Linux assets. For Windows, `packaging/windows/sign.ps1` signs staged binaries and the installer with `signtool.exe` when `WINDOWS_PFX_BASE64`/`WINDOWS_PFX_PASSWORD` or `WINDOWS_CERT_THUMBPRINT` is configured; otherwise signing is skipped gracefully. The built-in updater requires `SHA256SUMS` and verifies the SHA-256 checksum, and on Windows also verifies the Authenticode signature before launching an installer. Background update checks are disclosed in `PRIVACY.md` and can be disabled in Settings → About. See [docs/CODE_SIGNING.md](docs/CODE_SIGNING.md).
