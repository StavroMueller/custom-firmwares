/* OS calls are A-line traps: the opcode 0xA000 + 4*n calls OS function n.
 * Arguments go on the stack the usual C way; each stub is just the trap. */
#define OS_CALL(index, name)                       \
    __asm__(".section .text." #name ",\"ax\"\n"    \
            ".global " #name "\n"                  \
            #name ": .word 0xA000 + 4*" #index "\n" \
            ".text")

OS_CALL(0, ClearScreen);
OS_CALL(1, SetCursor);
OS_CALL(4, PutChar);
OS_CALL(6, SetCursorMode);
