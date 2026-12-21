# Architecture and plan

Working name: **nib**. It is a replacement UI and OS layer for the Paper
Pro, running on reMarkable's kernel in developer mode, that reimplements
Supernote's feature set (`FEATURES.md`). Platform facts are in
`HARDWARE.md` and `SOFTWARE.md`.

## Research questions (thesis framing)

1. **Latency.** Can a third-party stack match the stock app's pen-to-ink
   latency on a colour E Ink panel driven by a software TCON? reMarkable
   claims 12 ms; nobody has measured third-party code.
2. **Proprietary surface.** What is the smallest closed component we must
   depend on? Today that is `libqsgepaper.so`. Can our own SWTCON remove it?
3. **Feature portability.** How much of a mature e-ink note OS carries over
   to different hardware, and what does colour, tilt and a front light add?

## Constraints

- **Stock signed kernel and rootfs**, developer mode. Everything we ship
  lives under `/home`, because OTA updates replace the rootfs.
- **xochitl boots first.** It unlocks the encrypted `/home`. We take over
  after boot, never by editing its unit (`SOFTWARE.md`, brick-risk table).
- **The proprietary `libqsgepaper.so` is used from the device, never
  committed.** We pin its ABI per OS version and refuse to run on a version
  we haven't checked.
- **Clean room for Supernote.** We work from public behaviour only, with our
  own art and names.

## Layers

```
apps/      notes · reader · files · todo · search · settings
ui/        e-ink widget toolkit: layout, gestures, refresh policy
ink/       stroke capture, smoothing, pen models, rasteriser
model/     documents, pages, layers, strokes, metadata, undo; storage
hal/
  display/ Display interface      backends: epfb (device), sdl (desktop), swtcon (research)
  input/   InputSource interface  backends: evdev (device), sdl (desktop), replay (tests)
  power/   wake lock, suspend, front light, battery, hall sensors
```

Dependencies point down only. Nothing above `hal/` knows which device it
runs on, so the whole stack runs and is tested on a desktop.

### Interfaces that matter

```cpp
// nib/src/hal/display.h: the one seam between us and the panel.
enum class Refresh { Pen, Mono, Animation, UI, Content, Full };

class Display {
public:
    virtual ~Display() = default;
    virtual Size size() const = 0;                       // 1620x2160 on ferrari
    virtual Canvas& canvas() = 0;                        // RGB32 pixels we draw into
    virtual void present(const Rect&, Refresh) = 0;      // non-blocking
    virtual void pump() {}                               // backend housekeeping (Qt or window events)
};

// nib/src/hal/input.h: normalised, in screen pixels, monotonic microseconds.
struct PenSample { Micros time; float x, y, pressure, tiltX, tiltY; PenTool tool; bool touching, button; };
```

A wait-for-idle call (for screenshots and sleep) is left out until the
device shows how to get one safely; `EPFramebufferSwtcon::sync()` exists but
is a member of a subclass, so calling it needs care.

`Refresh` names what the update is for, not a waveform number. Each
backend maps it to the device's modes, so the 3.28-style ABI churn stays
inside `nib/src/hal/epfb_display.cpp`.

### The ink path (the latency-critical loop)

```
evdev pen (~1700 ev/s) → poll loop → stroke builder → rasterise segment into canvas
                                                       → present(segmentRect, Pen)  [mono, fast]
on pen-up / idle 300 ms → re-render the stroke's bounds → present(bounds, Content)  [colour, anti-aliased]
```

- One thread: `poll()` on the input devices, with the timeout set by the
  next flush deadline (capped at 5 ms so the engine's Qt events get
  processed). A separate input thread is a later decision, made only if
  measurements show the loop is the bottleneck.
- Flushes are batched by time (about 8 ms, as quill does), not per event.
  Disjoint rects in one `present` cost the same as one (single-source
  measurement).
- Fast modes drop colour, so coloured ink shows black first and colours in
  on the Content pass. This matches what reviews report of the stock app.
- Instrumentation: every flush logs input timestamp → `present` return.
  First-pixel latency is measured with a 240 fps camera, because software
  timestamps can't see the panel.

### Model and storage

- **Vector-first.** A stroke stores points (x, y, pressure, tilt, t), pen id
  and colour. Bitmaps are caches. This makes lasso transforms, PDF vector
  export and HWR input lossless.
