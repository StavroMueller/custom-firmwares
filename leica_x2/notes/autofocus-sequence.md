# X2 1.1 AF, second pass (code read; main.bin = runtime address)

CONFIRMED = instructions read and cited. UNVERIFIED = inferred; drives no patch.

## Sequence

1. Handler `0x141768`
   - Calls `0x14183c` (flags, `0x1616c8`), then AF windows `0x14b94c` ×2.
   - AF exposure setup `0x156e8c` → `0x156d38`/`0x156df0` (brightness index +0x178; dim flag `0x5fdb5956` from `0x156b58`/`0x1577f0`).
   - Then AF entry `0x155f44` → `0x155f90`.
   - Afterwards `0x141800`: `0x141d60`==1 → final drive `0x1419a8`→`0x141638`, then history update `0x141924`, which stores the result in a 10-entry ring at `0x5fda5e90`, count `0x5fda5eb8`.
2. `0x155f90`
   - The context struct (0x2c bytes, zeroed by `0x155ed0`) lives at sp+0x44.
   - Optional first stage `0x14be84`, when `0x155c04` says so; it moves into mode 2 and runs `0x14df98`.
   - Then dispatcher `0x14b99c`.
3. Dispatcher `0x14b99c` has three paths. Each calls `0x14efec(ctx, mode)` to plan the scan, then a search:
   - A: `0x1559bc`==1 → mode 3, then `0x14c17c`; if the result is 3 → mode 1 and `0x14d3d4`.
   - B: `0x155b14(class)`==1 → mode class+3, then `0x14c17c`.
   - C: mode 0, then `0x14c17c`, optionally a second `0x14c17c` (the 7db4/7db5 re-run at `0x14bcf8`–`0x14be00`).
   - Result 0 or 3 → mode 1, then the fine search `0x14d3d4` (`0x14be04`–`0x14be7c`).
4. Scan plan `0x14efec`
   - Step size: `0x144018(7,..)` for mode 0, `(2,..)` for mode 3 (`0x14f228`–`0x14f260`).
   - Step lookup `0xd85e4`: step = 1000·sel·T1[i] / (T1[0]·T0[i]). The index i is forced to 0 by `cmp r3,#0; movls r2,r3; movhi r2,#0` (`0xd8618`–`0xd8634`). T0[0]=635 at `0x418c34`, T1[0]=29 at `0x418c4e`.
   - **Coarse = 7000/635 = 11 pulses, fine = 2000/635 = 3 pulses.** CONFIRMED.
   - `0x15df88` is a 4.8 KB decision tree that ignores its argument. Its 160 leaves are only `0xd85e4(7,0)` (64×) or `0xd85e4(2,0)` (96×), chosen by the phase byte `0x5fdb7d9c` (0 → 7, others → 2). It is an untuned placeholder table: a sign of schedule pressure. CONFIRMED.
   - The step is then clamped by motor capacity per frame (`0x154054`/`0x154114`) unless `0x5fdb7db0`. CONFIRMED (`0x144090`–`0x1440b0`).
   - Range ends:
     - infinity = lens position for 100 000 mm (`0x161a0c`/`0x161a14` literal 0x186a0 → `0xd6d44`)
     - near end from table `0x426a44`/`0x426a48` (0x12c)
     - mechanical limits ±3 (`0x143fc8`, `0x143fe8`).
   - Start point:
     - modes <4 → the infinity limit `0x5fda7964` (`0x14f374`)
     - modes ≥4 → current position − (mode−1)·step, clamped (`0x14f304`–`0x14f36c`).
     - Direction is also chosen from the position history (`0x15c9a0`: compares the current position with the limits and with past results in `0x5fda5e90`, and sets ctx+0x17; ctx+0x17==1 → plan `0x14fc50`).
   - Points = (end−start−1)/step + 1, clamped to 3..50 (`0x14f4b4`–`0x14f500`). The scan can extend past the planned end (`0x15d2c0` increments ctx+2).
5. Per point (`0x14c17c` loop `0x14c9c4`–`0x14cfa0`)
   - Record the AF filter values (`0x5fda5d78`/`7c`/`80`/`84`) and run the stop tests:
     - `0x151660`: steep-rise hand-off
     - `0x15b430` → `0x15c1e8`: peak passed
     - `0x15d484`: low-contrast abort; all evaluations ≤ 288 (`mov r5,#0x120`)
   - Then issue the next move `0x156544` → `0x15af60`.
   - Motor rate = steps·1e6/frame_µs, i.e. **one frame per point** in bright light. It is ×2/×3/×4 frames only when the dim flag `0x5fdb5956`==1 (`0x15af84`–`0x15afd4`). CONFIRMED.
6. Peak-passed rule `0x15c1e8` (called from `0x15bbe0`)
   - Count drops below the running max greater than max/16 (counters `0x5fdb7e0a`/`7e0c`) and greater than max/8 (`7e0b`/`7e0d`), for both filters.
   - Stop (`0x5fdb7db4`=1, `0x15c494`) when, for both filters, there are more than 1 drops of 1/16, or more than 0 drops of 1/8, or more than 1 low-level frame (thresholds `mov ip,#1; mov r1,#1; mov r2,#0` at `0x15c204`–`0x15c20c`).
   - So the scan stops 1–2 points after the peak. CONFIRMED.
   - `0x15c658` is a second, similar rule (max/16+16 with counters `0x5fdb7dd7`/`7dd8`). Nothing calls it (no BL/B, literal, or `add rX,pc` reference): dead code.
