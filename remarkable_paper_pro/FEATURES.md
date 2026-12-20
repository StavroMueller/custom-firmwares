# Supernote feature set, mapped to the Paper Pro

What Supernote's OS ("Chauvet", Ratta; Manta/Nomad on 3.x, A5 X/A6 X on 2.x)
does, and how we plan to reimplement each piece. It is a clean-room
reimplementation: our own code, art, icons and names. Feature behaviour
comes from public manuals and changelogs; nothing comes from Ratta's
binaries.

Main sources (see `SOURCES.md`):

- **[M3]** the Manta/Nomad user manual V3.28.42
- **[CL3]** the Manta/Nomad changelog, 3.14.27–3.32.46
- **[SDK]** Ratta's plugin SDK docs, the best official description of the
  note data model

**Tiers**:

- **M#**: the milestone in `ARCHITECTURE.md`
- **Later**: after the thesis core
- **Out**: not planned, with the reason given

## What the Paper Pro adds or lacks

| | Supernote | Paper Pro |
|---|---|---|
| Ink | 4 colours (black, dark grey, light grey, white); 16-grey panel | full colour panel. We keep Supernote's 4 inks and add colour as an option |
| Front light | none, deliberately | yes. We add a control |
| Pen | EMR, pressure 0–4096 | Elan, pressure 0–4096, tilt ±90°, eraser end, two barrel buttons |
| Storage | microSD on some models | none |
| Android apps | yes | Out (no Android runtime) |

## Notes (the core of the thesis)

| Feature | Supernote behaviour | Tier | Our notes |
|---|---|---|---|
| Note types | Standard, and Real-Time Recognition (no layers, language fixed at creation) [M3 §4.1–4.2] | M3 / M7 | recognition notes wait for the handwriting-recognition engine |
| Pens | needle-point (no pressure), ink (pressure, 0.3–2.0 mm), marker (fixed width), calligraphy (width depends on direction) [M3 §2.4.1, CL3 3.28.42] | M3 | each pen is a small width/opacity function of (pressure, tilt, direction) |
| Erasers | regular (sized), stroke, region (lasso-erase), erase-layer; pen eraser end; two-finger hold [M3 §2.4.1, §2.2] | M3 | the eraser end comes free from `BTN_TOOL_RUBBER` |
| Lasso | move, resize, rotate (angle readout, 90° tap), flip, copy, cut, paste, copy-to page/note, delete [M3 §4.7–4.12, CL3 3.31.45] | M4 | works on vector strokes, so nothing is lost |
| Lasso conversions | to heading, keyword, calendar event, to-do task, link, sticker, text box, digest [M3] | M5 | text conversions need M7 |
| Layers | background + main + up to 3 more; add, delete, hide, reorder, rename. Headings, links and stars only on main [M3 §4.6] | M3 | |
| Templates | 20+ built-in; custom PNG/JPG/WEBP/BMP or PDF pages from `/MyStyle`; default template; landscape [KB layers-and-templates] | M4 | our own template art |
| Pages | insert, delete, copy/move across notes, thumbnails, scrubber with preview, jump-to-page, back after jump [M3 §4.13] | M4 | |
| Headings | from lasso; 4 styles; listed in the navigation pane; PDF export TOC [M3 §4.7, CL3 3.32.46] | M5 | |
| Keywords | handwritten (recognised) or typed; history; sort; global search [M3 §4.8] | M5 | typed works before M7 |
| Stars | one-stroke five-point star tags the page [M3 §14.4] | M5 | a single-stroke shape classifier, no HWR needed |
| Links | to a page, note, document, image, digest or URL; 3 styles; survive moves [KB inserting-links] | M5 | keyed by file ID, not path |
| Text boxes | font, size, bold/italic, alignment, border; searchable [M3 §4.10] | M5 | needs the Type Folio or an on-screen keyboard |
| Stickers | lasso → named collections [M3 §4.11] | Later | |
| Smart straight line | hold 1 s at stroke end; snaps to H/V, template and other lines [M3 §14.3] | M4 | |
| Undo/redo | last 20 actions per page; sidebar swipe [M3 §2.4.1] | M3 | command pattern on the stroke model |
| Gestures | sidebar swipes (menu, refresh, undo/redo, page scrub), two-finger double-tap hides toolbar, swipe page turns [M3 §2.1] | M4 | |
| Toolbar | docked on any edge or floating; customisable, 20 slots [M3 §2.4.2, CL3 3.31.45] | M4 | |
| Handwriting recognition | 66 languages; background; re-recognise; TXT/DOCX export [KB handwriting-recognition]. The engine is not named; the evidence points to MyScript (JIIX-shaped data) | M7 | **research item**: MyScript is commercial, so we evaluate an open on-device online-HWR model |
| Global search | by file name, keyword, star, recognised handwriting, text box [M3 §14.8] | M5 | SQLite FTS index |

