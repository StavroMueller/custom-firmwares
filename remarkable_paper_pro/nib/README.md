# nib

The code for `../ARCHITECTURE.md`: milestone M1 (skeleton, desktop, traces)
and the M2 "hello ink" app. **Nothing here has run on a Paper Pro yet.**

| Path | What |
|---|---|
| `src/core/` | geometry, monotonic clock |
| `src/gfx/` | `Canvas` (the device framebuffer's RGB32 layout), PNG writer |
| `src/hal/display.h` | the `Display` interface and `Refresh` modes |
| `src/hal/input.h`, `evdev_decoder.*` | input events; raw evdev → pen/touch/key samples (pure logic) |
| `src/hal/evdev_input.*` | live evdev on Linux: devices found by name, monotonic timestamps |
| `src/hal/headless_display.h` | in-memory display that logs every `present()` |
| `src/hal/sdl_display.*` | desktop window; mouse as pen; outlines each refresh by mode |
| `src/hal/epfb_display.*` | **the tablet's panel**, through reMarkable's `libqsgepaper.so` |
| `src/trace/` | `.nibtrace` recording format |
| `src/ink/` | pen models, stroke compositor, `InkSession` (the latency-critical loop) |
| `apps/` | `nib-record`, `nib-replay`, `nib-draw` (desktop), `nib-scribble` (tablet) |
| `scripts/` | `build-device.sh`, `deploy.sh`, `nib-session.sh` (runs on the tablet) |
| `tools/make_demo_trace.py` | writes a synthetic trace; a second implementation of the format |
| `traces/` | recorded and synthetic traces |
| `tests/` | doctest unit tests, plus an end-to-end replay of `traces/demo.nibtrace` |

## Desktop

Needs CMake ≥ 3.20 and a C++20 compiler. SDL2 and doctest are optional
(`apt install libsdl2-dev doctest-dev` / `brew install sdl2 doctest`).

```sh
cmake -B build && cmake --build build && ctest --test-dir build
build/nib-draw                                        # left button draws, right erases, s saves, Esc quits
build/nib-draw --pen calligraphy --size 2 --color blue
build/nib-replay traces/demo.nibtrace --png demo.png  # same pixels on every run
build/nib-replay traces/demo.nibtrace --window        # real time; red = Pen updates, green = Content pass
build/nib-replay traces/demo.nibtrace --dump | head   # decoded events
```

## Tablet

Do M0 first (`../README.md`). Then:

```sh
# 1. Build. The SDK must match the tablet's OS version: a 3.29.1.0 SDK build
#    needs Qt 6.10 and glibc 2.43 on the device and won't load on older ones.
NIB_SDK=~/sdk/ferrari-3.29.1.0 scripts/build-device.sh

# 2. Copy to /home/root/nib (survives updates; the rootfs is not touched).
scripts/deploy.sh

# 3. Record real pen input while xochitl keeps running. Read-only; streams to the host.
ssh root@10.11.99.1 /home/root/nib/nib-record > traces/ferrari-first.nibtrace   # Ctrl-C to stop
build/nib-replay traces/ferrari-first.nibtrace --window

# 4. Hello ink. Stops xochitl, draws, gives the panel back on exit.
#    Power button quits. Prints input-to-present latency.
ssh -t root@10.11.99.1 /home/root/nib/nib-session.sh /home/root/nib/nib-scribble --trace /home/root/nib/last.nibtrace
```

If the app hangs, Ctrl-C or closing the SSH session still restores xochitl
(`nib-session.sh` traps INT, TERM, HUP and EXIT). If the panel is left
blank, `ssh root@10.11.99.1 systemctl restart xochitl` or a reboot brings
back stock.

## What is verified, and what isn't

| Claim | Status |
|---|---|
| Ink path, pen models, compositor, flush policy, trace format, decoder | unit-tested on the desktop (20 cases); the demo trace renders identically headless and windowed |
| Pen/touch/key device names and axis ranges | from reMarkable's kernel source (`HARDWARE.md`); the decoder reads ranges from the kernel at run time anyway |
| Device build | cross-compiles with the 3.29.1.0 ferrari SDK; the binary exports the QImage observers and keeps `libqsgepaper.so` in `DT_NEEDED`, with RUNPATH `/usr/lib/plugins/scenegraph` |
| `libqsgepaper` entry points | the 3.28+ `swapBuffers` and `instance()` symbols exist in the 3.29.1.0 SDK's library (`nm -D`); the library imports the exact QImage constructor we observe |
| Takeover and swap technique | quill's, shown on OS 3.27/3.28 hardware; **not yet run by us** |
| `nib-record`, `nib-scribble`, `nib-session.sh` on the tablet | **untested.** `nib-session.sh`'s restore trap was checked locally with stubbed `systemctl` |
| Pen report rate in the demo trace (240 Hz) | made up; replace with a real recording |
| Tilt units (±9000 → ±1) | UNVERIFIED; treated as a normalised value only |

## Design notes

- **Single-threaded loop.** `poll()` on the input devices with a timeout set
  by the next flush deadline, capped at 5 ms because the engine expects its
  Qt events processed (quill pumps at that rate). Moving input to its own
  thread is a measured decision for later, not a default.
- **Time comes from samples.** `InkSession` never reads the clock, so a
  replayed trace gives the same frames every time and the tests have no
  timing flakiness.
- **The live stroke is a coverage mask** composited over the page. A
  translucent marker doesn't darken where it crosses itself, and committing
  a stroke is one composite.
- **Pen updates are monochrome fast mode, then one Content pass** over the
  new strokes 300 ms after the pen lifts, for anti-aliasing and colour.
