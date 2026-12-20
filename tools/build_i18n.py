#!/usr/bin/env python3
"""Build split i18n assets from resources/i18n.json.

Outputs:
  resources/i18n/meta.json          language list and default language
  resources/i18n/<code>.json        flat dictionary per language (for C++ I18n)
  resources/scripts/i18n/<code>.js  per-language script (lazy-loaded by internal pages)
  resources/scripts/i18n-data.js    small metadata script (no dictionaries)
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "resources", "i18n.json")


def dump(obj):
    return json.dumps(obj, ensure_ascii=False, separators=(",", ":"))


def main():
    with open(SRC, encoding="utf-8") as f:
        root = json.load(f)
    default = root.get("default", "en")
    languages = root.get("languages", [])
    dicts = root.get("dict", {})

    i18n_dir = os.path.join(ROOT, "resources", "i18n")
    scripts_dir = os.path.join(ROOT, "resources", "scripts", "i18n")
    os.makedirs(i18n_dir, exist_ok=True)
    os.makedirs(scripts_dir, exist_ok=True)

    meta = {"default": default, "languages": languages}
    with open(os.path.join(i18n_dir, "meta.json"), "w", encoding="utf-8") as f:
        f.write(dump(meta) + "\n")
    with open(os.path.join(ROOT, "resources", "scripts", "i18n-data.js"), "w", encoding="utf-8") as f:
        f.write("window.__DT_I18N=" + dump({**meta, "dict": {}}) + ";\n")

    codes = []
    for lang in languages:
        code = lang.get("code")
        if not code:
            continue
        codes.append(code)
        d = dicts.get(code, {})
        payload = dump(d)
        with open(os.path.join(i18n_dir, code + ".json"), "w", encoding="utf-8") as f:
            f.write(payload + "\n")
        with open(os.path.join(scripts_dir, code + ".js"), "w", encoding="utf-8") as f:
            f.write("window.__DT_I18N_LANG=window.__DT_I18N_LANG||{};"
                    "window.__DT_I18N_LANG[\"" + code + "\"]=" + payload + ";\n")

    # Keep resources/resources.qrc in sync with the generated language files.
    qrc_path = os.path.join(ROOT, "resources", "resources.qrc")
    with open(qrc_path, encoding="utf-8") as f:
        qrc = f.read()
    json_entries = "\n".join("        <file>i18n/%s.json</file>" % c for c in codes)
    js_entries = "\n".join("        <file>scripts/i18n/%s.js</file>" % c for c in codes)
    if "<file>i18n/meta.json</file>" not in qrc:
        qrc = qrc.replace("        <file>i18n.json</file>\n",
                          "        <file>i18n/meta.json</file>\n" + json_entries + "\n", 1)
        qrc = qrc.replace("        <file>scripts/i18n-data.js</file>\n",
                          "        <file>scripts/i18n-data.js</file>\n" + js_entries + "\n", 1)
        with open(qrc_path, "w", encoding="utf-8") as f:
            f.write(qrc)
    print("built i18n for %d languages" % len(codes))


if __name__ == "__main__":
    sys.exit(main())
