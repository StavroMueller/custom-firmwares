# Leica X2 1.1 autofocus: reverse-engineering notes

All addresses are runtime addresses = offsets in `main.bin` (load address 0).
In the `.upd`, add 0x60. `0x504Cxxxx` addresses are the image at
`0x50000000` (an alias): file offset = address − 0x50000000. CONFIRMED that
the code uses statically-initialised data there (e.g. the descriptor at
0x504C7F18 points to the phase table 0x4189DC); LIKELY that it is a plain
alias of the image and not a copy (no copy loop found; the BSS clear covers
only 0x5FDA0000–0x5FF36BB8).

## Layers

| Layer | Where | What |
|---|---|---|
| Stepper HW driver | fn table at 0x5FDA5588, installed at 0xE3FE4 (init 0xE14C8, hold 0xE1B3C, drive 0xE1C74) | 4-phase stepper; phase table 0x4189DC = 9,C,6,3 (full step, 2-phase-on). CONFIRMED |
| Ramp descriptor | 0x5FDA57D8, set up at 0xCF060 | +0x10 accel table 0x504C7F54 = [2000, 1000] µs, len 2; +0x1C decel 0x504C7F5C = [1000] µs, len 1. µs per pulse: LIKELY (db778 writes 1e6/pps into sibling tables) |
| Ramp builder | 0xDB778(pps) | pps>500: two-entry ramp (half speed then full), else one; writes 0x504C7F8C.. and 0x504C7FB0 |
| Focus move | 0xCD218(mode, target) | mode 0–18; per-mode flags 0x4189EC/A38/A84/AD0/B1C (19 words each). On direction reversal: wait for idle, then **10 ms busy-wait** (0xCD380). Updates position at 0x5FDA5800. CONFIRMED |
| Position | 0xCD78C() | returns [0x5FDA5800]. CONFIRMED |
| µs delay | 0xA57D0(us) | busy-wait, rejects >1 000 000. CONFIRMED |
| Frame period | 0xA30A4() | (HD×VD clocks)×1000/54000 = µs; sensor TG regs 0xF0100004/0xF0100020, 54 MHz. CONFIRMED |
| Live-view fps | 0x16FA50() | 120/70/60/42/30 (checks at 0x1562C4/284/264/2A4). CONFIRMED |

## The search (contrast detect, continuous scan)

- Three search state machines: **0x14C17C, 0x14D3D4, 0x14DF98**
  (variants, probably by mode or light level; LIKELY). Each frame they call
  0x156544(steps=[ctx+4], dir=[ctx+0]), which calls 0x15AF60, which sets the
  motor rate so that `steps` pulses take k frames:
  `pps = steps·1e6 / (frame_µs·k)`, k = 2/3/4 from 0x5FDA86B0 (else 1).
  The lens **keeps moving while frames are sampled**. CONFIRMED.
- Each AF sample is tagged with an **interpolated lens position**: the
  position at the middle of the AF window's exposure (0x15A93C / 0x15AAB0),
  using window lines (0xA4150/0xA4170), exposure and frame time, and float
  math. CONFIRMED. Samples go into an 8-entry ring (index 0x5FDB7DB9, wraps
  at 7) and a log at [0x5FDA5E1C]+0x348.. CONFIRMED.
- AF value: 0x5FDA5EC8 (current), previous at 0x5FDA5EC4. LIKELY.
- **Step governor 0x1565B4**: rise = (eval−prev)·256/eval, gated by the eval
  level. Returns a class 0–4:
  - bright branch ([0x5FDA5238+0x178] ≤ 84):
    - rise>0x40 and eval>1000 (15000 when [0x5FDA86C0] and
      [0x5FDA5238+0x11C]>60) → 2 or 1
    - rise>0x20 and eval>0x480 → 2
    - rise>0x10 and eval>0x300 → 3
  - dim branch: rise>0x40 and eval>1000/15000 → 1
  - class 4 (from the 0x156840 block: rise<0x24/0x1A, or a falling trend
    with 0x5FDE634C) = **wrong direction / past the peak**
  CONFIRMED structure; exactly which step each class maps to is not traced.
- **Direction judge 0x153CF4**: on class 4 it reverses ([ctx]=1) and
  **doubles the step** (0x153D3C), clamped by 0x154054 to the pulses the
  motor can travel in (k+1) frame periods (0xD8D04 walks the ramp tables).
  Also stops at the near/inf limits from 0x143F8C(1,0/1,0). CONFIRMED.
- After the peak: the final positioning code (0x141638, 0x14EFEC, 0x14FC50)
  approaches from one side to take up backlash. It drives to peak−3 (mode 2),
  waits 10 ms, drives to peak−3 again (mode 3), waits 10 ms, then drives to
  the peak (mode 3/5). CONFIRMED (`sub r1,#3` / `add r1,#3`, `a57d0(10000)`).
- AF exposure flicker guard (0x156428): if [0x5FDA5EBC]==1 and the frame
  period ≥10 ms, AF exposure is raised to a minimum of 10 000 µs (1/100 s).
  CONFIRMED code; that the purpose is 50 Hz flicker: LIKELY.
- Defocus debug (0x160FF0, 0x1614C0): test feature that moves BACK=20
  pulses (default at 0x161390) in STEP=2 (0x161374) after AF, with an
  on-screen PEAK/CRNT MPOS overlay. Off unless struct 0x5FDA47A0+0x310 is
  set. CONFIRMED.
