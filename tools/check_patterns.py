"""Offline check of Hide Field Icons' one code pattern against game executables.

    python -I tools/check_patterns.py <ff7rebirth_.exe> [<another exe> ...]

Reads each file only. The mod finds the async loader's per-thread slot (native/src/game_thread.hpp) by a byte pattern
that must match exactly once in the .text section, then reads the slot from that code; without it the mod does nothing.
This prints, for each file, how many times the pattern matches and the slot it would read. Exit code 0 when the pattern
is unique in every file given. (From Mastering Materia's check, which also covers its other patterns.)
"""
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def regex(pattern):
    parts = []
    for tok in pattern.split():
        parts.append(b"." if tok == "??" else re.escape(bytes([int(tok, 16)])))
    return re.compile(b"".join(parts), re.DOTALL)


def text_section(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    count = struct.unpack_from("<H", data, pe + 6)[0]
    opt = struct.unpack_from("<H", data, pe + 20)[0]
    image_base = struct.unpack_from("<Q", data, pe + 24 + 24)[0]
    sec = pe + 24 + opt
    for i in range(count):
        name, vsize, va, rsize, raw = struct.unpack_from("<8sIIII", data, sec + i * 40)
        if name.rstrip(b"\0") == b".text":
            return image_base, va, raw, min(vsize, rsize)
    raise SystemExit("no .text section")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    gt = (ROOT / "native" / "src" / "game_thread.hpp").read_text(encoding="utf-8")
    flush_pat = re.search(r'FlushPattern =\s*"([0-9A-F? ]+)"', gt).group(1)
    ok = True
    for path in sys.argv[1:]:
        data = pathlib.Path(path).read_bytes()
        base, va, raw, size = text_section(data)
        text = data[raw:raw + size]
        starts = [m.start() for m in regex(flush_pat).finditer(text)]
        line = f"{path}\n  LoaderFlush {len(starts)} match(es)"
        if len(starts) == 1:
            f = starts[0]
            good = text[f + 0xAC:f + 0xAE] == b"\x8B\x0D"
            disp = struct.unpack_from("<i", text, f + 0xAE)[0]
            slot_rva = va + f + 0xAC + 6 + disp
            line += f" at {hex(base + va + f)}; thread slot rva {hex(slot_rva)}" + ("" if good else " (NOT a mov ecx,[rip+x])")
            ok &= good
        print(line)
        ok &= len(starts) == 1
    print("unique in every file" if ok else "NOT unique in every file")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
