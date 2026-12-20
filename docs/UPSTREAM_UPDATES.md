# Upstream Chromium and Qt security updates

DeepTiz Browser uses **Qt 6 Widgets + Qt WebEngine**, which embeds Chromium. Chromium security fixes (including 0-day fixes) reach the engine through new Qt patch releases, so the project tracks the latest **Qt 6.8 LTS** patch release.

## Single source of truth

- `.github/qt-version` contains the Qt version used by CI and release builds.
- `.github/workflows/ci.yml` and `.github/workflows/release.yml` read that file before `install-qt-action`; there is no duplicated hard-coded version.
- `.github/workflows/upstream-security.yml` runs weekly (Monday, 05:23 UTC) and on demand (`workflow_dispatch`).

## Automated update flow

1. The workflow installs `aqtinstall` and runs `python3 tools/check_qt_update.py --update-file .github/qt-version`.
2. The script queries `aqt list-qt linux desktop` and picks the newest patch in the current `major.minor` line (for example `6.8.7` over `6.8.3`).
3. If a newer patch exists, the workflow opens or updates a pull request on branch `security/qt-<version>` with the version bump and a note about Qt/Chromium security fixes.
4. CI builds and tests both Linux and Windows against the proposed Qt version. The PR is merged only after both jobs are green.

You can run the check locally:

```bash
python3 -m pip install --user aqtinstall
python3 tools/check_qt_update.py --update-file .github/qt-version
```

For critical Qt/Chromium advisories, trigger **Actions → Upstream Qt/Chromium security** manually and release as soon as CI passes.

> Note: Qt WebEngine does not support swapping Chromium independently from Qt. Updating to the latest Qt LTS patch release is the supported way to receive Chromium security fixes.