- **Storage.** One directory per document: `doc.sqlite` (pages, layers,
  strokes as packed blobs, headings, keywords, stars, links, undo journal)
  plus an assets folder. SQLite gives atomic saves (power loss mid-write
  must not corrupt a note) and FTS for global search.
- **Undo.** A command log per page, capped at 20 steps like Supernote.

### Refresh policy (ui/)

Every dirty region carries a content class: ink, UI chrome, image, or
page turn. A single policy object maps that class to a `Refresh` and decides
when to escalate to `Full` to clear ghosting (count- and area-based, tunable
per waveform). Keeping this in one place makes the policy measurable, which
is a thesis result in its own right.

## Technology choices

| Choice | Pick | Why |
|---|---|---|
| Language | C++20 | `libqsgepaper` has a C++/Qt ABI, so no FFI shim; the official SDK is a C++ toolchain. Rust would need a C++ bridge just for the display |
| Build | CMake; official ferrari SDK for device; system compiler for desktop | |
| Qt | QtCore only (the engine needs a `QCoreApplication`); no QML or Widgets | our UI is drawn by us, so we control every refresh |
| 2D raster | own scanline rasteriser for strokes; FreeType + HarfBuzz for text | stroke rendering is on the hot path; text isn't |
| Desktop backend | SDL2 | runs the full stack and replays recorded pen traces |
| PDF/EPUB | MuPDF (AGPL-3.0) **or** PDFium (BSD) | MuPDF covers PDF, EPUB, CBZ, XPS and FB2 in one library but makes the project AGPL; decide before M6 |
| HWR | open on-device online-HWR model under ONNX Runtime, to evaluate | MyScript is commercial |
| Tests | doctest; recorded evdev traces replayed through the real ink path | deterministic, runs in CI |
| Data flow in tests | `InkSession` takes time from samples, never the clock | replays are bit-identical |

## Milestones

Each milestone ends with something running and measured. Nothing touches
the rootfs, `/boot` or the boot partitions until M8.

| # | Goal | Done when |
|---|---|---|
| **M0** | **Bring-up and safety.** Enable developer mode (permanent OTP mark, see `SOFTWARE.md`). SSH in, run `tools/survey.sh` (read-only), copy the survey and `libqsgepaper.so` off the device, then **prove recovery**: enter recovery mode and run `rm_recover restore` once on the spare unit, then re-enable developer mode | we have a survey for our OS version and have recovered the unit once by hand |
| M1 | **Skeleton.** CMake, HAL interfaces, SDL backend, evdev backend, trace recorder/replayer | a pen trace recorded on the device replays as strokes on the desktop. *Code done in `nib/`; waiting on a real recording* |
| M2 | **Hello ink.** epfb backend and takeover script; pen strokes with Pen-mode flushes and a Content re-render | ink on the panel; latency numbers in `notes/latency.md`. *Code done (`nib-scribble`); untested on hardware* |
| M3 | Note core: pens, erasers, layers, undo, storage | notes survive a forced power-off mid-write |
| M4 | Shell: toolbar, sidebar, gestures, file manager, templates, pages, lasso, straight line, front light | daily-usable notebook |
| M5 | Organisation: headings, keywords, stars, links, text boxes, to-do, search, export, sleep screen | |
| M6 | Documents: reader, annotations, digest | |
| M7 | Handwriting recognition: model evaluation, recognition notes, lasso→text | accuracy and speed numbers on the A53 |
| M8 | **Low-level research track:** build and boot our own kernel from reMarkable's tree (A/B fallback as the safety net); characterise the cumulus frame format and `.eink` tables toward our own SWTCON backend | research question 2 answered either way |

## Suggestions on scope

- **Make M2 the thesis's centre of gravity.** Pen latency on a
  software-TCON colour panel is a novel measurement. Supernote features show
  breadth; the latency work shows depth.
- **Treat the own-SWTCON path as a stretch goal.** It is the most "low
  level" piece and the most likely to stall, because the FPGA frame format
  is unpublished. Panel-damage risk means reading and analysing come long
  before driving anything.
- **Leave out cloud, mail and app stores.** They are product work, not
  systems research.
