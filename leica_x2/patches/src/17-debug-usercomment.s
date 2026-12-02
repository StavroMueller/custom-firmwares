@ Debug record in every DNG (patch 17): EXIF UserComment (0x9286), written by
@ the DNG writer itself, so no new file I/O. Placed at 0x92520, block A (needs
@ the dump gate).
@
@ Registration: 0x23F81C ends the DNG EXIF registration block (b 0x23FE18,
@ reached by fall-through only). It becomes "b dbg_reg", which registers
@ dbg_wrapper in UserComment's slot 0x15 (r3 + 0x4C8 + 4*0x15 = r3 + 0x51C)
@ and goes on to 0x23FE18. Live there: r0, r1, r3; this uses r2 and ip, as
@ Leica's registrations do. Slot 0x15 is not registered by stock (checked).
@
@ The record (UNDEFINED x 126 at 0x5FE167FC; catalogue 0x4F3F64):
@   "ASCII\0\0\0" "D1" then 14 values as 8 hex digits each:
@    1 byte [0x5FDB0142]   dark-frame enable       2 byte [0x5FE00308] its mode
@    3 [state+0x80] dark frame this shot           4 [state+0x148] exposure us
@    5 [state+0x150] ISO (sens_acq)                6 [state+0x158] F x 10 (real)
@    7 [shot+4] EXIF F x 10   8 [shot+8] EXIF ISO  (shot = [0x5FDFC560])
@    9 0xF0113504 SHADING1   10 0xF0113704 SHADING2  11 0xF01134C0 WB offset
@   12 [0x5FDB8E04] SD bus clock in MHz (stored at 0x20634/0x20664: base
@      (capability bits 15:8) / 1000, then / (2 x divider))
@   13 byte [0x5FDB8E5D] SD high-speed flag   14 byte [0x5FDB8E5E] UHS flag
@ (state = 0x5FDA5238.) Reads only; the registers are ones stock code also
@ reads (0x69D50, 0x69D78, 0xC68B8).

dbg_reg:
    add   r2, r3, #0x500
    add   r2, r2, #0x1c
    ldr   ip, dbg_wrapper_addr
    str   ip, [r2]
    b     0x23fe18

dbg_wrapper:                    @ r0 = tag record, r1, r2 as every wrapper gets
    push  {r4, r5, r6, r7, lr}
    mov   r4, r0
    cmp   r4, #0
    cmpne r1, #0
    cmpne r2, #0
    mvneq r0, #0x52
    popeq {r4, r5, r6, r7, pc}
    mov   r1, #0
    mov   r2, #0
    bl    0x34e0d4              @ clear the storage, by type and count
    ldr   r5, [r4, #8]
    ldr   r0, [r4, #4]
    cmp   r5, #0
    beq   dbg_fail
    cmp   r0, #122
    blo   dbg_fail
    adr   r6, dbg_head
    mov   r7, #10
dbg_copy:
    ldrb  r0, [r6], #1
    strb  r0, [r5], #1
    subs  r7, r7, #1
    bne   dbg_copy
    adr   r6, dbg_tab
    mov   r7, #14
dbg_loop:
    ldm   r6!, {r0, r1}
    cmp   r1, #1
    ldrbeq r0, [r0]
    beq   dbg_got
    cmp   r1, #2
    ldrne r0, [r0]
    bne   dbg_got
    ldr   r2, dbg_shot
    ldr   r2, [r2]
    cmp   r2, #0
    ldrne r0, [r2, r0]
    moveq r0, #0
dbg_got:
    mov   r3, #8
dbg_hex:
    mov   r2, r0, lsr #28
    cmp   r2, #10
    addlo r2, r2, #0x30
    addhs r2, r2, #0x57
    strb  r2, [r5], #1
    mov   r0, r0, lsl #4
    subs  r3, r3, #1
    bne   dbg_hex
    subs  r7, r7, #1
    bne   dbg_loop
    mov   r0, #0
    pop   {r4, r5, r6, r7, pc}
dbg_fail:
    mvn   r0, #0x42
    pop   {r4, r5, r6, r7, pc}
    .align 2
dbg_wrapper_addr: .word dbg_wrapper
dbg_shot:   .word 0x5fdfc560
dbg_tab:
    .word 0x5fdb0142, 1
    .word 0x5fe00308, 1
    .word 0x5fda52b8, 0
    .word 0x5fda5380, 0
    .word 0x5fda5388, 0
    .word 0x5fda5390, 0
    .word 4, 2
    .word 8, 2
    .word 0xf0113504, 0
    .word 0xf0113704, 0
    .word 0xf01134c0, 0
    .word 0x5fdb8e04, 0
    .word 0x5fdb8e5d, 1
    .word 0x5fdb8e5e, 1
dbg_head:   .byte 0x41, 0x53, 0x43, 0x49, 0x49, 0, 0, 0, 0x44, 0x31
