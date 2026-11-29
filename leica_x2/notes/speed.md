# Leica X2 1.00: speed and hardware notes

Addresses are main.bin offsets = runtime addresses (main loads at 0).
CONFIRMED = read the code. LIKELY = inferred.

## Components

| Part | What | Evidence | Conf. |
|---|---|---|---|
| CPU | ARM946E-S (MPU, no MMU), caches on | CP15 c6 region regs, c5 ext. access perms, SCTLR \|= 0x1005 at 0x484 | CONFIRMED |
| MPU regions | R0 0-4G bg; R1 0x0000_0000 256M I+D+WB; R2 0x4000_0000 256M I only; R3 0x5000_0000 256M I+D+WB; R4 0x6000_0000 256M uncached | 0x40c-0x494 (c2=0xA D, c2.1=0xE I, c3=0xA WB) | CONFIRMED |
| RAM | data/BSS 0x5FDA0000-0x5FF36BB8, stacks 0x5FFCA000-0x5FFCF000, IRQ save 0x504C6C00. DRAM very likely starts at 0x5000_0000 and holds the whole image, with address 0 a second view of it: 0x50xxxxxx pointers land in the image's data region 0x4C0000-0x502B9C, plus variables just past its end | reset code 0x20-0xf8; pointer survey (see README) | LIKELY |
| RTOS | uITRON-4-style, linked in (no SVC). cre_tsk=0x7808, sta_tsk=0x7abc, dly_tsk=0x8800 (timeout -> E_OK), lock/unlock 0x6c78/0x6c8c | call shapes, 0x37c | CONFIRMED (names LIKELY) |
| Tasks | 33 created at prio 6-16; table of cre_tsk calls mostly 0x2205bc-0x220968 and 0x2683e4-0x26854c | scan of 0x7808 callers | CONFIRMED |
| Debug print | 0x6acf0 is a stub (returns). 586 calls cost ~nothing. sprintf=0x3a8dd8 still runs in lens *test* dispatcher only | 0x6acf0 | CONFIRMED |
| Busy wait | 0x6ad04 (n x 1000 volatile loops), 1 caller (0x73010) | | CONFIRMED |
| Internal flash | Samsung OneNAND, XSR/Whimory stack: ONLD, BML/BBM, STL, VN, BIF, SM | log tags | CONFIRMED |
| SD host | SDHCI 3.0 at 0xE1A00000 (id 0xB via 0x14e44) | caps +0x40 bit21, HC +0x28 | CONFIRMED |
| SD modes | Init 380 kHz; Default 24 MHz; High Speed 48 MHz (CMD6 0x00FFFFF1 / 0x80FFFFF1 at 0x21074/0x21098, HS enable +0x28 bit2); SDHC (ACMD41 0x40FF8000); exFAT/FAT16/FAT12 strings. No UHS-I: no S18R in ACMD41 | 0x1ff8c, 0x1fcfc, 0x21074 | CONFIRMED |
| SD clock | 10-bit SDHCI v3 divider, ceil(base/2/target), base from caps (fallback 48 MHz) | 0x204f4-0x205a8 | CONFIRMED |
| SD DMA | API 0x19018(mode, boundary_kB, n): 0 PIO, 1 SDMA, 2 ADMA1, 3 ADMA2. Used: SDMA, 512 kB boundary (0x17900) | 0x19018, 0x178f8 | CONFIRMED |
| Image processor | registers at 0xF011_0000-0xF01B_xxxx; named map below | reg-dump routine 0x91eec-0x937f8 | CONFIRMED |
| Clock gen | CLKGEN 0xF000_0000. Main PLL set at 0xd8b8 (0xF0000010=0x1017A0C, 0xF0000014=0x12). Video PLL 0xF0000018 via 0xa5eec, f=N*48/M MHz -> 432 MHz (16x27 MHz), switched per display mode | 0xd8b8, 0xa5eec | CONFIRMED (CPU MHz unknown) |
| DDR | DDR CTRL0 at 0xF003_0000 | reg dump | CONFIRMED |
| Lens | barrel extend/retract DC motor ("dcpz", ex power-zoom code), stepper iris, stepper shutter, AF stepper; code 0xcc000-0xdf000; extend=0xd9140, retract=0xd9618, test dispatcher 0xdc5ac | strings | CONFIRMED |
| Sub-CPU | 8-bit MCU, firmware SUB_FIRMHEX updatable from card; IS ("TEBURE") firmware version shown | strings | LIKELY |
| Audio | sample-rate switch 0x3afd84 (8k-48k) | | LIKELY |
| Third-party | libpng 1.2.5, zlib 1.2.1, Tokyo Electron Device 2009-2010 code | strings | CONFIRMED |

