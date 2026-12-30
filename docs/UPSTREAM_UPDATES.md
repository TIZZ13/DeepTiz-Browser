# Upstream Chromium and Qt security updates

DeepTiz Browser uses **Qt 6 Widgets + Qt WebEngine**, which embeds Chromium. Chromium security fixes (including 0-day fixes) reach the engine through new Qt patch releases, so the project tracks the latest patch in the **Qt 6.12** line (`.github/qt-version` currently pins `6.12.1`, which embeds Chromium 140).

## Single source of truth

- `.github/qt-version` contains the Qt version used by CI and release builds (Linux, Windows, and AppImage). Read the current pin in that file; a package’s actual embedded engine and host runtime may differ.
- `.github/workflows/ci.yml` and `.github/workflows/release.yml` read that file before `install-qt-action`; there is no duplicated hard-coded version.
- `.github/workflows/upstream-security.yml` runs weekly (Monday, 05:23 UTC) and on demand (`workflow_dispatch`).

## Automated update flow

1. The workflow installs `aqtinstall` and runs `python3 tools/check_qt_update.py --file .github/qt-version`.
2. The script queries `aqt list-qt linux desktop` and picks the newest patch in the current `major.minor` line (for example `6.12.2` over `6.12.1`).
3. If a newer patch exists, the workflow opens or updates a pull request on branch `security/qt-<version>` with the version bump and a note about Qt/Chromium security fixes.
4. CI builds and tests both Linux and Windows against the proposed Qt version. Review the PR and require successful CI before merging; a version check alone is not evidence that every vulnerability or package issue is fixed.

You can run the check locally:

```bash
python3 -m pip install --user aqtinstall
python3 tools/check_qt_update.py --file .github/qt-version
```

For critical Qt/Chromium advisories, trigger **Actions → Upstream security updates** manually and release as soon as CI passes.

> Note: Qt WebEngine does not support swapping Chromium independently from Qt. Updating to the latest Qt patch release is the supported way to receive Chromium security fixes.
>
> Linux Flatpak bundles are built against Flathub's `org.kde.Platform`, `org.kde.Sdk` and `io.qt.qtwebengine.BaseApp` (`6.11` at the time of 1.2.2) because that is the newest branch available on Flathub; their engine updates arrive through `flatpak update` from Flathub, not from `.github/qt-version`. Native CI, `.deb`, `.tar.gz`, AppImage and Windows builds use the pinned Qt 6.12.x line. Qt 6.12.1's Chromium 140 can still lag behind the newest upstream Chrome release; the project tracks the Qt patch cadence and publishes this limitation openly.
