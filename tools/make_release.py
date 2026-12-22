"""Make the Hide Field Icons release zip, laid out so a player extracts it into the game folder (the one that contains End).

    python -I tools/make_release.py VERSION [--dll FILE]

Takes the built mod (build/native/Release/main.dll, or FILE: the very file the game tests ran on) and
build/zip-readme-VERSION.txt. Checks that the source (native/src/dllmain.cpp) and the DLL both say VERSION. Writes
build/release/HideFieldIcons-VERSION.zip and prints its files with their SHA-256. Ships none of the game's files.
"""
import hashlib
import re
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MOD = "End/Binaries/Win64/ue4ss/Mods/HideFieldIcons"
PAGE = "End/Mods/HideFieldIcons"      # the settings: the INI, and the page reLink shows for it


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith("-"):
        sys.exit(__doc__)
    version = args[0]
    dll = Path(args[args.index("--dll") + 1]) if "--dll" in args else ROOT / "build/native/Release/main.dll"
    readme = ROOT / f"build/zip-readme-{version}.txt"
    for p in (dll, readme):
        if not p.is_file():
            sys.exit(f"missing {p}: build the mod (native/Build.ps1) and write the zip readme first")

    src = re.search(r'constexpr const char\* Version = "([^"]+)"', (ROOT / "native/src/dllmain.cpp").read_text(encoding="utf-8"))
    data = dll.read_bytes()
    if not src or src.group(1) != version:
        sys.exit(f"native/src/dllmain.cpp says {src and src.group(1)}, not {version}")
    if f"Hide Field Icons ".encode() not in data or version.encode() not in data:
        sys.exit(f"{dll} does not say Hide Field Icons {version}: rebuild it")

    entries = [(f"{MOD}/dlls/main.dll", data),
               (f"{MOD}/enabled.txt", b""),
               *((f"{PAGE}/{n}", (ROOT / "package" / PAGE / n).read_bytes()) for n in ("HideFieldIcons.ini", "reFramework.json")),
               ("Hide Field Icons - README.txt", readme.read_bytes()),
               ("Hide Field Icons - LICENSE.txt", (ROOT / "LICENSE").read_bytes())]
    out = ROOT / f"build/release/HideFieldIcons-{version}.zip"
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(".tmp")
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as z:
        for arc, blob in entries:
            if arc.endswith((".txt", ".ini")):
                blob = blob.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
            z.writestr(arc, blob)
            print(f"{hashlib.sha256(blob).hexdigest()[:16]}  {len(blob):>8}  {arc}")
    tmp.replace(out)
    print(f"{out}  {out.stat().st_size} bytes  sha256 {hashlib.sha256(out.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()
