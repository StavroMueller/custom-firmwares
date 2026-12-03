# Modern features for the X2

What the X2 already does, what a modern camera adds that it lacks, and
which of those this hardware can take. Built from reviews, other makers'
firmware histories, and the X2's own menu strings (all 367 English strings,
NDATA `0x1FC00`). For DNG and focus work already under way, see
`IMPROVEMENTS.md`.

## Already in the X2

Easy to miss, because reviews mostly covered launch-day impressions:

- **Focus.** 1-point, 11-point, spot and face-detection AF (#53–56),
  continuous AF (#57), MF with magnified MF Assist (#63) and MF Position
  Memory (#66).
- **Exposure.** Auto ISO with a slowest speed (#24) and a max ISO (#28),
  exposure bracketing (#218), and histograms with clipping warnings in
  shooting and playback (#119–126).
- **Colour.** Kelvin white balance (#216) and Adobe RGB (#149).
- **Setup.** Three user profiles (#197–205), HDMI out (#188), 2 s and 12 s
  self-timers (#229–230).

## Worth adding

Ranked by value to a stills shooter, against how much the firmware has to
change.

| # | Feature | Why | What the X2 has to build on | Status |
|---|---|---|---|---|
| 1 | **Modern auto ISO** | The slowest speed choices are only 1/30, 1/15 and 1/8 (#25–27), and max ISO stops at 6400 (#29–33). Modern cameras offer 1/60–1/500 and an "Auto" (about 1/(2 × focal length), roughly 1/80 s here) so moving subjects and shaky hands stay sharp. | The menu and the AE code exist | **ready**: `06` (ISO rises from 1/60, or 1/(2f)) and `11b` (floors 1/250, 1/125, 1/60, 1/30; max ISO up to 12500) |
| 2 | **Full-press snap focus** | Ricoh GR style: a full press in one motion fires at a preset distance (e.g. 2.5 m) with no AF delay; a half-press still focuses. The classic street-shooting feature. | Distance↔position conversion (`af_cnv_dist2pos`), MF drive, MF Position Memory | **ready**: `09b`, with a Snap Focus menu row: Off, 1 m, 1.5 m, 2.5 m, 5 m, Inf |
| 3 | **A DNG-only menu** | Hide items that only change JPEGs (film presets, sharpening, saturation, contrast, colour space, JPEG sizes) so the menu is short. This frees menu slots and strings for the new features. | Data-driven menus (no string IDs in code) | **ready**: `08` (33 rows) or `08-alt` (32) |
| 4 | **Back-button focus** | Focus on a button, fire on the shutter: focus once, shoot many. | No AF-ON or Fn button; DELETE/FOCUS (key 0x4B) is the only candidate and its shooting-mode handler isn't found | design sketch (`notes/snap-focus.md`) |
| 5 | **Owner and copyright in the files** | Common sense for any camera: the DNG tag catalogue already declares Artist (`notes/image.md`). | Tag slot exists, nothing fills it | **ready**: `tools/make_dngmeta.py --artist … --copyright …` |
| 6 | **Highlight warning in live view** | Zebras or blinkies before the shot, not just after. | The live histogram exists; an overlay would be new code | later, hard |
| 7 | **Focus peaking** | Fuji added it to the X100 by firmware. It makes MF far easier. | The ISP has an edge generator (APGEN, `0xF0114500`); reusing it for an overlay is unproven | research only |

## Found while mapping the menus

- **A hidden DNG-only mode: ready, `10-dng-only`.** The Compression menu
  offers only JPEG or DNG + JPEG, but Leica built, translated and wired up
  DNG-only (raw mode 1, handled in the capture and both save paths), then
  removed its menu entry. Two data words bring it back as the fourth option.
  Every shot skips the full-size JPEG: roughly 4–8 MB less and about
  0.2–0.4 s less writing per shot (estimate), and more shots per card.

## Not worth it

- **Lossless compressed DNG.** It would cut files by about 40%, but
  Huffman-coding 16 million samples on this ARM9 in software would take
  longer than writing the uncompressed file (`notes/saving.md`).
- **Video.** It needs an encoder pipeline and audio sync; a huge project
  for a stills camera.
- **A built-in EVF, a better screen, UHS-I cards.** These are hardware.

## Simplifying the UI and space

Menu text and fonts live in the NDATA section, not with the code. So
removing languages or menu text **does not free space for new code**; that
comes from `notes/code-space.md` (about 5.4 KB reclaimed plus about 6.5 KB of
dead functions). What simplifying the menu does free is menu slots and
string entries, which is what new features need to appear in the menu
without growing anything.

## Sources

- Reviews: [Steve Huff](https://www.stevehuffphoto.com/?p=60346),
  [TechRadar](https://www.techradar.com/reviews/cameras-and-camcorders/cameras/compact-cameras/leica-x2-1082011/review),
  [T3](https://t3.com/reviews/leica-x2-review),
  [Photography Blog](https://www.photographyblog.com/reviews/leica_x2_review/product_images),
  [Lenstip](https://www.lenstip.com/index.php?art=133%22)
- Snap focus: [Ricoh GR features](https://www.ricoh-imaging.co.jp/english/products/gr/feature/02.html),
  [Ricoh GXR FAQ](https://www.ricoh-imaging.co.jp/english/r_dc/support/faq/bp/docs10/EDXR03021.html?sscl=f_n3fc01)
- Focus peaking by firmware: [Fujifilm X100 firmware](https://fujifilm-x.com/en-us/support/download/firmware/cameras/x100/),
  [PetaPixel](https://petapixel.com/2013/10/19/fuji-delivers-major-firmware-update-x100-adds-faster-af-focus-peaking)
- Auto ISO behaviour on Leica bodies: [L-Camera Forum](https://www.l-camera-forum.com/topic/298290-maximum-auto-iso-vs-maximum-exposure-time),
  [L-Camera Forum](https://www.l-camera-forum.com/topic/138468-auto-iso-settings)
