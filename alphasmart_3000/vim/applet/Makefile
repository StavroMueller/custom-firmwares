# Builds Vim.OS3KApp, an OS3K SmartApplet, with any m68k gcc.
#   make CROSS_COMPILE=/path/to/m68k-linux-
# The Bootlin m68k-68xxx toolchain works; see ../README.md.

CROSS_COMPILE ?= m68k-linux-
CC      := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
READELF := $(CROSS_COMPILE)readelf

BUILD   := build
APPLET  := $(BUILD)/Vim.OS3KApp

# -m68000: the toolchain may default to a 68040.
# -mpcrel: code and constants are reached PC-relative, so the applet runs
#  from wherever the OS put it in flash.
# -ffixed-a5: A5 belongs to the OS and points at our RAM.
CFLAGS := -m68000 -mpcrel -ffixed-a5 -fomit-frame-pointer -fshort-enums \
          -Os -std=gnu99 -Wall -Wextra -ffreestanding -fno-builtin \
          -fno-tree-loop-distribute-patterns -fno-stack-protector \
          -ffunction-sections -fdata-sections
LDFLAGS := -nostdlib -static -Wl,-T,applet.lds -Wl,--gc-sections \
           -Wl,--emit-relocs -Wl,--build-id=none -Wl,-z,noexecstack

SRCS := main.c syscalls.c runtime.c ../src/text.c ../src/layout.c ../src/vim.c

.PHONY: all clean
.DELETE_ON_ERROR:
all: $(APPLET)

$(BUILD)/vim.elf: $(SRCS) os3k.h applet.lds check.sh ../src/*.h | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS)
	./check.sh $(READELF) $@

$(APPLET): $(BUILD)/vim.elf
	$(OBJCOPY) -O binary -j .text $< $@
	@echo "$@: $$(wc -c < $@) bytes of flash"

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
