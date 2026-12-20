# Code signing, checksums and automatic updates

## Release assets

Every release publishes:

- Windows: `DeepTiz-Browser-<version>-win64-setup.exe`, `DeepTiz-Browser-<version>-win64.zip`
- Linux: `DeepTiz-Browser-<version>-linux-amd64.deb`, `DeepTiz-Browser-<version>-linux-x64.tar.gz`, `DeepTiz-Browser-<version>-linux-x64.AppImage`, `DeepTiz-Browser-<version>-linux-x64.flatpak`
- `SHA256SUMS` and optional `*.asc` detached GPG signatures

## Linux

`packaging/linux/sign.sh release-assets` writes `SHA256SUMS` for all release files and, if the `GPG_PRIVATE_KEY` secret is configured in CI, imports the key into a temporary `GNUPGHOME` and creates armored detached signatures (`<file>.asc` and `SHA256SUMS.asc`). Optional `GPG_PASSPHRASE` is supported.

Publish the public key so users can verify downloads:

```bash
gpg --verify SHA256SUMS.asc SHA256SUMS
sha256sum -c SHA256SUMS
```

## Windows

`packaging/windows/sign.ps1 -Files <files...>` signs executables with `signtool.exe` (`/fd sha256 /td sha256 /tr http://timestamp.digicert.com`). It is called by `packaging/windows/package.ps1` (for the browser binary) and by the release workflow (for the installer). It supports either:

- `WINDOWS_PFX_BASE64` + `WINDOWS_PFX_PASSWORD` — base64-encoded PFX certificate and its password;
- or `WINDOWS_CERT_THUMBPRINT` — a certificate installed in the runner's certificate store.

If neither secret is configured, signing is skipped gracefully and the workflow still succeeds. A trusted OV/EV code-signing certificate is required to silence Windows SmartScreen/Unknown Publisher warnings; a self-signed certificate does not provide trust.

## Automatic updates in the browser

`src/updatemanager.cpp` implements background updates:

- Setting `autoUpdate` (default `true`, **Settings → About → Updates**) enables a check 8 seconds after startup and then every 6 hours. The switch can be turned off.
- The manager requests the latest release metadata from the GitHub Releases API and selects: Windows `*-win64-setup.exe`; Linux AppImage `*-linux-x64.AppImage` when running from `$APPIMAGE`; Linux `*-amd64.deb` when the browser is a system install under `/usr` or `/opt`; otherwise the portable `*-linux-x64.tar.gz`.
- Flatpak installs (detected via `FLATPAK_ID` or `/.flatpak-info`) do not use the in-app updater; the UI reports that updates are delivered by `flatpak update`.
- Downloads are checked against the release's `SHA256SUMS` asset (required; missing checksums reject the update).
- On Windows the installer is verified with Authenticode (`WinVerifyTrust`) before launch when it is signed. Official releases are currently unsigned, so an unsigned installer is accepted after the release `SHA256SUMS` SHA-256 check matches; an invalid or tampered signature always rejects installation.
- When a verified update is ready the user is asked to install and restart. Linux portable updates replace the executable atomically; AppImage updates replace the `$APPIMAGE` file atomically; Linux system `.deb` installs use `pkexec dpkg -i`; Windows runs the setup in silent mode.

Testing/override environment variables: `DEEPTIZ_UPDATE_URL` (release JSON URL; plain HTTP is accepted only for localhost/127.0.0.1/::1 tests), `DEEPTIZ_NO_UPDATE_PROMPT=1`, `DEEPTIZ_UPDATE_INITIAL_DELAY_MS`, `DEEPTIZ_UPDATE_INTERVAL_SECS`.

Privacy: update checks contact GitHub and reveal the user's IP to GitHub. They are disclosed in `PRIVACY.md` and can be disabled with the `autoUpdate` switch.
