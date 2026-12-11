# Bold Monochrome as a Nikon Z9 Picture Control

The goal: the Pentax Q's Bold Monochrome effect as a custom Picture
Control on a Nikon Z9.

## What can be measured

Pentax's processing for the effect is in the compressed part of the main
program, so its curve can't be read yet. The firmware does ship a 240x180
preview of the effect, `RESOURCE_A/JPEG/HARDMONOCHROME.JPG` (the menu
calls it Bold Monochrome; menu text index 205). Each effect's preview is a
different scene, so there is no before and after pair to fit a curve to.
Measured from the preview alone:

| Measure | Value | Reading |
|---|---|---|
| Color | red, green and blue equal on every pixel | pure gray, no toning |
| Pixels at 8 or below | 25.1 percent | blacks crushed hard |
| Pixels at 247 or above | 23.8 percent | highlights blown hard |
| Median | 48 of 255 | the look sits dark |
| Corners against the center | 96 against 91 | no vignette |
| Edge strength (PIL `FIND_EDGES` mean) | 33.4 | strong local contrast |

Which color filter Pentax mixes with can't be told from a gray picture.

## The recipe

Built in NX Studio's Picture Control panel (Picture Control Utility 2 has
the same controls), as a custom Picture Control:

| Setting | Value |
|---|---|
| Base | Monochrome |
| Filter effects | Off; try Red for darker skies |
| Toning | B&W |
| Sharpening | +4 |
| Mid-range sharpening | +2 |
| Clarity | +4 |
| Contrast | not used; the curve sets contrast |
| Brightness | 0 |

Custom tone curve, input to output on a 0 to 255 scale:

| Input | Output |
|---|---|
| 0 | 0 |
| 36 | 0 |
| 80 | 40 |
| 128 | 128 |
| 176 | 220 |
| 220 | 255 |
| 255 | 255 |

The curve is an estimate from one preview: it clips about the darkest and
brightest seventh of the input, about as hard as the preview. Move the
36 and 220 points toward 0 and 255 to clip less.

## Getting it into the Z9

1. In NX Studio, save the Picture Control to an SD or CFexpress card.
2. On the Z9: photo shooting menu, Manage Picture Control, Load/save,
   Copy to camera, and pick a slot from C-1 to C-9.

Not yet tried on a Z9.
