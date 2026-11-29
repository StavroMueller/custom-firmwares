@ Full-press snap with a menu-chosen distance, Leica X2 firmware 1.1.
@ Assembled at 0x92dcc (reclaimed factory register dump, block B).
@ Setting byte 0x5fdb7f25: Leica's stubbed NR-level byte (only writer was
@ the stub 0x251d48, made a no-op by this patch set; getter 0x251d60
@ returns a constant). Values: 0 = 2.5 m (power-on default), 1 = Off,
@ 2 = 1 m, 3 = 1.5 m, 4 = 5 m, 5 = infinity (100 m, as 0x161740).

@ Replaces the AF decision call at 0x141bc0 (was bl 0x1562e4).
snap_af_needed:
    push {r4, lr}
    bl 0x1562e4            @ original decision: 1 = run AF
    cmp r0, #1
    bne done               @ AF not wanted (MF etc.): unchanged
    ldr r4, setting
    ldrb r4, [r4]
    cmp r4, #5
    movhi r4, #0           @ unknown value: default 2.5 m
    adr r1, dist_mm
    ldr r4, [r1, r4, lsl #2]
    cmp r4, #0
    moveq r0, #1           @ Off: normal AF
    beq done
    mov r0, #1
    bl 0x3143bc            @ 1 = shutter fully held (as Leica's S2 path reads it)
    cmp r0, #1
    movne r0, #1
    bne done               @ half-press: normal AF
    bl 0xcdf08             @ lens table index (as 0x161744)
    mov r1, r4
    bl 0xd6d44             @ mm -> focus position (as 0x161754)
    mov r1, r0
    mov r0, #0
    bl 0xcd218             @ blocking focus move, mode 0 (as 0x161760)
    mov r0, #0             @ AF not needed
done:
    pop {r4, pc}

@ Menu page getter (called as getter(md), 0x323ef4): menu position of the setting.
snap_get:
    ldr r1, setting
    ldrb r0, [r1]
    cmp r0, #5
    movhi r0, #0
    adr r1, pos_of_value
    ldrb r0, [r1, r0]
    bx lr

@ Menu page setter (called as setter(md, position), 0x323f24).
snap_set:
    cmp r1, #5
    bxhi lr
    adr r2, value_of_pos
    ldrb r2, [r2, r1]
    ldr r3, setting
    strb r2, [r3]
    bx lr

setting:
    .word 0x5fdb7f25
dist_mm:                   @ by value
    .word 2500, 0, 1000, 1500, 5000, 100000
pos_of_value:              @ menu order: Off, 1 m, 1.5 m, 2.5 m, 5 m, inf
    .byte 3, 0, 1, 2, 4, 5
value_of_pos:
    .byte 1, 2, 3, 0, 4, 5
