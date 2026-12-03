"""textcheck: every menu string in a built .upd uses only characters its language's font is known to draw.

    python3 textcheck.py stock.upd built.upd

"Known to draw" = used somewhere in that language's stock string table: Leica
shows those strings, so the font has those glyphs. A character outside that set
may still exist in the font (the font format isn't decoded), but it is not
proven, so it fails. String tables (NDATA): 367 u32 offsets each; JPN is
Shift-JIS, ENG/FRA/DEU/ESP/ITA single-byte, CHS/CHT/KOR/RUS UTF-16BE
(notes/auto-iso.md, notes/menu.md).
"""

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from x2upd import upd  # noqa: E402

TABLES = {"JPN": (0x16400, "shift_jis"), "ENG": (0x1FC00, "latin-1"), "FRA": (0x29400, "latin-1"),
          "DEU": (0x32E00, "latin-1"), "ESP": (0x3C800, "latin-1"), "CHS": (0x4EE00, "utf-16-be"),
          "CHT": (0x62400, "utf-16-be"), "KOR": (0x73200, "utf-16-be"), "ITA": (0x7CE00, "latin-1"),
          "RUS": (0x87400, "utf-16-be")}
COUNT = 367


def strings(nd: bytes, base: int, enc: str) -> list[str]:
    out = []
    for off in struct.unpack_from(f"<{COUNT}I", nd, base):
        a = base + off
        if enc == "utf-16-be":
            end = a
            while nd[end:end + 2] != b"\0\0":
                end += 2
        else:
            end = nd.index(b"\0", a)
        out.append(nd[a:end].decode(enc, errors="replace"))
    return out


def ndata(path: str) -> bytes:
    return {(s.name or "main").lower(): s.body for s in upd.parse(Path(path).read_bytes())}["ndata"]


def main() -> None:
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    stock, built = ndata(sys.argv[1]), ndata(sys.argv[2])
    bad = 0
    for lang, (base, enc) in TABLES.items():
        known = set("".join(strings(stock, base, enc)))
        old, new = strings(stock, base, enc), strings(built, base, enc)
        changed = [(i, o, n) for i, (o, n) in enumerate(zip(old, new)) if o != n]
        for i, o, n in changed:
            missing = sorted(set(n) - known)
            bad += bool(missing)
            print(f"{lang} #{i}: {o!r} -> {n!r}" + (f"  NOT PROVEN: {missing}" if missing else ""))
    print("all characters proven" if not bad else f"{bad} strings use unproven characters")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
