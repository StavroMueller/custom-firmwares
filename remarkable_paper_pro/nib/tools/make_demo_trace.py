#!/usr/bin/env python3
"""Write a synthetic .nibtrace that looks like a pen on the Paper Pro.

An independent implementation of the trace format (src/trace/trace.h), so it
doubles as a cross-check of the C++ reader. Axis ranges are the ones in
reMarkable's driver (HARDWARE.md). Events arrive at about 240 Hz per
coordinate, which is UNVERIFIED for the real pen; replace this with a real
recording from nib-record once there is one.

    python3 tools/make_demo_trace.py traces/demo.nibtrace
"""
import math
import struct
import sys

# linux/input-event-codes.h
EV_SYN, EV_KEY, EV_ABS = 0x00, 0x01, 0x03
SYN_REPORT = 0
ABS_X, ABS_Y, ABS_PRESSURE, ABS_TILT_X, ABS_TILT_Y = 0x00, 0x01, 0x18, 0x1A, 0x1B
BTN_TOOL_PEN, BTN_TOOL_RUBBER, BTN_TOUCH = 0x140, 0x141, 0x14A

PEN_AXES = {ABS_X: (0, 11180), ABS_Y: (0, 15340), ABS_PRESSURE: (0, 4096),
            ABS_TILT_X: (-9000, 9000), ABS_TILT_Y: (-9000, 9000)}
SCREEN = (1620, 2160)
PERIOD_US = 4167  # ~240 Hz


class Trace:
    def __init__(self):
        self.records = []
        self.t = 5_000_000_000  # a plausible CLOCK_MONOTONIC value

    def ev(self, type_, code, value):
        self.records.append(struct.pack("<BqHHi", 0, self.t, type_, code, value))

    def report(self):
        self.ev(EV_SYN, SYN_REPORT, 0)
        self.t += PERIOD_US

    def stroke(self, points, tool=BTN_TOOL_PEN):
        """points: (x_px, y_px, pressure 0..1) in screen pixels."""
        self.ev(EV_KEY, tool, 1)
        self.report()  # hover
        self.ev(EV_KEY, BTN_TOUCH, 1)
        for x, y, p in points:
            self.ev(EV_ABS, ABS_X, round(x / SCREEN[0] * 11180))
            self.ev(EV_ABS, ABS_Y, round(y / SCREEN[1] * 15340))
            self.ev(EV_ABS, ABS_PRESSURE, round(max(0.0, min(1.0, p)) * 4096))
            self.report()
        self.ev(EV_KEY, BTN_TOUCH, 0)
        self.report()
        self.ev(EV_KEY, tool, 0)
        self.report()
        self.t += 250_000  # lift between strokes

    def write(self, path):
        header = b"NIBTRACE" + struct.pack("<II", 1, 1)
        name = b"Elan marker input"
        header += struct.pack("<BH", 0, len(name)) + name + struct.pack("<H", len(PEN_AXES))
        for code, (lo, hi) in sorted(PEN_AXES.items()):
            header += struct.pack("<Hii", code, lo, hi)
        with open(path, "wb") as f:
            f.write(header)
            f.write(b"".join(self.records))


def main(path):
    tr = Trace()

    # A spiral whose pressure swells and fades.
    pts = []
    n = 900
    for i in range(n):
        a = i / n * 6 * math.pi
        r = 40 + 220 * i / n
        pts.append((810 + r * math.cos(a), 620 + r * math.sin(a), 0.15 + 0.85 * math.sin(math.pi * i / n)))
    tr.stroke(pts)

    # Handwriting-like loops across the page, written at a natural pace.
    pts = []
    for i in range(1400):
        u = i / 1400
        x = 180 + 1260 * u + 38 * math.cos(u * 46 * math.pi)
        y = 1120 + 70 * math.sin(u * 46 * math.pi) + 18 * math.sin(u * 7 * math.pi)
        pts.append((x, y, 0.35 + 0.4 * abs(math.sin(u * 23 * math.pi))))
    tr.stroke(pts)

    # Straight strokes at increasing pressure.
    for k in range(6):
        y = 1400 + 60 * k
        tr.stroke([(300 + 1000 * j / 200, y, 0.1 + 0.18 * k) for j in range(201)])

    # A zigzag, then the eraser end wiping a vertical band through it.
    tr.stroke([(250 + 1100 * j / 300, 1880 + (60 if (j // 25) % 2 else -60) * ((j % 25) / 25), 0.7)
               for j in range(301)])
    tr.stroke([(800 + 30 * math.sin(j / 8), 1780 + 220 * j / 120, 1.0) for j in range(121)],
              tool=BTN_TOOL_RUBBER)

    tr.write(path)
    print(f"{path}: {len(tr.records)} events, {(tr.t - 5_000_000_000) / 1e6:.1f} s")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