- AF window default (0x142588/0x1426D4): x=7,y=7,w=8,h=8 blocks; spot/multi
  from 0x144268/0x1442AC; mode in [0x5FDA5238+0xB4] (3 = custom from
  0x5FDA5338). CONFIRMED values; grid size not traced.
- Factory strings (af_adj_srch_*, AF_ADJ_*, lens_test, cal mode 401) at
  0xD1000–0xDF000 are the factory calibration and lens test, not shooting AF.

## Patch candidates (file offset in main.bin; +0x60 in the .upd)

| # | Offset | Now | Proposed | Effect | Risk | Conf |
|---|---|---|---|---|---|---|
| 1 | pool 0x14FA10 | `10 27 00 00` (10000) | 3000 | backlash settle 2×10 ms → 2×3 ms after each AF (0x14EFEC/0x14FC50) | low: mechanism settles; worst case slight focus error | high |
| 2 | pool 0x142120 | 10000 | 3000 | same for 0x141638 path | low | high |
| 3 | pool 0xCD55C | 10000 | 3000–5000 | settle on every direction reversal inside the move primitive (also used at 0xCCC3C) | low-med: reversal with residual motion → lost steps | high |
| 4 | 0x4C7F58 / 0x4C7F5C | 1000, 1000 µs | 800 (1250 pps) | faster top speed: bigger per-frame step clamp and faster final moves | **medium: step-out** → wrong position until next init (PI sensor re-homes at power-on) | med |
| 5 | 0x4C7F54 | 2000 µs | 1600 | faster start | medium (start-up torque) | med |
| 6 | 0x15663C / 0x1566B0 / 0x1566D0 | cmp #0x40/#0x20/#0x10 | tune | when the scan slows down near the peak: higher = faster but may overshoot; lower = more careful | low (no HW risk), quality trade-off | med |
| 7 | 0x153D3C | `lsl r1,r1,#1` (step ×2 on reversal) | keep or ×1 | ×1 = finer re-scan, more accurate, slower | low | med |
| 8 | pool 0xCD548 | 5000 (hold-mode param, modes 0/1) | — | not understood: leave | — | low |

Encodings: little-endian u32 for pools; for the `cmp` immediates change the
low byte (e.g. `40 00 54 e3` → `30 00 54 e3`). 0x1566C0/0x1566E0 use rotated
immediates (0x480, 0x300).

## Not found / open

- Base step size ([ctx+4] initial value) and the class→step mapping: they
  come in through the ctx struct and were not traced.
- The final "peak found" decision and its down-count. The `af_eval_down_cnt`
  strings belong to the factory AF-adjust routine, not shooting AF.
- Lens focus range in pulses (af_lim_inf/near come from calibration data).
- Face detection exists, though this search missed it: it's one of the four
  AF modes (1-point, 11-point, spot, face detection), with menu text in
  NDATA at `0x203A4` ("Face Detection"). Its code isn't traced yet. No
  continuous AF was found. MF ASSIST exists as a menu
  (mfMFassistmenu); its magnification was not traced.
- Step-out margin of the motor: unknown. Test ramp changes on a bench, and
  check with the factory "STEPOUT" test (cal_mode 9) before using them in
  the field.

## Motor timing, re-read (2026-12-02; key points re-checked by hand)

The six ramp profiles are selected by `0xDB930(n)` (jump table `0xDB950`).
The descriptor at 0x5FDA57D8 holds +0x10 = accel table and +0x14 = its
length.

- **Profile 0: `0x4C7F54` = [2000, 1000], decel `0x4C7F5C` = [1000].**
  - Referenced only at `0xCF098` and by the selector (`0xDB960`/`0xDB96C`,
    `0xDB99C`/`0xDB9A8`), CONFIRMED.
  - It times the moves around the AF scan, not the scan itself.
- **Cruise speed (CONFIRMED).** Every move computes
  (accel[len−1] + 2^(s−1)) >> s at `0xE1F7C`–`0xE1FA4`.
  - The subagent reads s = 7: focus drive mode 3, 128 sub-steps per step.
  - So 1000 runs as 1024 µs per step, and 900 would run as 896.
- **The AF scan uses profile 2**, filled per AF by `0xDB778(pps)` from the
  frame period. Coarse: 11 steps at 60 fps ≈ 660 pps. Fine: 3 steps ≈ 180
  pps. Subagent's decode, spot-checked.
- **No faster precedent.** Leica never drives this motor faster than
  1000 µs per step: re-homing uses 1250, 2000 and 10000.
- **Lost steps.**
  - There is no encoder.
  - The re-home `0xD8ED8` stores a step-out count at 0x5FDA5608+0xB8. It is
    shown only in a factory overlay.
- **The time budget of one AF** (bright light, subject at 1 m; subagent's
  arithmetic, UNVERIFIED):

  | Part | Approximate time |
  |---|---|
  | Motor | ~94 ms |
  | Frames | ~170–190 ms |
  | Fixed waits, after 01/02 | ~25–30 ms |

  Frames dominate. The bigger lever is "path B": the governor `0x1565B4`,
  evaluated at AF start (thresholds `0x15663C`/`0x1566B0`/`0x1566D0`), can
  choose a local scan around the current position instead of returning to
  infinity. Its gates `0x15D844`/`0x1622D4` are not traced.
- **Corrections to the list above.**
  - #4: don't change `0x4C7F5C` (800 runs as 768 µs anyway).
  - #6: the thresholds select path B; they do not slow the scan near the
    peak.
  - #8: `0xCD548` is a 5 ms energise/hold wait, and its literal is shared
    with another motor at `0xCCAC8`.
