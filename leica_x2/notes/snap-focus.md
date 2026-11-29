# Full-press snap and back-button focus: X2 1.1

CONFIRMED = read the instructions cited. LIKELY/UNVERIFIED = inferred.

## Buttons (CONFIRMED, factory key-test table at 0x47A804, used at 0x3025C4)

Code / key: 0x41 S1, 0x42 S2, 0x05/06/07/08 up/down/left/right,
0x09 MENU/SET, 0x55 PLAY, 0x4B DELETE/FOCUS, 0x78 WB, 0x79 ISO, 0x7B INFO,
0x91xx setting wheel, 0x92xx setting dial, 0xA0x orientation sensor,
0x21/0x61 card cover, 0x26/0x66 flash up/down. No AF-ON or Fn button.

## Shutter path (CONFIRMED unless marked)

- Switch status comes from the sub-CPU by request: 0x314150 sends
  {cmd 3, sub 1} through 0x21935C and returns a 32-bit word.
  0x3143BC(k) interprets bits 31 and 30 (0x3143E4–0x314508):
  k=0 → bit30 clear; k=2 → bit31 clear; k=4 → bit31 clear and bit30 set;
  k=1 → both clear (with a continuous-mode exception and a lock at
  0x5FDB6A3C). Treating the bits as active-low S1/S2 (LIKELY), **k=1 means
  S1 and S2 both active: a full press**, whichever bit is which; k=4 is
  half-press only.
- App task event switch 0x21D1C8 (halfword table at 0x21D234; event byte
  0x5FDFBD01 posted by 0x21B47C): event 0x51/0x76 → 0x21D838 →
  **0x122D0C = S1 processing** (AE, then AF), synchronous in that task.
  Event 0x11 → 0x21D730 → 0x330504 → the shooting sequence state machine
  0x33051C (states 0–6, table 0x3305B4; waits on event flag 8, whose bits
  are set by the capture tasks 0x330C94/0x330EB8, not by keys). Which key
  posts event 0x51 vs 0x11 is UNVERIFIED (the key manager 0x312DF4/0x313000
  was not traced to the post).
- S1 processing: 0x122D0C → 0x13C338 or 0x13C66C (picked by 0x13ED28) →
  0x141BB4(1) → **0x1562E4 "AF needed?"** (its only caller is 0x141BC0) →
  if 1, AF handler 0x141768. 0x1562E4 returns 0 when settings
  0x5FDA5438+0x95 = 4 (LIKELY the MF focus mode) or when +0x90 > 1 and
  +0x26D ≠ 1, so the firmware already skips AF in some AF-mode cases.
- S2 in the sequence (0x2E5C70): 0x331D14 → 0x2DC3A8 → 0x3143BC(1). If the
  full press is still held it does not run S1 processing again (assumes it
  ran on S1); if it was already released (a quick stab), it runs 0x122D0C
  itself at 0x2E5D94 before capture. So "S1+S2 together" today means: AF
  runs on the S1 event while S2 is held, and the capture follows it.

## Moving the lens to a distance (CONFIRMED)

- 0xD69C0(dist_mm, zoom) converts a distance in **mm** to a focus position
  (clamped to the table 0x418B68: 100000, 10000, … 300 mm). Normal AF calls
  it through 0xD6D44(zoom, dist) with zoom = 0xCDF08() ([0x5FDA5804]).
- 0xCD218(mode, pos) moves the focus motor. It rejects targets outside the
  calibrated limits (0xD66A4 / 0xD6730, error 2, no move). Per-mode tables:
  wait-for-idle before 0x4189EC, wait after 0x418AD0, poll-until-done
  0x418B1C. Mode 0 waits before, waits after and polls, so it returns with
  the lens stopped. AF's final drive uses modes 3 and 5.
- Template already in the firmware: 0x161740 = move to 100 m:
  `bl 0xcdf08; ldr r1,=100000; bl 0xd6d44; mov r1,r0; mov r0,#0; bl 0xcd218`.
- MF Position Memory's storage was not traced (0x5FDA5238+0x88 is a
  candidate at 0x161724). The snap uses a fixed 2.5 m for now.

## Full-press snap design

