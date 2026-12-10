# X2 1.1: shutter-to-card save pipeline (DNG)

CONFIRMED = instructions read at the cited addresses. UNVERIFIED = inferred.
Static call graph (BL only, built with a throwaway script); calls through
function pointers are not followed, so "nothing reached" claims are bounded
by that.

## The pipeline

1. **Two tasks, mailbox-driven (CONFIRMED).**
   - Task 14 (entry `0x330c94`, prio 11) blocks on mailbox 4 (`0x330cbc bl 0x91c8`),
     runs the shot via `0x2e5b88` / `0x2e5e98` / `0x2e5edc` (reaches the still
     capture `0x122d58`), bumps the pending counter `[0x5fdb1a24]`
     (`0x330e74`..`0x330e80`) and posts to mailbox 5 (`0x330eb0 bl 0x9120`).
   - Task 15 (entry `0x330eb8`, prio 13) blocks on mailbox 5 (`0x330ef4`) and
     does the develop/save stage (reaches the ISP runner `0x18b2b8`, the
     save-queue enqueue `0x33969c` and FAT I/O `0xf95c4`).
   - So capture of the next shot already overlaps saving of the last.
2. **Raw buffers alternate in two slots (CONFIRMED).** `0x3321a4` returns
   `pending % 2` (`0x3321d8`..`0x3321e8`). Burst depth is likely 2 raw
   buffers (UNVERIFIED: the allocator `0x33f8a8` / `0x34009c` was not decoded).
3. **The DNG is assembled in place, in front of the raw (CONFIRMED).**
   `0x1145c4` (called from the save builder `0x338bac` at `0x338fa8`) sets
   `header = raw_ptr − 0x2D25E` (`0x114614`..`0x114624`), memcpys the TIFF
   header (0x2CD0 bytes, `0x114630`) and the preview area (`0x114650`,
   `0x114674`, 0x2A300 bytes), then pads with 0xFF (`0x114698 bl 0x3ae9fc`).
   No copy of the 24 MB raw was found on this path: the file is one
   contiguous buffer (raw written by the sensor DMA). That a single write
   call sends it is UNVERIFIED (the FAT layer is not decoded).
4. **Save queue (CONFIRMED).** `0x33969c` fills slot arrays indexed by file
   number: address `0x5fdaeed4[]`, size `0x5fdaf1f4[]`, pending flag
   `0x5fdaf514[]` and more (200 slots, `0x332338 cmp r5,#0xc8`).
   `0x3322d8` computes the free space left after the queued files, rounding
   each up to whole clusters (`[0x5fdb6a34] << 9`).
5. **SD block layer (CONFIRMED), well designed.**
   - Write entry `0x16f68` (via `0x143a4` ← `0x13694` ← FAT `0xf95c4`):
     it aligns to 32 sectors (16 KB), then to 0x2000 sectors (4 MB, the SD
     allocation unit), then issues **0x8000-sector (16 MB) multi-block
     writes** (`0x170a0 mov r2,#0x8000`), then the tail. Every chunk goes
     to `0x17604`, which retries up to 10 times (`0x176a8 cmp r4,#0xa`).
   - Auto-CMD23/CMD12: chosen in `0x1e6c0` from flags `0x504c6e65` /
     `0x504c6e66`, both initialised to 1 in the image (file `0x4c6e65`/`66` =
     01 01), so multi-block transfers use Auto CMD23 (`0x1e7c4 orr r0,r4,#8;
     orr r4,r0,#2`).
   - SDMA with 512 KB boundary (`0x178f8`), 48 MHz High-Speed (speed.md).

## Waste found

| Item | Where | Cost | On the normal (no-flash) DNG path? |
|---|---|---|---|
| 80 ms busy-wait | `0x12f27c` in `0x12f208` (called from capture `0x122dd0`) | 80 ms | **No**: runs only when `0x12f164` returns 1, which needs flash on (`[0x5fda5338+0x25]`, `0x12f178`) or a strobe state (`0x12f198`..`0x12f1b0`). A flash settle; leave it. |
| 50 ms busy-wait | `0x1363fc` in `0x1363ac` | 50 ms | **No**: only when `0x3c4b3c()==1` (strobe present, `0x1363e4`). |
| 2 s busy-wait | `0x12f2b8` | 2 s | **No**: only when `[0x5fda5238+0x126]==0x11` (special mode). |
| 0xFF padding in every DNG | header area fixed at 184,926 bytes (`0x2D25E`, used at `0x10dadc`, `0x114618`, `0x2dd728`, `0x33f914`, plus the StripOffsets value `0x238590`); measured in a real file: 88,660 bytes of 0xFF after the 84,794-byte preview, plus 3,648 bytes of 0xFF after the raw | about 92 KB per file, 0.38 %, about 4–5 ms at 20 MB/s | Yes, but too small to justify changing five constants |
| 10 ms polling sleeps | `0x343b80` (`0x343bac`, `0x343bc4`, `0x343c08`) | up to 10 ms latency per poll | **No**: called from UI flows (`0x22fdb0`, `0x22fdc0`, `0x269db4`) |
| 40 ms sleep | `0x3139f4` in `0x3139a0` case 1 | 40 ms | **Not shown on the shot path**: 19 callers, all in UI/mode code |
| 12-bit unpack/repack | `0x10b2bc` | full-frame pass | **Only for long-exposure dark frames**: sole caller `0x1a5750` in `0x1a5500`, reached from capture `0x12312c` when `[+0x80]` is non-zero |

