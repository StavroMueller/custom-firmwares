"""x2upd: read, check and rebuild Leica X2 firmware update files.

    python3 -m x2upd info X2-1_100.upd
    python3 -m x2upd unpack X2-1_100.upd out/
    python3 -m x2upd pack out/ X2-1_100-custom.upd
    python3 -m x2upd patch X2-1_100.upd a.json b.json X2-1_100-custom.upd
    python3 -m x2upd asm X2-1_100.upd 0x1151f4 code.s code.json --why "..."
"""

import argparse
import json
import sys
from pathlib import Path

from . import asm, ndata, patch
from .upd import Section, UpdError, build, byte_sum, parse

MANIFEST = "sections.json"


def body_file(section: Section) -> str:
    return (section.name or "main").lower() + ".bin"


def cmd_info(args) -> int:
    sections = parse(Path(args.upd).read_bytes())
    bad = False
    for s in sections:
        problems = s.problems()
        bad |= bool(problems)
        if s.name == "NDATA":
            computed, kept = ndata.compute(s.body), ndata.stored(s.body)
            if computed != kept:
                problems.append(f"internal checksum {kept:#010x}, camera computes {computed:#010x}")
                bad = True
            for at in ndata.bad_blocks(s.body):
                problems.append(f"language block at {at:#x}: checksum wrong (start-up shows NO FONT)")
                bad = True
        print(f"{s.name or 'main':6} {len(s.body):>9} bytes  sum {byte_sum(s.body):>10}  "
              f"{'BAD: ' + '; '.join(problems) if problems else 'ok'}")
        print(f"       {s.header}")
    return 1 if bad else 0


def cmd_unpack(args) -> int:
    sections = parse(Path(args.upd).read_bytes())
    out = Path(args.dir)
    out.mkdir(parents=True, exist_ok=True)
    for s in sections:
        (out / body_file(s)).write_bytes(s.body)
    manifest = [{"name": s.name, "header": s.header, "file": body_file(s)} for s in sections]
    (out / MANIFEST).write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"wrote {len(sections)} sections to {out}/")
    return 0


def write_checked(sections: list[Section], path: str) -> None:
    for s in sections:
        if s.name == "NDATA":
            s.body = ndata.with_checksum(s.body)
    data = build(sections)
    # Read it back the way the camera would, so a bad file never leaves here.
    for s in parse(data):
        if s.problems():
            raise UpdError(f"rebuilt section {s.name or 'main'}: {'; '.join(s.problems())}")
        if s.name == "NDATA" and ndata.compute(s.body) != ndata.stored(s.body):
            raise UpdError("rebuilt NDATA: internal checksum doesn't match")
        if s.name == "NDATA" and ndata.bad_blocks(s.body):
            raise UpdError("rebuilt NDATA: a language block checksum doesn't match")
    Path(path).write_bytes(data)
    print(f"wrote {path} ({len(data)} bytes)")


def cmd_pack(args) -> int:
    src = Path(args.dir)
    manifest = json.loads((src / MANIFEST).read_text())
    write_checked([Section(m["name"], m["header"], (src / m["file"]).read_bytes())
                   for m in manifest], args.upd)
    return 0


def cmd_patch(args) -> int:
    *patch_files, out = args.files
    if not patch_files:
        raise UpdError("give at least one patch file, then the output file")
    sections = parse(Path(args.upd).read_bytes())
    spec = patch.merge([patch.load(f) for f in patch_files])
    patch.apply(sections, spec)
    for p in spec["patches"]:
        print(f"  {p['file']:28} {p['section']} {p['offset']:#08x}  {p['why']}")
    if args.version:
        set_version(sections, args.version)
    write_checked(sections, out)
    return 0


def set_version(sections: list[Section], version: str) -> None:
    """Set DVR= in every header that has one. The camera copies it to a
    10-byte field and rejects longer values (0x222364)."""
    if len(version) > 10:
        raise UpdError(f"version {version!r} is over 10 characters; the camera rejects it")
    changed = [s for s in sections if s.field("DVR") is not None]
    for s in changed:
        s.set_field("DVR", version)
    print(f"  version DVR={version} in {len(changed)} section headers")


def cmd_asm(args) -> int:
    sections = parse(Path(args.upd).read_bytes())
    address = int(args.address, 0)
    code = asm.assemble(Path(args.source).read_text(), address, args.thumb)
    entry = asm.patch_entry(sections, args.section, address, code, args.why)
    spec = {"firmware": sections[0].field("DVR"), "patches": [entry]}
    Path(args.out).write_text(json.dumps(spec, indent=2) + "\n")
    print(f"wrote {args.out}: {len(code)} bytes at {args.section} {address:#x}")
    return 0


def main(argv=None) -> int:
    p = argparse.ArgumentParser(prog="x2upd", description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(required=True)
    s = sub.add_parser("info", help="list sections and check LENGTH and SUM")
    s.add_argument("upd"); s.set_defaults(fn=cmd_info)
    s = sub.add_parser("unpack", help="write each section's body and a manifest to a folder")
    s.add_argument("upd"); s.add_argument("dir"); s.set_defaults(fn=cmd_unpack)
    s = sub.add_parser("pack", help="build a .upd from an unpacked folder, fixing LENGTH and SUM")
    s.add_argument("dir"); s.add_argument("upd"); s.set_defaults(fn=cmd_pack)
    s = sub.add_parser("patch", help="apply checked patch files and fix LENGTH and SUM")
    s.add_argument("upd")
    s.add_argument("files", nargs="+", metavar="patches.json ... out.upd")
    s.add_argument("--version", help="set DVR= in the headers, e.g. X2-1.101 (patches are still checked against the original)")
    s.set_defaults(fn=cmd_patch)
    s = sub.add_parser("asm", help="assemble code at an address into a checked patch file")
    s.add_argument("upd"); s.add_argument("address"); s.add_argument("source"); s.add_argument("out")
    s.add_argument("--why", required=True, help="one line on what the code does")
    s.add_argument("--section", default="main")
    s.add_argument("--thumb", action="store_true")
    s.set_defaults(fn=cmd_asm)
    args = p.parse_args(argv)
    try:
        return args.fn(args)
    except (UpdError, OSError, KeyError, ValueError) as e:
        print(f"x2upd: {e}", file=sys.stderr)
        return 1
