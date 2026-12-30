; First firmware of our own for the V500: blink the lamp, forever.
;
; It proves that our code runs on the scanner. It needs no USB code: once it
; starts, the scanner stops answering, and a power cycle brings back the boot
; ROM. Hardware addresses are from FIRMWARE.md.
;
;   blinking, about once a second   our code runs
;   lamp on and steady              a trap (fault) went to our handler
;   nothing                         it didn't start, or the lamp address is wrong
;
; Build: python -m s1c33.firmware fw/lamp_blink.s lamp_blink.bin

TTBR_GUARD = 0x4812d     ; write 0x59 to allow writing the trap table base
TTBR       = 0x48134     ; trap table base
LAMP_GATE  = 0x37f840    ; bit 0: cleared by the stock firmware around lamp changes
LAMP_FUNC  = 0x37f0c1    ; bit 4: cleared (pin function, probably)
LAMP_DIR   = 0x37f0dc    ; bit 0: set (pin direction, probably)
LAMP       = 0x37f0dd    ; bit 0: lamp on
STACK_TOP  = 0x1000      ; top of on-chip RAM
DELAY      = 0x800000    ; loop count for about half a second; the clock is unknown

; ---- trap table: every entry goes to `fault`, except reset ----
        .word   reset
        .word   fault, fault, fault, fault, fault, fault, fault
        .word   fault, fault, fault, fault, fault, fault, fault, fault
        .word   fault, fault, fault, fault, fault, fault, fault, fault
        .word   fault, fault, fault, fault, fault, fault, fault, fault
        .word   fault, fault, fault, fault, fault, fault, fault, fault
        .word   fault, fault, fault, fault, fault, fault, fault, fault
        .word   fault, fault, fault, fault, fault, fault, fault, fault
        .word   fault, fault, fault, fault, fault, fault, fault, fault

        .ascii  "V500 open firmware: lamp blink test"
        .align  4

; ---- a trap: lamp on, stop ----
fault:
        ld.w    %r4, LAMP
        bset    [%r4], 0
fault_loop:
        jp.s    fault_loop

; ---- reset: the boot ROM starts us here, like the stock firmware ----
        .org    0x02001000
reset:
        ld.w    %r0, 0
        ld.w    %psr, %r0            ; interrupts off
        ld.w    %r4, STACK_TOP
        ld.w    %sp, %r4

        ; copy our trap table to address 0 and point the CPU at it, as the
        ; stock startup does
        ld.w    %r12, 0x02000000
        ld.w    %r13, 0
        ld.w    %r14, 64
copy:
        ld.w    %r4, [%r12]+
        ld.w    [%r13]+, %r4
        sub     %r14, 1
        jrne.s  copy
        ld.w    %r4, TTBR_GUARD
        ld.w    %r5, 0x59
        ld.b    [%r4], %r5
        ld.w    %r4, TTBR
        ld.w    %r5, 0
        ld.w    [%r4], %r5
        ld.w    %r4, TTBR_GUARD
        ld.b    [%r4], %r5

        ; make the lamp pin an output, as the stock lamp switch does
        ld.w    %r4, LAMP_GATE
        bclr    [%r4], 0
        ld.w    %r4, LAMP_FUNC
        bclr    [%r4], 4
        ld.w    %r4, LAMP_DIR
        bset    [%r4], 0

        ld.w    %r4, LAMP
blink:
        bset    [%r4], 0
        call    wait
        bclr    [%r4], 0
        call    wait
        jp      blink

wait:
        ld.w    %r1, DELAY
wait_loop:
        sub     %r1, 1
        jrne.s  wait_loop
        ret
