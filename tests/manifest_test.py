"""The reLink settings page (package/.../reFramework.json) against the INI beside it, what the mod reads (settings.hpp),
the DLL's version and reLink 2.0.3's limits. Usage: python -I tests/manifest_test.py"""
import configparser
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MOD = ROOT / "package/End/Mods/HideFieldIcons"
failures = []


def check(ok, what):
    if not ok:
        failures.append(what)


def plain(s, limit, what):
    check(0 < len(s) <= limit and "\n" not in s and "<" not in s and not s.startswith("$"), f"{what}: {s!r} ({len(s)} of {limit})")


def word(s):
    return re.sub(r"[ _-]", "", s).lower()


text = (MOD / "reFramework.json").read_text(encoding="utf-8")
page = json.loads(text)
ini = configparser.ConfigParser(interpolation=None)
ini.read(MOD / page["config"]["file"], encoding="utf-8")
section = page["config"]["section"]
parser = (ROOT / "native/src/settings.hpp").read_text(encoding="utf-8")
version = re.search(r'constexpr const char\* Version = "([^"]+)"', (ROOT / "native/src/dllmain.cpp").read_text(encoding="utf-8")).group(1)

check(len(text) <= 64 * 1024, "the page is within 64 KiB")
check(re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9._-]{0,63}", page["id"]) is not None, "the mod's id")
for key, limit in (("name", 28), ("version", 24), ("author", 40), ("description", 128)):
    plain(page[key], limit, key)
check(page["version"] == version, f"version {page['version']}, the DLL's {version}")
check(ini.has_section(section), f"section {section}")
keys = set()
for s in page["settings"]:
    i = s["id"]
    plain(s["label"], 32, f"{i} label")
    plain(s["help"], 128, f"{i} help")
    check(s.get("apply") == "live", f"{i}: the mod reads its file again, so it applies live")
    check(f'key == "{word(s["key"])}"' in parser, f"{i}: the mod does not read {s['key']}")
    keys.add(s["key"].lower())
    check(2 <= len(s["choices"]) <= 128 and len(set(s["choices"])) == len(s["choices"]), f"{i} choices")
    for c in s["choices"]:
        plain(c, 24, f"{i} choice")
        check(f'value == "{word(c)}"' in parser or (i == "keyboardKey" and re.fullmatch("[A-Z]", c)), f"{i}: the mod does not know {c}")
    check(s["default"] in s["choices"] and ini.get(section, s["key"], fallback=None) == s["default"], f"{i}: the INI's value is not the default")
check(set(ini.options(section)) == keys, "the INI and the page have the same settings")

print(f"manifest test: {len(page['settings'])} settings, {len(failures)} failed")
for f in failures:
    print("   FAIL", f)
sys.exit(1 if failures else 0)
