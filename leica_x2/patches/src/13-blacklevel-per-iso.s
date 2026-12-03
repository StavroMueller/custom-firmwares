@ BlackLevel for the raw SubIFD, chosen per shot from the EXIF ISO.
@ Placed at 0x92200, in the reclaimed register-dump block A (needs the dump
@ gate: patches 09, 09b or gate-without-09.json).
@
@ Entered by "b" from 0x238760, the handler of wrapper 0x243854, which patch
@ 0x24033C registers in BlackLevel's slot. The wrapper has already checked that
@ the record's storage [r0+8] and count [r0+4] are non-zero, and passes:
@   r0 = tag record, r1 = [0x5FDFC560] (shot info), r2 = [0x5FDFC564].
@ Its return value is ignored (0x2438C4 mov r3,#0). Uses r0-r3 and ip only.
@
@ Writes RATIONAL black/1. black = 0 (what converters assume today) when:
@   - [0x5FDFBE18] != 0: EXIF ISO then comes from another source (0x238254);
@   - byte 0x5FDB012C+0x16 != 0: the long-exposure dark frame is enabled
@     (0x2E0414), which zeroes the offsets (hook 0x1A37E8, +0x80 == 1) or
@     subtracts in software clamped at 0 (0x10B2BC, +0x80 == 2);
@   - the shot-info pointer is 0.
@ Otherwise black = measured file black for the nearest ISO stop, with the
@ develop path and hook at pedestal 64 (L4630149-56, mean of R/G1/G2/B).

bl_handler:
    ldr   r3, [r0, #8]          @ value storage, 8 bytes, word aligned
    mov   r0, #0                @ black = 0 unless every check passes
    ldr   r2, bl_isosrc
    ldr   r2, [r2]
    cmp   r2, #0
    bne   bl_store
    ldr   r2, bl_darkframe
    ldrb  r2, [r2]
    cmp   r2, #0
    bne   bl_store
    cmp   r1, #0
    beq   bl_store
    ldr   r1, [r1, #8]          @ ISO, as written to EXIF 0x8827 (0x2382C4)
    adr   r2, bl_limits
    adr   ip, bl_black
bl_find:                        @ first stop whose upper limit >= ISO
    ldr   r0, [r2], #4
    cmp   r1, r0
    addhi ip, ip, #4
    bhi   bl_find               @ ends at the 0xFFFFFFFF limit
    ldr   r0, [ip]
bl_store:
    mov   r1, #1
    stm   r3, {r0, r1}          @ RATIONAL black/1
    bx    lr

    .align 2
bl_isosrc:    .word 0x5fdfbe18
bl_darkframe: .word 0x5fdb0142
@ Geometric midpoints between the stops 100 200 400 800 1600 3200 6400 12500,
@ as in tools/make_dngmeta.py.
bl_limits:    .word 141, 282, 565, 1131, 2262, 4525, 8970, 0xffffffff
bl_black:     .word 77, 77, 77, 77, 78, 81, 84, 84
