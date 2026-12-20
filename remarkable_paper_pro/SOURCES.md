# Sources

All of these were read for this project in December 2026. "Read" means the
source code or page was opened, not taken from a search summary. Licences
are noted where we might reuse code.

## reMarkable (official)

| Source | What we used | Licence |
|---|---|---|
| https://github.com/reMarkable/linux-imx-rm branch `rmpp_6.12.49_v3.29.x` (LFS tarball `linux-imx-rel-6.0-y-3.29.1.0-eadc2c7b4701.tar.gz`, via `media.githubusercontent.com/media/reMarkable/linux-imx-rm/<branch>/<file>`) | `ferrari.dtsi`, `ferrari_defconfig`, `elants_spi.c`, cumulus bridge/panel drivers, README (custom-kernel deploy) | GPL-2.0 |
| https://github.com/reMarkable/linux-imx-rm branch `rmpp_6.1.55_v3.18.x` | cross-check of the above | GPL-2.0 |
| https://github.com/reMarkable/uboot-imx-rm branches `rmpp_2024.04_v3.22.x` and `rmpp_2023.04_v3.18.x` | boot chain, unlock, OTP fuse, A/B fallback, verity bootargs | GPL-2.0 |
| ferrari SDK 3.29.1.0, `storage.googleapis.com/remarkable-codex-toolchain/3.29.1.0/remarkable-production-image-6.0.112-ferrari-public-x86_64-toolchain.sh` | `os-release`, Qt version, `libqsgepaper.so` strings | mixed; `libqsgepaper.so` is not redistributable |
| https://github.com/reMarkable/epaper-qpa (branch `new_devices`) | QPA plugin: no-op `flush()`, `display-info` lookup | see repo |
| https://developer.remarkable.com/documentation/developer-mode | what developer mode disables; factory reset; boot warning; SSH password location; read-only `/` | — |
| https://developer.remarkable.com/documentation/recovery-mode, `/recovery-for-linux-host` | recovery button sequence, VID:PID, `rm_recover` | — |
| https://developer.remarkable.com/documentation/xochitl, `/software-stack`, `/qt_epaper`, `/sdk`, `/links` | xochitl unlocks `/home`; Qt Quick only; code names; SDK list | — |
| https://remarkable.com/products/remarkable-paper/pro/details/features | CPU clock, RAM, storage, display size | — |

## Community (Paper Pro)

Single-author repos are flagged in the docs wherever we rely on them.

| Source | What we used | Licence |
|---|---|---|
| https://github.com/MaximeRivest/quill @39262ee, PR #5 | takeover procedure; EPFramebuffer capture; scribble loop; 3.28 ABI change | MIT |
| https://github.com/asivery/epfb-re @8f0d70d | `EPFramebuffer` API, `EPScreenMode` values | GPL-3.0 |
| https://github.com/MaximeRivest/rmpp-display-notes @2e15074 | display-stack notes, `.eink` format, swap timings (single-source) | see repo |
| https://github.com/asivery/rm-appload @df974a6 (qtfb, shim) | qtfb protocol, refresh enums, input limits | see repo |
| https://github.com/asivery/xovi, https://github.com/asivery/rm-xovi-extensions | LD_PRELOAD hooking; framebuffer-spy; bootloop warning | see repo |
| https://github.com/koreader/koreader `frontend/device/remarkable/device.lua` | pen and touch mapping; needs qtfb | AGPL-3.0 |
| https://github.com/exp78/rmweb @15398f6 `docs/device-profile.md` | on-device survey: device nodes, no fb, DRM connector | see repo |
| https://github.com/Eeems-Org/remarkable.guide issue #74; https://remarkable.guide/devel/device/display.html | partition sizes; front-light sysfs | — |
| https://github.com/Jayy001/codexctl | third-party install/restore; writes the bootloader across 3.20/3.22 (we don't use it for that) | see repo |
| https://github.com/vellum-dev/vellum | package manager for the Paper Pro family; read-only rootfs and `/etc` overlay | see repo |
| https://github.com/gitman-101111/chiappa @ac16a06 `docs/eink.md` | Paper Pro **Move** e-ink notes (different SoC; context only) | see repo |
| https://github.com/ddvk/remarkable2-framebuffer, https://github.com/canselcik/libremarkable | rM1/rM2 comparisons | see repos |

## Supernote

| Source | What we used | Licence |
|---|---|---|
| https://ib.supernote.com/x2/X2_V3.28.42_EN.pdf (Manta/Nomad manual) **[M3]** | feature behaviour, section numbers cited in `FEATURES.md` | © Ratta |
| https://ib.supernote.com/x/X_V2.23.36_EN.pdf (A5 X/A6 X manual) **[M2]** | | © Ratta |
| https://support.supernote.com/en_US/changelog-for-manta-and-nomad **[CL3]**, `/changelog-for-a5-x-and-a6-x` **[CL2]**, `/changelog-for-the-beta-versions-of-manta-and-nomad` | per-version feature additions | © Ratta |
| `support.supernote.com/en_US/Tools-Features/<slug>` and `/Whats-New/<slug>` **[KB]** | individual features | © Ratta |
| https://docs.supernote.com (plugin SDK, `llms.txt`) **[SDK]** | note data model: element types, stroke fields, layers, links | © Ratta |
| https://github.com/jya-dev/supernote-tool (supernotelib) @c1019f1c | `.note` container and RATTA_RLE | **Apache-2.0** |
| https://github.com/Walnut356/snlib | TOTALPATH vector layout (Nomad, partial) | **none: reference only, copy nothing** |
| https://github.com/philips/supernote-typescript | alternative parser | Apache-2.0 |
| https://supernote.com/blogs/supernote-blog/why-supernote-deliberately-has-no-front-light | no front light | © Ratta |
