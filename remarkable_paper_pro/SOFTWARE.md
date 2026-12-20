# reMarkable Paper Pro: software, boot chain and display stack

Short names are as in `HARDWARE.md`. **UNVERIFIED** means not proven from
source or an official page. Anything marked *single-source* comes from one
community repository and hasn't been reproduced.

## OS

- reMarkable OS, codename **Codex**, built with Yocto. The 3.29.1.0 SDK
  sysroot `os-release` reads `NAME="Codex Linux"`, `VERSION="6.0.112 (wrynose)"`.
- Kernel by OS release (`git ls-remote reMarkable/linux-imx-rm`): 6.1.55 for
  3.14–3.18, 6.6.52 for 3.19–3.22, 6.12.x for 3.23–3.29.
- Qt 6 (`libQt6Core.so.6.10.3` in the 3.29.1.0 SDK).
- UI: `xochitl`, proprietary, a systemd unit. Documents are in
  `/home/root/.local/share/remarkable/xochitl`.
- SDK and toolchain: `https://developer.remarkable.com/links`. The 3.29.1.0
  ferrari toolchain installer is
  `remarkable-production-image-6.0.112-ferrari-public-x86_64-toolchain.sh`.

## Boot chain

```
i.MX8MM boot ROM (HABv4)
  └► SPL            mmcblk0boot1, signed      HAB-checked always
      └► u-boot.itb (ATF + OP-TEE + U-Boot)    HAB-checked always (SPL never sees "unlocked")
          └► /boot/fitImage on root A or B     HAB-checked unless the board is unlocked
              └► rootfs                        dm-verity + signed root hash unless unlocked
```

Proven in U322:

- **SPL always enforces.** In the SPL build, `board_is_unlocked()` returns
  `false` (`board/reMarkable/ferrari/unlock.c:216-226`, inside
  `#ifdef CONFIG_SPL_BUILD`, lines 19–230).
- **U-Boot proper honours unlock.** Its `board_is_unlocked()` reads
  `SNVS_LPGPR0 & BOOT_UNLOCKED` (`unlock.c:255-261`), and
  `imx_hab_is_enabled()` returns false when it is set
  (`arch/arm/mach-imx/hab.c:874-882`). **An unsigned kernel fitImage boots on
  an unlocked unit.**
- **Verity off when unlocked.** `include/configs/ferrari.h:85-103`: the locked
  path boots `root=/dev/dm-0` with
  `secargs=module.sig_enforce=1 dm_verity.require_signatures=1`. The unlocked
  path sets `rootdev=/dev/mmcblk${mmcdev}p${mmcpart}` and clears `secargs`.
- **A/B with fallback.** Root A is p2 and root B is p3. Each slot has an error
  counter in SNVS LPGPR0. When one slot reaches `ROOT_ERROR_MAX` it switches
  slots and sets `ROOT_PART_FALLBACK`, which boots with
  `systemd.setenv=RESCUE=1` (`spl.c:357-402`, `ferrari.c:214-215`, `lpgpr.h:25`).
  When both slots are in error, SPL goes to USB recovery.
