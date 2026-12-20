# reMarkable Paper Pro: hardware

Codename **ferrari** (Paper Pro Move is *chiappa*, Paper Pure is *tatsu*; both
are i.MX93 and out of scope). Facts are from reMarkable's GPL kernel and
U-Boot trees unless marked otherwise. Short names:

- **K329**: `linux-imx-rm` branch `rmpp_6.12.49_v3.29.x`, tarball
  `linux-imx-rel-6.0-y-3.29.1.0-eadc2c7b4701`
- **U322**: `uboot-imx-rm` branch `rmpp_2024.04_v3.22.x`, tarball
  `uboot-imx-rel-5.2-rm-3.22.0.64-36ff401b784`
- **DTS**: K329 `arch/arm64/boot/dts/freescale/ferrari.dtsi`

**UNVERIFIED** means not proven from source or an official page.

## SoC, memory, storage

| Item | Fact | Source |
|---|---|---|
| SoC | NXP i.MX 8M Mini (`compatible = "fsl,imx8mm"`) | DTS:12 |
| CPU | 4× Cortex-A53, 1.8 GHz | DTS `&A53_0..3`; reMarkable spec page |
| RAM | 2 GB LPDDR4 (`PHYS_SDRAM_SIZE 0x80000000`) | U322 `include/configs/ferrari.h` |
| Storage | 64 GB eMMC, 8-bit, usdhc1; boot partitions in use | DTS; U322 `ferrari.h` |
| GPU | none enabled in `ferrari_defconfig` | K329 defconfig |

The exact part number and speed grade are UNVERIFIED.

## Display

| Item | Fact | Source |
|---|---|---|
| Panel | "Canvas Color" (E Ink Gallery 3 based), 11.8", 1620×2160 portrait, 228 dpi in DT (229 on the spec page), bpp 24 | DTS `display-info`:236-241 |
| Front light | Awinic AW99703 LED driver; `/sys/class/backlight/rm_frontlight/brightness` 0–2047 (community source) | DTS; remarkable.guide |
| Temperature | from the rm-hwmon MCU (`/sys/class/hwmon/hwmon8/temp1_input` on one device; the hwmon index is not stable) | single-source, `rmpp-display-notes` |

**How pixels reach the panel.** There is no SoC e-paper controller in the
chain and no `/dev/fb0`:

```
LCDIF ──► Samsung MIPI-DSI (4 lanes, RGB888) ──► "cumulus bridge"          ──► LVDS ──► "cumulus panel"
                                                Lattice CrossLink-NX FPGA              (rails + VCOM only)
                                                I²C 0x22, bitstream
                                                cumulus_bridge.bit via fpga-mgr
```

- DTS:196 `remarkable,cumulus-panel`, :472 `lattice,sysconfig-crosslink-nx`,
  :831 `remarkable,cumulus-bridge @22` with `firmware-name = "cumulus_bridge.bit"`.
- Drivers: `drivers/gpu/drm/bridge/rm-cumulus-bridge.c` and
  `drivers/gpu/drm/panel/panel-rm-cumulus.c`. The panel driver takes its mode
  from the DT (`of_get_drm_display_mode`, :317) and manages power and VCOM.
  Neither driver contains waveform logic.
- `ferrari_defconfig`: `# CONFIG_DRM_FBDEV_EMULATION is not set` (:206),
  `# CONFIG_FB_MXC is not set` (:213), `CONFIG_DRM_REMARKABLE_CUMULUS_BRIDGE=y`,
  `CONFIG_DRM_PANEL_REMARKABLE_CUMULUS=y`.
- The scanout mode is 405×1084 at 54 MHz. It is **not** the pixel grid.
  Each scanned frame is one step of a waveform, generated in userspace (see
  `SOFTWARE.md`, "Display stack"). The packing of the 405×1084 frame is
  **UNVERIFIED**: nobody has published it for ferrari.
- EPD power: GMT G2194 PMIC (`gmt,g2194-regulator` @0x48).

> **Do not write** the panel's VCOM sysfs or the G2194/regulator settings.
> Wrong rail voltages can plausibly damage the panel (UNVERIFIED, but not
> worth testing).

## Pen and touch

One Elan controller on SPI serves both (`elan,elants_spi`, DTS:483). Driver:
K329 `drivers/input/touchscreen/elants_spi.c`.

**Pen: input device `"Elan marker input"`** (:1187)

| Event | Range / meaning | Source line |
|---|---|---|
| `ABS_X` | 0..11180 (axes already swapped to portrait) | :1199-1202, DTS:495-500 |
| `ABS_Y` | 0..15340 | same |
| `ABS_PRESSURE` | 0..4096 | :1205 |
| `ABS_TILT_X`, `ABS_TILT_Y` | −9000..9000 | :1203-1204 |
| `ABS_DISTANCE` | 0..65535, built from two signal-strength bytes, not a calibrated distance | :950, :1206 |
| `BTN_TOOL_PEN` / `BTN_TOOL_RUBBER` | in range, tip / eraser end (inverted) | :941-945 |
| `BTN_TOUCH`, `BTN_STYLUS`, `BTN_STYLUS2` | contact, barrel buttons | :943-944 |

The driver comment at :1215 says "~1700 events per second". Mapping to
pixels, used by KOReader, quill and the qtfb shim: `x_px = X·1620/11180`,
`y_px = Y·2160/15340`.

**Touch: input device `"Elan touch input"`** (:1141): multitouch protocol B,
10 slots, `INPUT_MT_DIRECT`. Axes are `ABS_MT_POSITION_X` 0..2064 and `_Y`
0..2832 (DTS:497-498, swapped). `ABS_MT_TOOL_TYPE` is finger or `MT_TOOL_PALM`.
`ABS_MT_PRESSURE` is declared but never reported.

**Node order.** On stock firmware, community surveys found event0 = power,
event1 = hall, event2 = pen, event3 = touch. Probe order is not guaranteed,
so always open devices **by name** (`EVIOCGNAME`).

## Buttons and sensors

- Power key: `snvs_pwrkey` → `KEY_POWER`. It is the only physical button.
- Hall sensors (gpio-keys, DTS:168-190): `SW_LID` (folio) and
  `SW_PEN_INSERTED` (pen docked).
- Accelerometer: ST LIS2DW12.
- rm-hwmon MCU on UART1: temperature, VSYS, Type Folio keyboard.

## Power, radios, USB

- SoC PMIC: PCA9450A. Charger: MAX77963. Fuel gauge: MAX17261, 2 cells.
- Wi-Fi: NXP IW612 (`iw611` node). Bluetooth: `nxp,88w8987-bt`. Whether stock
  userspace exposes Bluetooth is UNVERIFIED.
- USB-C: FUSB303B (sink). `usbotg1 dr_mode = "otg"`. USB gadget gives
  ethernet at `10.11.99.1`. Host mode is UNVERIFIED.
- Debug console: UART2, `ttymxc1,115200`, U-Boot prompt `rM> `. The location
  of the physical pads is UNVERIFIED. The FCC internal photos (FCC ID
  2AMK2-RM02A) may show them; they have not been looked at yet.
