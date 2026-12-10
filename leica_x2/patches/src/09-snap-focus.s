@ Full-press snap for the Leica X2 (firmware 1.1).
@ Replaces the AF-needed decision 0x1562e4, reached only from 0x141bb4
@ (called at 0x13c54c / 0x13c688 during S1 processing 0x122d0c).
@ If AF would run AND the shutter is already fully pressed (0x3143bc(1):
@ both switch bits active), drive the lens to SNAP_MM and skip AF, exactly
@ as the firmware does in MF mode (0x1562e4 returns 0 there).
@ Assemble at CAVE; the hook at 0x141bc0 becomes "bl CAVE".
snap_af_needed:
    push {r4, lr}
    bl 0x1562e4            @ original decision: 1 = run AF
    cmp r0, #1
    bne done               @ AF not wanted (MF etc.): leave as is
    mov r0, #1
    bl 0x3143bc            @ 1 = S1 and S2 active: full press already down
    cmp r0, #1
    movne r0, #1
    bne done               @ half-press: normal AF
    bl 0xcdf08             @ lens table index (as 0x161744)
    ldr r1, snap_mm
    bl 0xd6d44             @ distance in mm -> focus position (as 0x161754)
    mov r1, r0
    mov r0, #0
    bl 0xcd218             @ blocking focus move, mode 0 (as 0x161760)
    mov r0, #0             @ skip AF, as in MF
done:
    pop {r4, pc}
snap_mm:
    .word 2500             @ snap distance in mm (table range 300..100000)