## Documents

| Feature | Supernote behaviour | Tier | Our notes |
|---|---|---|---|
| Formats | PDF, EPUB, CBZ, FB2, XPS, DOC/DOCX, TXT; images [CL2, M3 ch.5,7,8] | M6: PDF, EPUB, CBZ; Later: rest | render with MuPDF (AGPL) or PDFium (BSD); see `ARCHITECTURE.md` |
| Annotation | handwriting on any page; PDF highlight/underline + comment [M3 §5.7–5.8] | M6 | annotations stored beside the document, never written into it |
| Digest | bracket gesture `[ ]` or selection pen; categories; annotations; TXT import/export [M3 ch.6] | M6 | needs PDF text extraction |
| Navigation pane | TOC, keywords, bookmarks, annotations, highlights, stars [M3 §5.6] | M6 | |
| Reader settings | EPUB font/size/spacing/margins; PDF crop, contrast, pinch-zoom [M3 §5.2–5.5] | M6 | |
| Export | PDF with annotations [M3 §5.9] | M6 | |

## Other apps

| Feature | Tier | Notes |
|---|---|---|
| File manager: folders, sort, views, multi-select, Quick Access (8), Recent [M3 §14.1–14.10] | M4 | |
| To-Do: lists, due dates, tasks from lasso that link back to the note [KB the-to-do-app] | M5 | |
| Calendar: month/week/day, handwriting in month/week, events from lasso [M3 ch.16] | Later | local first; Google/Outlook sync is Out for the thesis |
| Note export: PNG, PDF (vector, links, heading TOC), TXT, DOCX [M3 §4.14] | M5 (PDF/PNG), M7 (TXT) | |
| Screenshot to PNG [M3 §2.3] | M4 | |
| Atelier (drawing app: brushes, 5 layers, PSD) [M3 ch.10] | Later | |
| Browse & Access (LAN HTTP file server) [M3 §14.6] | Later | easy win once networking is up |
| Screen mirroring to a browser [M3 §14.7] | Later | |
| InkFlow (tablet as graphics tablet) [M3 ch.11] | Later | USB gadget HID; nice low-level demo |
| Plugins (`.snplg`, React Native) [SDK] | Later | ours would be a C ABI or Lua |
| Cloud sync (Supernote Cloud, Dropbox, GDrive, OneDrive, WebDAV) | Out (WebDAV Later) | services, not systems research |
| Mail, InkHub, App Store / Kindle | Out | no Android runtime; services |

## System UX

| Feature | Tier | Notes |
|---|---|---|
| Sidebar menu: new note, last note/document, recent, Quick Access, apps [KB using-the-new-sidebar] | M4 | |
| Sleep screen: custom image, last page, quotes from Digest [M3 §3.4] | M5 | write the image before suspend |
| Screen lock (6-digit), file lock [M3 ch.18] | Later | |
| Writing postures (8) and handedness; stylus calibration [M3 §3.2] | M4 | |
| Front light | M4 | Paper Pro only |

## `.note` interoperability

Ratta has published no byte-level spec. `jya-dev/supernote-tool`
(supernotelib, **Apache-2.0**) reads the container: `<KEY:VALUE>` metadata
blocks, a footer pointer, per-layer RATTA_RLE bitmaps, and JIIX-style
recognised text. It does **not** decode the vector `TOTALPATH`.
`Walnut356/snlib` partly decodes it but has **no licence**, so we read it for
reference only and copy nothing.

Plan: our own native format (vector-first). **Import** `.note` as layer
bitmaps via supernotelib's documented RLE; vector import is a research item.
**Export** to PDF. Writing `.note` is Later.
