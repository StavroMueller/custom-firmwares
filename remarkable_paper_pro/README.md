# reMarkable Paper Pro: a Supernote-style OS layer

Thesis research (CS): can the reMarkable Paper Pro (codename **ferrari**,
i.MX 8M Mini, colour E Ink) run a replacement UI and OS layer, as low level
as the platform allows, that reimplements the Supernote OS feature set?
**Nothing has run on hardware yet.** The feasibility study and plan are done;
the code for M1 and M2 (`nib/`) builds for the desktop and cross-compiles
for the tablet.

Boot-chain facts come from U-Boot for OS 3.22 (U322), the newest one
reMarkable has published. The bootloader on a current device may differ
(UNVERIFIED).

| Path | What |
|---|---|
| `HARDWARE.md` | SoC, display pipeline, pen and touch, sensors, each with its source line |
| `SOFTWARE.md` | OS, boot chain, developer mode, recovery, **brick-risk rules**, display stack, how to take over from xochitl |
| `FEATURES.md` | Supernote's feature set, mapped to tiers and milestones |
| `ARCHITECTURE.md` | research questions, layered design, ink path, tech choices, milestones M0–M8 |
| `SOURCES.md` | every source, with commits and licences |
| `nib/` | **the code**: display/input HAL, ink engine, trace tools, desktop app, tablet app. See `nib/README.md` |
| `tools/survey.sh` | read-only device survey, fed over SSH; writes nothing on the device |
| `surveys/` | survey output, one file per device and OS version |
| `vendor/` | **gitignored.** `libqsgepaper.so` and waveforms copied off the device; reMarkable's, not redistributable |

## Feasibility in one screen

- **Our own userspace: yes.** In developer mode we get root SSH and can
  stop xochitl and drive the panel ourselves. This has been demonstrated on
  OS 3.27 and 3.28 by quill.
- **Our own kernel: yes.** U-Boot skips signature checks on an unlocked
  unit (U322 `hab.c:881-882`), and reMarkable documents the deploy. A/B fallback
  is the safety net.
- **Our own bootloader: no.** SPL always enforces HAB (U322 `unlock.c:216-226`).
- **The panel is driven by a software TCON in a proprietary library**
  (`libqsgepaper.so`). There is no kernel waveform engine and no `/dev/fb0`.
  We use the library from the device. Replacing it is the thesis's stretch
  research track.
- **Developer mode permanently marks the unit.** It burns an OTP fuse
  (U322 `unlock.c:183-185`), factory-resets the device and shows a warning
  on every boot.
- **Never make our app the boot app.** xochitl unlocks the encrypted
  `/home`; replacing it at boot risks a bootloop. Take over after boot.

## M0: first steps on the device

Do these in order. Nothing here writes to the device except enabling
developer mode itself.

1. Enable developer mode: Settings → General → Paper Tablet → Software →
   Advanced → Developer Mode. **This factory-resets the device and burns
   the OTP mark.** During the reboot, the bootloader waits 30 s for a
   **double-press of the power key** (U322 `unlock.c:32-52`). The source has
   only a console message and a comment "We should display unlocking screen
   here", so the panel may show no prompt. Whether the 3.29 bootloader
   prompts is UNVERIFIED. With no double-press the unlock times out and
   nothing changes: no reset, no fuse.
2. Connect by USB. The root password is under Settings → General → Help →
   About → Copyrights and Licenses. Run `ssh root@10.11.99.1`.
3. Survey the device:
   ```sh
   mkdir -p surveys
   ssh root@10.11.99.1 sh -s < tools/survey.sh > surveys/ferrari-<os-version>.txt
   ```
4. Copy the display engine off the device, for ABI analysis on the host:
   ```sh
   mkdir -p vendor/<os-version>
   scp root@10.11.99.1:/usr/lib/plugins/scenegraph/libqsgepaper.so vendor/<os-version>/
   ```
5. **Prove recovery before anything risky.** Enter recovery mode (see
   `SOFTWARE.md`), run `rm_recover restore` from a Linux host, confirm the
   unit boots stock, then re-enable developer mode.

Commit the survey file. Then follow `nib/README.md`, "Tablet": build, deploy,
record a pen trace, and run `nib-scribble`.
