#!/usr/bin/env python3
"""Install the official Qt WebEngine extension into a Qt prefix used by CI.

Qt 6.12.x publishes WebEngine as an extension archive whose repository layout
differs from what aqtinstall 3.3.x understands; on Windows Qt 6.12 also moved
the desktop base repository to an architecture-specific directory that
aqtinstall 3.3.x cannot resolve. Linux CI lets install-qt-action install the
base, qtwebchannel and qtpositioning, then runs this script to fetch and verify
the official Qt WebEngine archives for the same pinned version into
QT_ROOT_DIR. Windows CI uses --include-windows-base so the same script installs
the base, qtwebchannel, qtpositioning and WebEngine archives into a clean
prefix.

Only official Qt repositories (or their mirrors) are used. Archive checksums
are verified against the SHA-1 files published next to the archives.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from dataclasses import dataclass
from pathlib import Path

DEFAULT_MIRRORS = (
    "https://download.qt.io",
    "https://mirrors.ustc.edu.cn/qtproject",
    "https://mirrors.dotsrc.org/qtproject",
)
USER_AGENT = "DeepTiz-WebEngine-Installer/1.0"


class NotFound(RuntimeError):
    pass


@dataclass(frozen=True)
class ExtensionPackage:
    name: str
    version: str
    archives: tuple[str, ...]


@dataclass(frozen=True)
class Platform:
    os_root: str
    extension_arch: str
    package_suffix: str
    validation_globs: tuple[str, ...]


PLATFORMS = {
    "linux": Platform(
        os_root="linux_x64",
        extension_arch="x86_64",
        package_suffix="linux_gcc_64",
        validation_globs=(
            "libQt6WebEngineCore.so*",
            "libQt6WebEngineWidgets.so*",
            "QtWebEngineProcess*",
        ),
    ),
    "windows": Platform(
        os_root="windows_x86",
        extension_arch="msvc2022_64",
        package_suffix="win64_msvc2022_64",
        validation_globs=(
            "Qt6WebEngineCore.dll",
            "Qt6WebEngineCore.lib",
            "Qt6WebEngineWidgets.dll",
            "QtWebEngineProcess.exe",
        ),
    ),
}


def http_get(url: str, *, timeout: int = 45, retries: int = 3) -> bytes:
    last_error: Exception | None = None
    for attempt in range(retries):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(request, timeout=timeout) as response:
                return response.read()
        except urllib.error.HTTPError as error:
            if error.code == 404:
                raise NotFound(url) from error
            last_error = error
        except Exception as error:  # network errors, timeouts, TLS errors
            last_error = error
        if attempt + 1 < retries:
            time.sleep(1 + attempt)
    raise RuntimeError(f"GET {url} failed: {last_error}")


def version_code(version: str) -> str:
    parts = version.strip().split(".")
    if len(parts) < 3 or not all(part.isdigit() for part in parts[:3]):
        raise ValueError(f"Unsupported Qt version format: {version!r}")
    return "".join(parts[:3])


def parse_package(xml_data: bytes, package_suffix: str) -> ExtensionPackage | None:
    root = ET.fromstring(xml_data)
    for update in root.findall("PackageUpdate"):
        name = (update.findtext("Name") or "").strip()
        if not name.endswith("." + package_suffix) or "debug_information" in name:
            continue
        version = (update.findtext("Version") or "").strip()
        raw_archives = (update.findtext("DownloadableArchives") or "").strip()
        archives = tuple(
            archive.strip()
            for archive in raw_archives.split(",")
            if archive.strip() and "debug-symbols" not in archive
        )
        if version and archives:
            return ExtensionPackage(name=name, version=version, archives=archives)
    return None


def discover(
    mirrors: tuple[str, ...],
    version: str,
    platform: Platform,
) -> tuple[str, str, ExtensionPackage]:
    code = version_code(version)
    errors: list[str] = []
    for base in mirrors:
        base = base.rstrip("/")
        root_rel = (
            f"online/qtsdkrepository/{platform.os_root}/extensions/qtwebengine/"
            f"{code}"
        )
        root_url = f"{base}/{root_rel}"
        candidates = [f"{root_url}/{platform.extension_arch}/Updates.xml"]
        try:
            listing = http_get(f"{root_url}/", timeout=30).decode("utf-8", "replace")
            build_dirs = sorted(set(re.findall(r'(\d{5})/"', listing)), reverse=True)
            candidates.extend(
                f"{root_url}/{build}/{platform.extension_arch}/Updates.xml"
                for build in build_dirs
            )
        except (NotFound, RuntimeError) as error:
            errors.append(str(error))
        for xml_url in candidates:
            try:
                xml_data = http_get(xml_url, timeout=45)
            except (NotFound, RuntimeError) as error:
                errors.append(str(error))
                continue
            package = parse_package(xml_data, platform.package_suffix)
            if package:
                rel_dir = xml_url[len(base) + 1 :].rsplit("/", 1)[0]
                rel_dir = f"{rel_dir}/{package.name}"
                return base, rel_dir, package
    details = "; ".join(errors[-4:]) if errors else "no matching package"
    raise RuntimeError(
        f"Could not find Qt WebEngine {version} ({platform.package_suffix}) "
        f"on any mirror: {details}"
    )


def discover_windows_base(
    mirrors: tuple[str, ...],
    version: str,
) -> tuple[str, str, list[ExtensionPackage]]:
    code = version_code(version)
    root_rel = (
        f"online/qtsdkrepository/windows_x86/desktop/qt6_{code}/"
        f"qt6_{code}_msvc2022_64"
    )
    wanted = {
        f"qt.qt6.{code}.win64_msvc2022_64",
        f"qt.qt6.{code}.addons.qtwebchannel.win64_msvc2022_64",
        f"qt.qt6.{code}.addons.qtpositioning.win64_msvc2022_64",
    }
    errors: list[str] = []
    for base in mirrors:
        base = base.rstrip("/")
        xml_url = f"{base}/{root_rel}/Updates.xml"
        try:
            xml_data = http_get(xml_url, timeout=45)
        except (NotFound, RuntimeError) as error:
            errors.append(str(error))
            continue
        root = ET.fromstring(xml_data)
        packages: list[ExtensionPackage] = []
        found_names: set[str] = set()
        for update in root.findall("PackageUpdate"):
            name = (update.findtext("Name") or "").strip()
            if name not in wanted or name in found_names:
                continue
            raw_archives = (update.findtext("DownloadableArchives") or "").strip()
            archives = tuple(
                cleaned
                for archive in raw_archives.split(",")
                if (cleaned := archive.strip())
                and "debug" not in cleaned
                and not cleaned.startswith("qtdoc-")
                and not cleaned.startswith("qttranslations-")
                and not cleaned.startswith("opengl32sw-")
            )
            if not archives:
                continue
            item_version = (update.findtext("Version") or "").strip()
            if not item_version:
                continue
            packages.append(
                ExtensionPackage(name=name, version=item_version, archives=archives)
            )
            found_names.add(name)
        if wanted.issubset(found_names):
            return base, root_rel, packages
        errors.append(
            f"{xml_url}: missing packages {', '.join(sorted(wanted - found_names))}"
        )
    details = "; ".join(errors[-4:]) if errors else "no matching package"
    raise RuntimeError(
        f"Could not find Qt base {version} (win64_msvc2022_64) on any mirror: "
        f"{details}"
    )


def archive_url(mirror: str, rel_dir: str, filename: str) -> str:
    quoted = "/".join(urllib.parse.quote(part) for part in filename.split("/"))
    return f"{mirror.rstrip('/')}/{rel_dir}/{quoted}"


def fetch_checksum(
    mirrors: tuple[str, ...], rel_dir: str, filename: str
) -> str | None:
    for mirror in mirrors:
        try:
            data = http_get(archive_url(mirror, rel_dir, filename + ".sha1"), timeout=30)
        except (NotFound, RuntimeError):
            continue
        match = re.search(rb"\b[0-9a-fA-F]{40}\b", data)
        if match:
            return match.group(0).decode("ascii").lower()
    return None


def download_archive(
    mirrors: tuple[str, ...],
    preferred: str,
    rel_dir: str,
    filename: str,
    destination: Path,
    expected_sha1: str | None,
) -> int:
    ordered = [preferred] + [mirror for mirror in mirrors if mirror != preferred]
    last_error: Exception | None = None
    for mirror in ordered:
        url = archive_url(mirror, rel_dir, filename)
        try:
            request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            digest = hashlib.sha1()
            total = 0
            with urllib.request.urlopen(request, timeout=60) as response:
                with destination.open("wb") as output:
                    while True:
                        chunk = response.read(1024 * 1024)
                        if not chunk:
                            break
                        output.write(chunk)
                        digest.update(chunk)
                        total += len(chunk)
            if expected_sha1 and digest.hexdigest().lower() != expected_sha1:
                raise RuntimeError(
                    f"SHA-1 mismatch for {filename}: expected {expected_sha1}, "
                    f"got {digest.hexdigest()}"
                )
            return total
        except Exception as error:  # retry with the next mirror
            last_error = error
            if destination.exists():
                destination.unlink()
    raise RuntimeError(f"Failed to download {filename}: {last_error}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="Qt version, e.g. 6.12.1")
    parser.add_argument(
        "--target",
        default=os.environ.get("QT_ROOT_DIR", ""),
        help="Qt prefix directory (defaults to QT_ROOT_DIR)",
    )
    parser.add_argument(
        "--platform",
        choices=sorted(PLATFORMS),
        default="windows" if sys.platform == "win32" else "linux",
    )
    parser.add_argument(
        "--base-url",
        action="append",
        dest="mirrors",
        help="Qt mirror base URL (repeatable; defaults to official + fallbacks)",
    )
    parser.add_argument(
        "--include-windows-base",
        action="store_true",
        help=(
            "Windows only: also install the Qt base, qtwebchannel and "
            "qtpositioning archives (needed for Qt 6.12+ CI prefixes)"
        ),
    )
    parser.add_argument(
        "--list-only",
        action="store_true",
        help="Resolve and print the package plan without downloading",
    )
    args = parser.parse_args()

    mirrors = tuple(args.mirrors) if args.mirrors else DEFAULT_MIRRORS
    platform = PLATFORMS[args.platform]
    install_windows_base = args.include_windows_base and args.platform == "windows"
    base_packages: list[ExtensionPackage] = []
    base_rel_dir = ""
    base_mirror = ""
    if install_windows_base:
        base_mirror, base_rel_dir, base_packages = discover_windows_base(
            mirrors, args.version
        )
        for base_package in base_packages:
            print(
                f"Qt base {args.version}: {base_package.name} "
                f"archives: {', '.join(base_package.archives)}"
            )
        preferred_mirrors = (base_mirror,) + tuple(
            mirror for mirror in mirrors if mirror != base_mirror
        )
    else:
        preferred_mirrors = mirrors
    preferred, rel_dir, package = discover(preferred_mirrors, args.version, platform)
    print(
        f"Qt WebEngine {args.version}: {package.name} "
        f"(mirror {preferred}) archives: {', '.join(package.archives)}"
    )
    if args.list_only:
        return 0

    if not args.target:
        parser.error("--target or QT_ROOT_DIR is required")
    target = Path(args.target).resolve()
    target.mkdir(parents=True, exist_ok=True)

    try:
        import py7zr
    except ImportError as error:
        raise SystemExit(
            "py7zr is required (install it with: python -m pip install py7zr)"
        ) from error

    def install_package(
        temp: Path,
        mirror_preference: str,
        package_rel_dir: str,
        item: ExtensionPackage,
    ) -> None:
        for archive in item.archives:
            filename = item.version + archive
            expected = fetch_checksum(mirrors, package_rel_dir, filename)
            if expected is None:
                print(
                    f"WARNING: no SHA-1 sidecar found for {filename}",
                    file=sys.stderr,
                )
            destination = temp / filename
            size = download_archive(
                mirrors,
                mirror_preference,
                package_rel_dir,
                filename,
                destination,
                expected,
            )
            checksum_note = " (SHA-1 verified)" if expected else ""
            print(
                f"Downloaded {filename}: {size / (1024 * 1024):.1f} MiB"
                f"{checksum_note}"
            )
            with py7zr.SevenZipFile(str(destination), mode="r") as archive_file:
                archive_file.extractall(path=str(target))
            destination.unlink(missing_ok=True)

    with tempfile.TemporaryDirectory(prefix="qtwebengine-") as temp_dir:
        temp = Path(temp_dir)
        for base_package in base_packages:
            install_package(
                temp,
                base_mirror,
                f"{base_rel_dir}/{base_package.name}",
                base_package,
            )
        install_package(temp, preferred, rel_dir, package)

    missing = []
    validation_globs = list(platform.validation_globs)
    if install_windows_base:
        validation_globs += [
            "bin/Qt6Core.dll",
            "bin/Qt6Widgets.dll",
            "bin/Qt6Svg.dll",
            "bin/Qt6WebChannel.dll",
            "lib/cmake/Qt6/Qt6Config.cmake",
            "lib/cmake/Qt6Qml/Qt6QmlConfig.cmake",
            "lib/cmake/Qt6WebChannel/Qt6WebChannelConfig.cmake",
        ]
    for pattern in validation_globs:
        if not list(target.rglob(pattern)):
            missing.append(pattern)
    if missing:
        raise RuntimeError(
            "Qt archives were extracted, but expected files are missing "
            f"under {target}: {', '.join(missing)}"
        )
    print(f"Installed Qt {args.version} (WebEngine and base: {install_windows_base}) into {target}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (NotFound, RuntimeError, ValueError, ET.ParseError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        raise SystemExit(1)
