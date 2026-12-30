# Security Policy

## Supported versions
The latest **1.2.x** release receives security fixes. Older releases are not supported.

## Reporting a vulnerability
Please do **not** open a public issue for security problems. Use GitHub Security Advisories for `TIZZ13/DeepTiz-Browser` or contact the maintainer privately via https://github.com/TIZZ13.

Include: version, OS, reproduction steps, expected vs actual behavior, and a minimal PoC if possible.

## Project maturity and trust
DeepTiz Browser is an early-stage project (the first public release was in December 2026). It is AI-assisted, maintained by a single non-programmer (see [AI_DISCLOSURE.md](AI_DISCLOSURE.md)), and has **not yet received an independent security audit**. Reviews, audits, and reports from experienced developers are very welcome. Treat it as early software and evaluate whether it meets your threat model before using it for sensitive accounts or data.

Extensions are trusted local code. Installed extensions can run content scripts on matching sites and extension/background pages with local-process privileges, local HTTP requests (the native extension fetch bridge is not limited by page CORS), and—when they declare the `proxy` permission—a local loopback proxy for PAC routing. Native messaging, the Chrome Web Store approval process, and Chrome's site-isolation features do not apply. Install only extensions you trust and review their permissions.

## Security model
- Remote sites never get access to the `QWebChannel` `deep` bridge: it is only active on `deeptiz://` pages, and every RPC validates the calling page scheme and owning window.
- Internal pages use strict CSP (`default-src deeptiz:`, `object-src 'none'`, `base-uri 'none'`, `form-action 'none'`).
- Downloads are scanned locally; dangerous/suspicious files require explicit confirmation.
- The Chromium sandbox is never disabled; `--disable-features=Vulkan` is not set. The app runs unprivileged and never stores secrets or tokens in the repository.
- TLS certificate errors are rejected; HTTPS-only mode is enabled by default. DNS-over-HTTPS falls back to system DNS when the configured DoH provider is unreachable.
- Google/YouTube compatibility: to avoid sign-in rejection on older Qt WebEngine builds that report Chromium below 140, the effective reduced User-Agent and high-entropy client hints can be normalized to Chrome 140, and the optional anti-fingerprinting layer reports platform-consistent WebGL strings. On Qt 6.12.1 the engine already reports Chromium 140 natively. This is compatibility normalization, not an independent Chromium version or a claim to be Google Chrome 143. It does not disable the Chromium sandbox or bypass account authentication.

## Local data protection
- On Unix-like systems DeepTiz sets a `0077` umask at startup and restricts its config, data, Chromium profile, and extensions directories to owner-only (`0700`) permissions.
- Private windows use an off-the-record Chromium profile and do not deliberately retain regular browsing history or cookies. This is not proof of no OS-level traces or network identification.
- Exported settings omit service state and local paths (`customWallpaperPath`, `downloadDir`), and imported settings cannot overwrite those keys.
- Extension archives and updates are unpacked with path-traversal checks; update checks enforce HTTPS (except explicit localhost testing), require `SHA256SUMS`, and verify Authenticode signatures on Windows when present. Installers may be unsigned (inspect actual assets and signatures), so an unsigned installer is accepted only after the release `SHA256SUMS` SHA-256 check succeeds; invalid or tampered signatures are rejected.

## Upstream Chromium and Qt security updates
DeepTiz Browser embeds Chromium through Qt WebEngine, so Chromium security fixes arrive through Qt patch releases. `.github/qt-version` pins **Qt 6.12.1** for CI, Linux, and Windows builds. `.github/workflows/upstream-security.yml` runs weekly (and can be dispatched manually), uses `tools/check_qt_update.py --file .github/qt-version` to find the newest Qt 6.12 patch, and opens a pull request updating `.github/qt-version`. The change must pass Linux and Windows CI before merge. For critical advisories, dispatch the workflow manually and cut a release promptly. See [docs/UPSTREAM_UPDATES.md](docs/UPSTREAM_UPDATES.md).

The reviewed 1.2.11 standalone Flatpak bundle uses Flathub's shared `org.kde.Platform` **6.11** runtime and a private exact Qt 6.12.1 / Qt WebEngine 6.140.1 runtime. Updates to the shared runtime do not replace the bundled WebEngine; a newer DeepTiz bundle is required for its Chromium fixes. Windows, direct DEB/AppImage and standalone Flatpak use the bundled reviewed Qt; native tar and Arch packages use a compatible system-installed Qt and receive its security updates through the distribution/provider.

## Code signing, build provenance, and automatic updates
Published releases from v1.1.0 include `SHA256SUMS` in their public asset lists. The final 1.2.11 QA workflows built and tested the reviewed assets, and publication is a separate maintainer step; verify provenance attestations only when actually present. The 1.2.11 build metadata and checksums are not formal GitHub attestations. An actual provenance attestation can record the producing commit and workflow run. If an attestation exists, verify it with GitHub CLI; SHA-256 verification applies to all listed release files:

```bash
gh attestation verify DeepTiz-Browser-1.2.11-linux-x64.AppImage --repo TIZZ13/DeepTiz-Browser
sha256sum -c SHA256SUMS --ignore-missing
```

**Optional signing:** verify detached signatures or Authenticode when actually published/present. Unsigned binaries can trigger Windows SmartScreen; SHA-256 and build provenance are different from a publisher signature.

The built-in updater requires `SHA256SUMS` from the GitHub release and verifies the SHA-256 checksum, and on Windows also verifies Authenticode when the installer is signed. Where an actual Windows installer is unsigned, the updater accepts it after a matching SHA-256 hash from the same GitHub release; that trust model relies on GitHub release integrity and your TLS connection to GitHub. Background update checks are disclosed in [PRIVACY.md](PRIVACY.md) and can be disabled in **Settings → About**.
