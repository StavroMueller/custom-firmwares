// Pen models: how a pen turns (pressure, tilt, direction) into a stroke
// width and opacity. The four kinds cover the behaviours Supernote ships
// (FEATURES.md, "Pens"). Curves and constants are our own and meant to be
// tuned on the device.
#pragma once

#include "gfx/canvas.h"

namespace nib {

enum class PenKind {
    Fineliner,    // constant width, ignores pressure
    Ballpoint,    // width follows pressure
    Marker,       // wide, translucent, flat
    Calligraphy,  // width follows stroke direction against a fixed nib angle
    Eraser,       // paints paper colour
};

struct PenStyle {
    PenKind kind = PenKind::Ballpoint;
    float sizeMm = 0.5f;  // nominal tip width
    Color color = Color::black();
};

struct Brush {
    float radiusPx = 1;
    float opacity = 1;  // 0..1, applied once per stroke (no darkening where a stroke overlaps itself)
};

// `direction` is the stroke direction in radians (atan2 of the last segment),
// used only by Calligraphy.
Brush brushFor(const PenStyle& style, float pressure, float direction, float pxPerMm);

} // namespace nib
