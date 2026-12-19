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
