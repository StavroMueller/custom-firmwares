"""Byte patches that check what they replace.

A patch file is JSON:

    {"firmware": "X2-1.100",
     "patches": [{"section": "main", "offset": "0x222094",
                  "old": "0f 00 a0 e3", "new": "1f 00 a0 e3",
                  "why": "one line on what this changes"}]}

Every "old" must match before anything is written, so a patch made for one
firmware version can't land on another.
"""

import json
from pathlib import Path

from .upd import Section, UpdError


def load(path: str | Path) -> dict:
    spec = load_dict(json.loads(Path(path).read_text()))
    for p in spec["patches"]:
        p["file"] = Path(path).name
    return spec


def merge(specs: list[dict]) -> dict:
    """One spec from several, refusing mixed firmware or bytes patched twice."""
    firmware = {s["firmware"] for s in specs}
    if len(firmware) != 1:
        raise UpdError(f"patch files are for different firmware: {', '.join(sorted(firmware))}")
    patches = [p for s in specs for p in s["patches"]]
    spans = sorted(((p["section"].lower(), p["offset"], p["offset"] + len(p["old"]), p) for p in patches),
                   key=lambda span: span[:3])
    for (sec_a, _, end_a, a), (sec_b, start_b, _, b) in zip(spans, spans[1:]):
        if sec_a == sec_b and start_b < end_a:
            raise UpdError(f"{a.get('file', '?')} and {b.get('file', '?')} both change "
                           f"{sec_a} {start_b:#x}")
    return {"firmware": firmware.pop(), "patches": patches}


def load_dict(spec: dict) -> dict:
    for p in spec["patches"]:
        p["offset"] = int(p["offset"], 0)
        p["old"], p["new"] = bytes.fromhex(p["old"]), bytes.fromhex(p["new"])
        if len(p["old"]) != len(p["new"]):
            raise UpdError(f"{p['section']} {p['offset']:#x}: old and new differ in length")
    return spec


def apply(sections: list[Section], spec: dict) -> None:
    by_name = {(s.name or "main").lower(): s for s in sections}
    firmware = by_name["main"].field("DVR")
    if firmware != spec["firmware"]:
        raise UpdError(f"patches are for {spec['firmware']}, this file is {firmware}")
    bodies = {name: bytearray(s.body) for name, s in by_name.items()}
    for p in spec["patches"]:
        body = bodies.get(p["section"].lower())
        if body is None:
            raise UpdError(f"no section {p['section']}")
        at, end = p["offset"], p["offset"] + len(p["old"])
        if body[at:end] != p["old"]:
            raise UpdError(f"{p['section']} {at:#x}: expected {p['old'].hex(' ')}, "
                           f"found {bytes(body[at:end]).hex(' ')}")
        body[at:end] = p["new"]
    # Only now, with every patch checked, change the sections.
    for name, s in by_name.items():
        s.body = bytes(bodies[name])
