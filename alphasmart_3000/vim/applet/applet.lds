/* One flat image linked at 0: header, entry point, code, constants, footer.
 * The OS runs it in place from flash, so there must be no .data or .bss:
 * mutable state lives in the A5 block (see main.c). Any such section here
 * is a bug, kept visible here so check.sh can fail the build on it. */
OUTPUT_FORMAT(elf32-m68k)
ENTRY(ProcessMessage)

SECTIONS
{
    . = 0x0;
    .text : {
        KEEP(*(os3k_header))
        KEEP(*(.text.entry))
        *(.text*)
        *(.rodata*)
        KEEP(*(os3k_footer))
    }
    __rom_size = .;
    .data : { *(.data*) }
    .bss : { *(.bss*) *(COMMON) }
    /DISCARD/ : { *(.comment) *(.note*) }
}