7. Peak position `0x154ec0`
   - Takes the plain argmax of the evaluations (`0x154fac`–`0x155004`), then calls `0x152794`.
   - `0x152794` uses differences between neighbouring evaluations (`0x15284c`–`0x1528b8`), integer division `0x3ad1dc`, and float routines `0x3ab43c`/`0x3abf18`/…, then writes the result position. So **sub-step interpolation exists**. The exact formula is UNVERIFIED.
8. Final drive `0x141638`
   - wait (`0x15d798`: 10 000 − (frame_µs − nominal), about 10 ms; pool `0x15dcc8`), or 10 ms (pool `0x142120`)
   - → move to peak∓3 (mode 3)
   - → 10 ms (pool `0x142120`)
   - → move to the peak (mode 5).
   - The approach is always from the scan's side, so backlash matches the samples. That is sound, not a shortcut.
   - Inside the move primitive `0xcd218`, a reversal waits for idle and then 10 ms (pool `0xcd55c`) **only if the motor is still pulsing**: `0xcd35c` `bl 0xcef1c; cmp r0,#0; bne skip`.
   - With patches 01+03 the fixed waits in this sequence total about 6–11 ms instead of about 30–40 ms.

## Shortcuts and waste found

- **Dead "wrong direction, reverse" logic.** `0x153cf4` only runs when ctx+8==1 (`0x14ccb4`). The only store of 1 to ctx+8 is `0x14ba04`, and `0x14ba24` stores 0 two instructions later in every path (`0x14ba1c` too). Other writers store only 0 (`0x14f068`, `0x155984`). This covers immediate-offset stores in `0x140000`–`0x162000`, all base registers. Turning it on would enable untested behaviour, and path A starts at an end of the range anyway. Not proposed.
- The untuned 4.8 KB step table (above), and the lens-table index forced to 0 (zoom-lens leftovers from the `dcpz` power-zoom code).
- Fixed busy-waits: `0x142120`, `0x14fa10`, `0xcd55c` (patches/01) and `0x15dcc8` (patch 03). Another 10 ms wait sits at `0x14a7ac` (pool `0x14b3c4`, fn `0x14a640`). That pool is also a divisor at `0x14ad14`, so changing it would alter the other use; left alone.
- The coarse step is 11 pulses at 1 frame per point. Bright light at 60 fps → 660 pps, under the motor's 1000 pps ramp top (`0x4c7f54`–`0x4c7f5c`, values only). A bigger coarse step would shorten the coarse scan. But the window of the fine scan (mode 1) after a coarse peak isn't traced: it uses the same `0x143f8c` limits through `0x161978`, possibly the full range. A bigger step could also clip the peak region. UNVERIFIED, so not proposed.

## Not verified

- Whether AF switches live view to 120 fps. AF reads the rate (`0x16fa50` from `0x15dcf8`, `0x15d798`, `0x143854`), but no AF-side call that sets the sensor frame rate was found.
- The motor's step-out margin. The factory test exists (strings `[cal_mode:9 cal_data:2/3]TST FW FOCUS STEPOUT ...`); its entry isn't traced.
- The fine-scan range; `0x14d3d4`/`0x14df98` internals; face-detect AF.

## Patch set (`patches/02-af-final-drive-wait.json`)

| File | Offset | Old → new | Effect | Gain | Risk | Conf. |
|---|---|---|---|---|---|---|
| 03-af-final-drive-wait | pool 0x15dcc8 | 10000 → 3000 | wait before the peak∓3 move in the final drive (`0x15d798` → `0x1416bc`/`0x141714`); the only users are `0x15d7c0`, `0x15d81c`, `0x15d830` | ≤7 ms per AF (when `0x5fdb7d97`=1, set at `0x14ceb8`) | low–medium: same class as 01; settle after the last scan pulse | high (code), medium (no ringing measured) |

Stacks with patches/01 (no overlap; tested: both apply in sequence).

## Measuring

Film the lens barrel and the LCD at 240 fps with a phone. Compare the time from half-press to the AF-confirm beep or frame, over 20 trials at fixed scenes (near/far, bright/dim), stock vs patched. Check focus accuracy on a printed test chart at 1 m and 3 m: the stock-to-patched sharpness of the focused frame should match.

## Faster live view during AF: no-go

- **The modes that exist.** The rate table `0x417DC4` lists 11 → 120 fps
  and 12 → 225 fps. But the mode word is only ever set to 0, 3, 8 or 12
  (writer `0xA3B80`, all callers pass constants: checked).
- **What AF uses.** AF picks 8 (60 fps) in bright light and 3 (42 fps)
  otherwise (`0x159380`, brightness flag `0x5FDB7D9B`), then restores the
  previous mode.
- **120 fps is out.** It has no setup routine. One would need video-clock
  (PLL) values of our own: not done.
- **225 fps (mode 12) has Leica's own setup, but is rejected:**
  - **The display isn't fed.** Mode 12's setup doesn't re-enable it: mode
    8 calls `0x1672C4` around the switch and mode 12 calls `0xA4658`.
    Live view would freeze during AF.
  - **The readout is about ¼ of the lines** (`0xF0100020`: 1563 against
    415 per frame), so contrast is judged on far less vertical detail.
  - **The motor step clamp is wrong for it.** `0x154054`/`0x154114` know
    only 120/70/60/42 fps; 225 falls back to a 33 ms period.
  - **The exposure is capped** at about 4.4 ms per frame, and every AF
    would add two sensor reprogrammings.
- **Net:** at most about 150 ms per bright AF, paid for with accuracy and a
  blank screen. Left alone. Details: the AF-225 investigation, summarised
  here.

