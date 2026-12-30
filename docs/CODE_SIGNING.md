# Release verification and code signing

The 1.2.11 release contains six reviewed Windows/Linux formats and optional Arch/CachyOS native packages. The `.github/workflows/ci.yml` and manually triggered `.github/workflows/release.yml` perform source builds/tests. The separate final QA branches produced artifacts only after their source/notice and actual launch gates passed. Tags and checks do not automatically publish a GitHub Release; maintainer publication of reviewed assets is a separate explicit step. Final build recipes and corresponding third-party sources are attached.

For an actual downloaded release asset, verify the attached `SHA256SUMS`:

```bash
sha256sum --check --ignore-missing SHA256SUMS
```

SHA-256 verifies that bytes match the listed digest, not a publisher’s identity or absence of vulnerabilities. GitHub provenance attestations and detached/code signatures are independent optional evidence; verify them only when actually created/present for that asset. The 1.2.11 Windows installer is unsigned; the build/QA reports and checksum file are not independent publisher signatures or formal GitHub attestation. Earlier versions' workflows/asset lists differ. The exact bundled runtime has proprietary codec support disabled; corresponding third-party source and license notices accompany the release.

## Automatic updates in the browser

`src/updatemanager.cpp` implements background updates:

- Setting `autoUpdate` (default `true`, **Settings → About → Updates**) enables a check 8 seconds after startup and then every 6 hours. The switch can be turned off.
- The manager requests the latest release metadata from the GitHub Releases API and selects: Windows `*-win64-setup.exe`; Linux AppImage `*-linux-x64.AppImage` when running from `$APPIMAGE`; Linux `*-amd64.deb` when the browser is a system install under `/usr` or `/opt`; otherwise the portable `*-linux-x64.tar.gz`.
- Flatpak installs (detected via `FLATPAK_ID` or `/.flatpak-info`) do not use the in-app updater; standalone bundles downloaded from GitHub need a newly downloaded bundle installed with `flatpak install --user --or-update ./DeepTiz-Browser-<published-version>-linux-x64.flatpak`. `flatpak update` can update runtimes and apps from maintained remotes; it does not promise a new version of this standalone GitHub app bundle.
- Downloads are checked against the release's `SHA256SUMS` asset (required; missing checksums reject the update).
- On Windows the installer is verified with Authenticode (`WinVerifyTrust`) before launch when it is signed. If a published installer has no signature, it is accepted after the release `SHA256SUMS` SHA-256 check matches; an invalid or tampered signature always rejects installation.
- Trust model: checksums and provenance attestations come from the same GitHub release and establish integrity/CI origin, not publisher identity. The browser does not independently verify GitHub attestations at install time; when a real attestation is available, users may verify it with `gh attestation verify`, or build from source. The 1.2.11 isolated tests verified an actual Windows installer upgrade and an earlier native portable Linux upgrade; automatic reopening was not observed, so open DeepTiz manually if needed.
- When a verified update is ready the user is asked to install and restart. Linux portable updates replace the executable atomically; AppImage updates replace the `$APPIMAGE` file atomically; Linux system `.deb` installs use `pkexec dpkg -i`; Windows runs the setup in silent mode.

Testing/override environment variables: `DEEPTIZ_UPDATE_URL` (release JSON URL; plain HTTP is accepted only for localhost/127.0.0.1/::1 tests), `DEEPTIZ_NO_UPDATE_PROMPT=1`, `DEEPTIZ_UPDATE_INITIAL_DELAY_MS`, `DEEPTIZ_UPDATE_INTERVAL_SECS`.

Privacy: update checks contact GitHub and reveal the user's IP to GitHub. They are disclosed in `PRIVACY.md` and can be disabled with the `autoUpdate` switch.
