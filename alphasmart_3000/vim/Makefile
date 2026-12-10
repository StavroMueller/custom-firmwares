# Host build: tests and the terminal front end. The applet itself is built
# by applet/Makefile (it needs an m68k cross compiler).
#
#   make test                 engine + runtime tests (sanitized)
#   make vimhost              try it in a terminal: build/vimhost [file]
#   make applet-test CROSS_COMPILE=.../m68k-linux-
#                             build the applet and run it on an emulated 68000

CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -Wpedantic -Wshadow -O2 -g
SANITIZE := -fsanitize=address,undefined
CORE    := src/text.c src/layout.c src/vim.c
BUILD   := build

.PHONY: all test vimhost applet applet-test clean
.DELETE_ON_ERROR:

all: $(BUILD)/test_vim $(BUILD)/test_runtime $(BUILD)/vimhost

test: $(BUILD)/test_vim $(BUILD)/test_runtime
	./$(BUILD)/test_vim
	./$(BUILD)/test_runtime

vimhost: $(BUILD)/vimhost

applet:
	$(MAKE) -C applet

applet-test: applet $(BUILD)/screen_dump
	python3 tests/applet_emu.py applet/build/Vim.OS3KApp $(BUILD)/screen_dump

$(BUILD)/test_vim: tests/test_vim.c $(CORE) src/*.h | $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) -o $@ tests/test_vim.c $(CORE)

# -fno-builtin: otherwise gcc may replace the code under test with its own.
$(BUILD)/test_runtime: tests/test_runtime.c applet/runtime.c | $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) -fno-builtin -o $@ tests/test_runtime.c

$(BUILD)/screen_dump: tests/screen_dump.c $(CORE) src/*.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/screen_dump.c $(CORE)

$(BUILD)/vimhost: host/vimhost.c $(CORE) src/*.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ host/vimhost.c $(CORE)

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
	$(MAKE) -C applet clean