Replace the AF-needed decision with: run the original; if it says AF and
0x3143BC(1) says the full press is already down, move to 2.5 m (mode 0,
blocking) and return 0, which takes exactly the path the firmware takes in
MF mode. A normal half-press (S2 not yet down when AF is about to start)
runs AF as before. Half-press first, then full press: AF ran on S1, and the
S2 sequence doesn't call S1 processing again while S2 is held, so the snap
never overrides a real AF result.

Files (patches_snap/), all "old" bytes checked; they stack with 00–03:

| File | Offset | Bytes | What |
|---|---|---|---|
| `snap-gate.json` | 0x941B4, 0x91EEC | 8 + 4 | reclaims the factory register dump (needed for its space) |
| `snap-code-at-91ef0.json` | 0x91EF0 | 72 | the snap code (18 instructions + the 2500 mm literal) |
| `snap-hook.json` | 0x141BC0 | 4 | `bl 0x1562e4` → `bl 0x91ef0` |
| `snap.s`, `hook.s` | | | sources; CAVE can move: reassemble with `x2upd asm` |

## Risks

- **Bit semantics** of 0x3143BC(1) are inferred from its four cases (LIKELY).
  If wrong, either every half-press snaps (visible at once: the lens jumps
  to 2.5 m) or snap never triggers. No hardware risk: both are normal paths.
- **The window** is "S2 down by the time AE has finished". If AE is short,
  some fast presses still get normal AF. A wider window (poll 0x3143BC(1)
  for N ms) would delay every half-press by N ms; not done.
- **Lens moving at capture:** mode 0 waits until the motor stops before
  returning (CONFIRMED tables), same as the firmware's own 100 m move.
- **AF state:** returning 0 is the MF-mode path, and also what the firmware
  does in AF mode for some continuous-drive frames (0x1562E4). What the AF
  frame display shows after a snap is UNVERIFIED (likely no green box).
- **Side effect:** 0x3143BC sets 0x5FDB7EE0 = 1 when 0x5FDB86AF = 1; the
  existing callers have the same effect. It also does a sub-CPU round trip
  (a few ms, UNVERIFIED) on every S1 in AF mode.
- The snap distance can't be changed in the menu yet: edit the literal
  (0x91F34) or reassemble.

## Back-button focus (sketch only)

There is no AF-ON button; DELETE/FOCUS (0x4B) is the only candidate in
shooting mode. It would need (1) a setting; (2) in the hook above, return 0
whenever back-button mode is on, so S1 does AE only; (3) the 0x4B handler in
shooting mode to post the S1 event (0x51) to the app task, not call AF from
the key task. The 0x4B shooting-mode handler was not found, so this stays a
sketch. Lens position persists between presses (AF only moves on request).

## Test on the camera

1. Flash with the gate, code and hook (plus 00 canary).
2. AF mode, 1-point. Half-press on a near object: AF as before.
3. Full press in one motion, aimed at a close wall: the lens should drive
   to 2.5 m (sharp beyond about 1.5 m at f/5.6) and fire with no AF hunt.
   Compare shutter lag on 240 fps video with stock.
4. Half-press, hold, then full press: must keep the AF result.
5. MF mode: full press must not move the lens.

## Checked by hand

- **The snap code copies Leica's own move.** It calls the same functions in
  the same order as the firmware's move to 100 m at `0x161740`:
  `0xCDF08` → distance in mm → `0xD6D44` → `mov r1,r0; mov r0,#0` →
  `0xCD218`.
- **The bytes are right.** Reassembled with `x2upd asm` at `0x91EF0`, it
  gives the same 72 bytes. The hook decodes to `bl 0x91EF0`, and the gate
  patches decode to `mov r0,#0; bx lr` and `bx lr`.
- **What `0x3143BC(1)` means, settled by Leica's own use.**
  1. Leica's S2 sequence calls `0x331D14` → `0x2DC3A8`, which returns
     `0x3143BC(1)` unless the flag at `0x5FDB7E7A` is set.
  2. At `0x2E5CD8`, a result of 1 skips AE/AF and goes to capture. Any
     other result runs AE/AF (`0x122D0C` at `0x2E5D94`) first.
  3. That only makes sense if 1 means "shutter still fully held, AF already
     done". So 1 = full press, as the snap code assumes.
- Source: `patches/src/09-snap-focus.s`.