- Partitions (community `lsblk`, remarkable.guide issue #74): p1 `/data`
  100M, p2/p3 root 4G each, p4 encrypted swap, p5 encrypted `/home`.

**What this means for us:** our own kernel and rootfs are possible.
SPL, ATF, OP-TEE and U-Boot are **not**: they stay reMarkable-signed.

## Developer mode

reMarkable's page, https://developer.remarkable.com/documentation/developer-mode,
says it "disables most parts of secure boot, but it does not disable disk
encryption". It also factory-resets the device and shows a warning on every
boot. Root SSH is then at `root@10.11.99.1` over USB, with the password under
Settings → General → Help → About → Copyrights and Licenses.

Code-level facts the page does not state (U322 `unlock.c`):

- Unlocking needs a **double-press of the power key within 30 s** during
  boot (`unlock.c:32-52`). Next to the wait, the source has the comment "We
  should display unlocking screen here", so the panel may show no prompt.
  On a timeout `unlock_allowed()` returns false and nothing else happens.
  On success it runs `factory_reset()` first.
- **Unlocking burns an OTP fuse** ("Indelible Marking", `unlock.c:183-185`:
  `fuse_prog(BOARD_INFO_OTP_BANK, BOARD_INFO_OTP_WORD, BOARD_INFO_LOCK_DIRTY)`).
  Relocking does not clear it. **The unit stays permanently marked as having
  been unlocked.**
- The unlock state is sealed with CAAM into the devconfig area of
  `mmcblk0boot1`.

## Recovery

- **Recovery mode**, from https://developer.remarkable.com/documentation/recovery-mode:
  1. With the tablet on and on a charger, hold power for 25–30 s.
  2. Release for a second or two.
  3. Press once for a second or two, then release.

  It then "waits for communication via SDP" (Paper Pro VID:PID `1fc9:0134`).
  Holding power for 7–10 s exits. reMarkable's `rm_recover restore` /
  `reset` (Linux host, `/recovery-for-linux-host`) reinstalls the OS and
  **disables developer mode**.
- **Automatic fallback.** A broken kernel or rootfs in one slot falls back to
  the other slot, then to SDP (above).

## Brick-risk rules for this project

| Action | Risk | Rule |
|---|---|---|
| Run our app from `/home`, xochitl stopped | low: reboot restores stock | default way of working |
| `mount -o remount,rw /` and edit rootfs | medium: the official page warns the tablet may not start; A/B fallback should catch it | only for a tested reason, never during M0–M3 |
| Custom kernel in `/boot` | medium: same fallback | milestone M8 at the earliest, after recovery is proven |
| Edit `xochitl.service` so our app starts at boot | **high**: on an encrypted unit xochitl unlocks `/home`; xovi's author reports bootloops | never; take over after boot instead |
| Write `mmcblk0boot0/1`, fuses, `u-boot.itb` | **brick** | never |
| VCOM / EPD rail sysfs | possible panel damage | never |

## Display stack

The waveform engine is a **software timing controller in userspace**, inside
the proprietary `/usr/lib/plugins/scenegraph/libqsgepaper.so`. Its strings
include `EPFramebufferSwtcon`, `EPFramebufferAcep2` and `/dev/dri/card0`.
It generates each 405×1084 scanout frame as one step of a waveform and
pushes it through atomic KMS.

- The open-source Qt platform plugin (`reMarkable/epaper-qpa`) has a no-op
  `flush()`. Only Qt Quick content rendered through `libqsgepaper` reaches
  the panel; Qt Widgets do not.
- **Framebuffer:** a QImage of 1620×2160, stride 6528, `Format_RGB32`, owned
  by the engine. A second internal `Grayscale8` image also exists.
- **Lock:** `/tmp/epframebuffer.lock`, exclusive. Only one process can own
  the panel.
- **Waveforms:** `/usr/share/remarkable/*.eink`, chosen by panel serial.
  The SDK also ships `ct33_{best,fast,pen,std}.bin`. The file format has
  been decoded only in single-source `rmpp-display-notes`: XOR 0x08, then
  LZ, then 8 modes × 9 temperature bands of 32×32 transition matrices.
- **API** (C++ symbols, used by epfb-re and quill):
  - `EPFramebuffer::instance()`
  - `swapBuffers(QRect, EPScreenMode, QFlags<UpdateFlag>)`
  - `swapBuffers(QRegion, EPScreenModeMap, flags)`
  - `EPScreenMode` values: 0 Pen, 1 Mono, 2 Animation, 3 UI, 4 Content, 5 Sleep.
  - `UpdateFlag::CompleteRefresh = 1`.
- **The ABI changes between releases.** OS 3.28 removed the `EPContentType`
  parameter (quill PR #5). We pin our symbol table per OS version and refuse
  to run on an unknown one.
- **Timing** (single-source, OS 3.27, 300×300 rect): `swapBuffers` returns in
  1–16 ms. Waveform completion takes Pen ≈ 372 ms, Content ≈ 1086 ms.
  Partial updates work, and disjoint rects in one call cost the same as one.
  First-pixel pen latency has **not** been measured for any third-party code.
- Colour strokes in fast modes: KOReader notes that "fast refresh mode loses
  color on color-enabled devices".

### Ways to drive the panel

| Path | How | Pros | Cons |
|---|---|---|---|
| **A. epfb (direct)** | stop xochitl, `dlopen` the device's `libqsgepaper.so`, call `EPFramebuffer::instance()`, capture the QImage, `swapBuffers` with per-rect modes (epfb-re, quill) | lowest latency available; full control of modes per region | ABI pinned per OS release; proprietary lib can't be redistributed |
| **B. Official Qt Quick** | `QT_QUICK_BACKEND=epaper app -platform epaper` | supported by reMarkable | refresh decided by the scenegraph, not us; poor for ink |
| **C. qtfb / AppLoad** | shared-memory FB drawn inside xochitl's scene | runs next to xochitl; good dev loop | xochitl's event loop sets the latency; no tilt, hover or eraser |
| **D. Own SWTCON** | decode `.eink`, generate cumulus frames over KMS ourselves | no proprietary dependency; truly low level | ferrari frame format unpublished; months of RE; panel-damage risk |

**Decision:** A for the product path, behind a display interface that also
has a desktop backend. D is the thesis's stretch research track (see
`ARCHITECTURE.md`).

### Taking over from xochitl

This is quill `scripts/takeover.sh`, shown on OS 3.27.3.0 and 3.28.0.172:

1. Boot normally. xochitl unlocks the encrypted `/home`.
2. Hold a wake lock (`/sys/power/wake_lock`). Otherwise autosleep resumes
   into a second xochitl.
3. `systemctl stop xochitl`. Do not `mask` it: the daemon-reload drops SSH.
4. `rm -f /tmp/epframebuffer.lock`.
5. Run our binary with `LD_LIBRARY_PATH` including
   `/usr/lib/plugins/scenegraph`. A `QCoreApplication` must exist for the
   process lifetime.
6. On exit: release the wake lock and `systemctl start xochitl`.

OTA updates replace the rootfs, so everything we ship lives under `/home`.
