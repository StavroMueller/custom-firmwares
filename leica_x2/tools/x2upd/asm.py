"""Assemble ARM code at a fixed address into a checked patch.

The bytes it replaces are read from the firmware itself, so the patch
carries the same "old" check as a hand-written one. Needs keystone-engine.
"""

from .upd import Section, UpdError


def assemble(source: str, address: int, thumb: bool = False) -> bytes:
    try:
        from keystone import KS_ARCH_ARM, KS_MODE_ARM, KS_MODE_THUMB, Ks, KsError
    except ImportError as e:
        raise UpdError("x2upd asm needs keystone: pip install keystone-engine") from e
    try:
        encoding, _ = Ks(KS_ARCH_ARM, KS_MODE_THUMB if thumb else KS_MODE_ARM).asm(source, address)
    except KsError as e:
        raise UpdError(f"assembler: {e}") from e
    return bytes(encoding or b"")


def patch_entry(sections: list[Section], section: str, address: int, code: bytes, why: str) -> dict:
    body = {(s.name or "main").lower(): s.body for s in sections}[section]
    if address + len(code) > len(body):
        raise UpdError(f"{len(code)} bytes at {address:#x} run past the end of {section}")
    return {"section": section, "offset": hex(address),
            "old": body[address:address + len(code)].hex(" "), "new": code.hex(" "), "why": why}