- In the static graph from the capture roots (`0x122d58`, `0x18b2b8`,
  `0x338bac`, depth 5, 974 functions), the non-flash path has **no fixed
  waits** other than the AF settle waits already patched (`0xccc40`) and
  1 µs register waits. CONFIRMED within the static-graph limits.
- The dead compare at `0x2e5d48` (`cmp r0,#5` then an unconditional
  `mov r0,#1`) looks like a burst limit of 5 compiled away; harmless as
  read. Its purpose is UNVERIFIED.

## Not verified

- The FAT layer (`0xf9xxx`–`0xfexxx`, closed source, no strings): whether a
  24 MB file goes down as one contiguous run or cluster by cluster with FAT
  updates in between. The block layer would make it efficient if the FAT
  layer passes big runs.
- What task 15 does before writing (full-size raw→YUV development for the
  review and the preview) and how long the ISP takes.
- The raw buffer count and the allocator (`0x33f8a8`, `0x34009c`).

## Patches

None drafted. Nothing found on the normal DNG path is both a confirmed cost
and safe to remove. The fixed waits are all flash or special-mode; the
padding is about 0.4 %; and the SD layer already writes aligned 16 MB
multi-block chunks with Auto CMD23 at the bus limit.

## Measuring on the camera

- DNG only, review off, focus manual (so AF time doesn't mix in), a fast
  card (V30 or better), a 5-shot burst and then single shots.
- Film the card-busy light and the screen with a phone at 240 fps.
  Measure: (a) shutter press to light on; (b) how long the light stays on per
  file; (c) the interval between the burst's 2nd and 3rd shot (buffer full
  versus not). With 24.45 MB per file, (b) gives the card's actual MB/s.
  If (b) is about 24.45 MB divided by the card's rated write speed, the card
  is the limit and no firmware patch will help.

## The card write path, traced (2026-12-02; subagent, key points re-checked by hand)

- **The card writer is task 6:** entry `0x2E0BB4`, created at
  `0x2205CC`–`0x2205F0` with priority 14 (`mov r2,#0xe` at `0x2205D4`,
  CONFIRMED).
  - Task 15 builds the file (`0x2DF53C`) and queues it (`0x33969C`).
  - The writer writes each file in one call (`0x2E0EB8 bl 0x32C0E4`,
    CONFIRMED).
- **The file system writes each contiguous extent in one call.** The block
  layer (`0x16F68`) splits it into 16 MB chunks, each sent as one CMD25.
  The command word `0x193A0020` is used at `0x1D76C`/`0x1D900`, CONFIRMED.
- **SDMA in 512 KB segments, with Auto CMD12** (not Auto CMD23 as written
  earlier).
  - **Never patch `0x4C6E65`/`0x4C6E66`.** Forcing Auto CMD23 disables SDMA
    (`0x19084`–`0x190A4`).
- **Bus.** 4-bit (ACMD6), and high-speed (CMD6) when the card supports it.
  - UHS-I (S18R) is attempted when the host's capabilities advertise it
    (`0x2091C`/`0x209DC`). This corrects speed.md; whether the X2's
    controller advertises it is hardware, UNVERIFIED.
- **The bus clock in MHz is stored at `0x5FDB8E04`** (CONFIRMED arithmetic,
  `0x1FF98`–`0x1FFD8`, `0x20628`–`0x20664`):
  - the base, in kHz, is the capability field (bits 15:8) × 1000, with a
    48000 fallback;
  - the stored value is base ÷ 1000, then ÷ (2 × divider) when there is a
    divider.

  A v3 preset path can hold it near 24–25 MHz (subagent, UNVERIFIED).
  Patch 17's debug record now carries it, with the high-speed and UHS flags
  `0x5FDB8E5D`/`0x5FDB8E5E`.
- **No fixed delays in the write path.** It only spin-polls, with timeouts.
- **Decision.**
  - If the record shows about 48–50 MHz, writing is at the high-speed limit
    (about 20–22 MB/s) and no write-path patch helps.
  - If it shows about 24 MHz, a clock change could nearly halve the write
    time, but it touches SD timing: high risk, and only with care.
  - Raising the writer's priority (`0x2205D4` 0xE → 0xC) is untested and
    could starve task 15.