### Image processor register map (0xF0xxxxxx)
SYSTEM 0xF0010000, DDR 0xF0030000, CCD CRCT 0xF00F0000, DEFC 0xF00F0E00,
ROUTE/SRAM MGR/WAIT/V LATCH 0xF0110010-0xF01100C0,
SIG0 (VLN_C, DELTA DARK, DARK SHADING, BAYER_NR 0xF01122C0, FPNR 0xF0112300, RWMEDF, RTDEFC, PMC) 0xF0112100-,
SIG1 (3DDNR 0xF0113100, RAW ZOOM, WHITE BALANCE 0xF0113480, SHADING1/2, GRV_C) ,
PRE_TOP (HSEP, LM, RAWAPKNEE, CORRECT_G, CSEP, APGEN, GAPSUP, MEDF, SHUSA_C, APKNEE) 0xF0114000-,
MAT_TOP (APKNEE, RGBIIR, IGAMMA, RGBLMAT, PSTIGAM) 0xF0114C00-,
GAM_TOP (GAMDEC, GAM_BAS, YCMAT, GAMMA TABLE 0xF0115B00, SBUS GAMMA, RGBMAT_PL, GAMINT),
PST_TOP (Y_GAMMA, YUVHMF, YUVIIR, MKHAP, YSHD_C, APSUP, DITHER, SHOOT_G, CYVAREA, CUVCONT, CSUP, ECSUP, CKNEE, CUVLPF) 0xF0115E00-,
BLT_YUV 0xF0117000, YMED/C_SAT_C, CONTRAST 0xF0118000, YUV_MIX, FIR_TOP (YUVFIR, FOCALZM, ADD_RND, PRIVACY_MASK),
PSF_TOP, MT2_TOP, ZOOM 0xF011A000, CEQ 0xF011D000, DIS 0xF0130000, SIES 0xF0160000,
BIES 0xF0168000, BUFA 0xF0180000, BUFD 0xF01A0000, DOF 0xF01AC000, ROTATE 0xF01AD000, BUFEF 0xF01B0000.

## Speed: what I checked

- SD I/O: already at the non-UHS ceiling: 48 MHz x 4 bit = 24 MB/s raw. HS
  is used whenever card and host allow. No cheap win: 50 MHz needs a
  different base clock (+4%); UHS-I needs 1.8 V signalling hardware we have
  no sign of.
- SD DMA: SDMA with 512 kB boundary = ~60 boundary IRQs per 30 MB DNG.
  ADMA2 is implemented (mode 3) but would save only microseconds.
- Caches: I+D on for code and data RAM, write-back. Nothing to gain.
- Debug logging: compiled out (0x6acf0 stub). Nothing to gain.
- dly_tsk: 198 call sites. Histogram: mostly 1-100 ms. Long ones
  (2000 ms x6) are factory-ADJ "PLEASE PWROFF" screens (0x223a74-0x223b90);
  5000/3000/2000/1000/500/300/100 ms at 0x2346f8.. are an interval-timer
  task (task 8, entry 0x23467c, setting -> delay map). 180/84/50 ms at
  0x3b8cc8.. are in an I2C chip init driver (called via 0x108a14). None
  confirmed on the boot or shutter path yet.
- Per-shot processing: SIG0 Bayer NR in 2, 4 or 8 passes, plus CENH-NR,
  Sambo NR, 3DDNR, FPNR; hidden NRMODE OFF/FORCEON/FORCEOFF switch for
  long-exposure (dark-frame) NR. Pass counts scale shot-to-shot time at high
  ISO; dark-frame NR doubles exposure time. Thresholds not yet located.
- Lens extend (0xd925c): drive mode/speed chosen by flag: (2, 50) or
  (1, 100) at 0xd9378-0xd9398, then move-to-position 0xd7d68. This is the
  likely biggest single power-on cost, but it is mechanical.

## Ranked patch candidates

| # | Where | Now | Proposed | Effect | Risk | Conf. |
|---|---|---|---|---|---|---|
| 1 | NR pass selection (find ISO thresholds behind the BAYER-NR 2/4/8 paths) | 8 passes at top ISO | cap at 4, or make it a menu option | faster shot-to-shot at high ISO | IQ trade-off (more noise); safe for hardware | LIKELY (thresholds not found) |
| 2 | NRMODE (long-exposure NR) default | auto | expose OFF in menu | halves time for slow shutter | hot pixels on long exposures | LIKELY (variable not found) |
| 3 | lens extend drive 0xd9384 / 0xd9398 | 50 / 100 | use the faster mode always | quicker power-on | gear/motor stress, stall errors | LIKELY |
| 4 | SD DMA 0x178fc | SDMA 512 kB | ADMA2 (mode 3) | negligible | driver path untested on this card host | CONFIRMED, not worth it |
| 5 | SD HS clamp 0x1fd0c / 0x20050 | 48000 kHz | 50000 kHz | at most +4% | out-of-spec timing, corruption | CONFIRMED, not worth it |
| 6 | Main PLL 0xd8b8 | 0x1017A0C | none | - | brick | do not touch |

## Open questions

- CPU clock: PLL reference and post-divider for 0xF0000010/14.
- Boot path: the bootloader (not in any .upd) copies ~5.2 MB from OneNAND
  before main runs; measure power-on with a phone video before patching.
- Where the 1-shot capture state machine lives (dispatches through function
  pointers; static call graph doesn't reach it). Next: follow the shutter
  task (find which task entry polls the release button via the sub-CPU).
- SoC identity: register-block naming looks like a Japanese consumer DSP
  (possibly Sanyo-derived); no chip ID string found.
