@ BlackLevel for the raw SubIFD with the pedestal-128 build (patch 15).
@ Placed at 0x92300, in the reclaimed register-dump block A (needs the dump
@ gate: gate.json, or 09 / 09b, which contain it).
@
@ Entered by "b" from 0x238760, the only handler of wrapper 0x243854, which
@ 0x24033C registers in BlackLevel's slot (as patch 04). The wrapper has
@ checked the record's storage [r0+8] and count [r0+4] and ignores the return
@ value (0x2438C4 mov r3,#0). Uses r0-r3 only.
@
@ Writes RATIONAL 1356/10 = 135.6: pedestal 128 plus the sensor's 0.70 DN
@ above Leica's clamp target, times the capture gain 1079/1024 (0x17DC88),
@ measured as 135.61 (pedestal 128) and 68.19 (pedestal 64) at the frame
@ centre with shading on (notes/vignetting.md). With shading off (patch 14)
@ that black is the same everywhere.
@ Writes 0/1 (the stock default) when the long-exposure dark frame is enabled
@ (byte 0x5FDB0142, 0x2E0414): that path zeroes the offsets (hook 0x1A37E8,
@ +0x80 == 1) or clamps at 0 (0x10B2BC, +0x80 == 2), as patch 13 did.

bl_handler:
    ldr   r3, [r0, #8]          @ value storage, 8 bytes, word aligned (0x5FE1858C)
    ldr   r2, bl_darkframe
    ldrb  r2, [r2]
    adr   r1, bl_value
    cmp   r2, #0
    addne r1, r1, #8            @ -> bl_zero
    ldm   r1, {r0, r1}
    stm   r3, {r0, r1}          @ RATIONAL numerator, denominator
    bx    lr
    .align 2
bl_darkframe: .word 0x5fdb0142
bl_value:     .word 1356, 10
bl_zero:      .word 0, 1
