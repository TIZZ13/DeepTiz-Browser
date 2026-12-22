#!/usr/bin/env python3
"""Check the latest Qt patch release in the current Qt major.minor line using aqtinstall.

Used by .github/workflows/upstream-security.yml to open a PR when a newer Qt
WebEngine security patch is available. Qt WebEngine embeds Chromium, so Qt
patch releases are the supported way to pull Chromium security fixes.
"""
import argparse
import os
import re
import subprocess
import sys

VERSION_RE = re.compile(r"^\d+\.\d+\.\d+$")


def parse_versions(text):
    return [v for v in (line.strip() for line in text.splitlines()) if VERSION_RE.match(v)]


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--file", default=".github/qt-version")
    ap.add_argument("--channel", default="", help="major.minor (defaults to the line in --file)")
    ap.add_argument("--list-command", default="aqt list-qt linux desktop")
    args = ap.parse_args()

    current = open(args.file, encoding="utf-8").read().strip() if os.path.exists(args.file) else ""
    channel = args.channel or ".".join(current.split(".")[:2])
    if not re.match(r"^\d+\.\d+$", channel):
        print("Could not determine Qt release line", file=sys.stderr)
        return 2
    cmd = args.list_command.split()
    out = subprocess.run(cmd, check=True, text=True, capture_output=True).stdout
    versions = [v for v in parse_versions(out) if v.startswith(channel + ".")]
    if not versions:
        print(f"No Qt versions found for channel {channel}", file=sys.stderr)
        return 1
    latest = max(versions, key=vkey)
    print(f"current={current or '(none)'} latest={latest} channel={channel}")
    if current != latest:
        with open(args.file, "w", encoding="utf-8") as f:
            f.write(latest + "\n")
        print(f"updated {args.file} -> {latest}")
    else:
        print("already up to date")
    return 0


if __name__ == "__main__":
    sys.exit(main())
