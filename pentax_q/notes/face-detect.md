# Face detection

What firmware 1.14 already does, read from the symbol table
(`MAINSO~*.ADR/.OFT/.STR`) and `RESOURCE_A`. Nothing here has been run on
a camera or traced in code yet.

## The stock feature

- The focus method menu has Face Detection, next to Tracking and the AF
  area choices (`cnartFocusMethodFaceDetection`, `cnartFocusMethodTracking`,
  `cnartAfAreaSpot`).
- Face results feed autofocus (`FaceDetectSvc_GetFaceDetectNumForAf`,
  `FaceDetectSvc_SetAfInfo`), exposure (`CAutoExposureService_GetFaceDetect`),
  flash (`CaptureApp_ChangeStrobeModeByFaceDetected`) and the maker note
  (`SetMakerNoteFaceDetectSizeList`, `SetMakerNoteContrastAfInfo`).
- There is no eye detection. The only eye-related names are red-eye flash
  and the fish-eye lens.

## How it works

Zoran's face detection runs as a cascade of classifiers on the chip's
CBC hardware batch engine (`Cbc*`, `FdDetectionBatch`, `FdCbcDoneCallback`),
with a tracker on top (`Fdta*`: face detection and tracking). Still capture
runs its own pass (`StillFdta*`).

| Address | Part | Symbol | Why it matters |
|---|---|---|---|
| `0x80215284` | 2 | `FdCascadesRead` | loads the cascades from `FD_TEMP.BIN` |
| `0x8020d71c` | 2 | `FdDetectionBatch` | queues one detection pass on the hardware |
| `0x802122ec` | 2 | `FdtaBlocksToFaces` | merges hits into faces |
| `0x8021f5f0` | 2 | `FdtaSortFaces` | ranks faces; likely decides which face gets focus |
| `0x8020a05c` | 2 | `FdtaRemoveOldFaces` | how long a lost face is kept |
| `0x80243544` | 2 | `FdtaScalesGenerator` | which face sizes are searched |
| `0x8025b750` | 2 | `uiCascadeNbias` | data: likely the detection threshold per cascade |
| `0x8025b770` | 2 | `iCascadeTiltAngle` | data: head tilt angles searched |
| `0x8025b494`–`0x8025b848` | 2 | `byTrackingCascadeOrder*`, `ui*CascadeBatchOrder*`, `ui*CascadeStartEntry` | data: which cascades run, in what order |
| `0x809ff048` | 4 | `StillFdtaRemoveSmallFaces` | the smallest face still capture accepts |
| `0x809fef10` | 4 | `StillFdtaSortFaces` | ranking at capture |
| `0x80b08b54` | 4 | `uiFaceCutSize` | data: face size cut-off |
| `0x808d4d24` | 4 | `FaceDetectSvc_SetAfInfo` | hands the chosen face to autofocus |

Parts 2 and 4 are compressed in `fwdc601p.bin` (see `../README.md`), so
decoding that compression comes before reading any of this code.

## FD_TEMP.BIN

227,088 bytes in `RESOURCE_A`. The first word is the file length
(`0x37710`), then 1, then 3 (likely three cascades: the names above mention
normal, side-lit and tracking orders), then `0x127ac`, `0xed3d`, `0x64e`
(likely the cascades' sizes or offsets). Format not yet decoded.

## Eye detection: the plan

1. Decode `FD_TEMP.BIN`: the feature type (Haar-like, LBP or Zoran's own),
   window size and stage layout.
2. If the hardware runs any cascade in that format, train an eye cascade
   offline in the same format and run it on the upper half of each face
   rectangle, at the face's scale. That is a small search, so it may fit
   in the frame time the tracker already uses.
3. Hand the eye's rectangle to `FaceDetectSvc_SetAfInfo` in place of the
   face's, so contrast AF measures the eye.

Fallback if the hardware can't run a second cascade: put the AF area at
the eye position estimated from the face rectangle (eyes sit at roughly
40 percent of face height). That only moves the focus box, and gives most
of the gain at portrait distances on a sensor this small.

## Better face behavior: the plan

The data tables above are the cheap knobs: sensitivity (`uiCascadeNbias`),
smallest face (`uiFaceCutSize`, `StillFdtaRemoveSmallFaces`), tilt range
(`iCascadeTiltAngle`) and how long a lost face is kept. Changing a table
value is a data patch, with no new code.
