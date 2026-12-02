"""dbgread: decode patch 17's debug record (EXIF UserComment) from X2 DNGs.

    python3 dbgread.py L*.DNG

The fields and their sources are listed in patches/src/17-debug-usercomment.s.
"""

import struct
import sys

FIELDS = ["enable_byte", "dark_mode_setting", "dark_this_shot", "exposure_us", "iso_state", "f10_real",
          "exif_f10", "exif_iso", "shading1_reg", "shading2_reg", "wb_offset", "wb_gain_a", "wb_gain_b",
          "other_iso_source"]


def decode(comment: bytes):
    if comment[:10] != b"ASCII\0\0\0D1":
        return None
    text = comment[10:10 + 8 * len(FIELDS)].decode("ascii")
    return {k: int(text[8 * i:8 * i + 8], 16) for i, k in enumerate(FIELDS)}


def user_comment(data: bytes):
    e = "<" if data[:2] == b"II" else ">"
    todo, seen = [struct.unpack_from(e + "I", data, 4)[0]], set()
    while todo:
        off = todo.pop(0)
        if not off or off in seen:
            continue
        seen.add(off)
        for k in range(struct.unpack_from(e + "H", data, off)[0]):
            tag, typ, count = struct.unpack_from(e + "HHI", data, off + 2 + 12 * k)
            val = struct.unpack_from(e + "I", data, off + 10 + 12 * k)[0]
            if tag == 0x9286:
                return data[val:val + count]
            if tag in (0x14A, 0x8769):
                todo.append(val)
    return None


if __name__ == "__main__":
    for path in sys.argv[1:]:
        uc = user_comment(open(path, "rb").read())
        fields = decode(uc) if uc else None
        print(path, "no debug record" if fields is None else
              " ".join(f"{k}={v:#x}" if "reg" in k or "wb" in k else f"{k}={v}" for k, v in fields.items()))
