#include "ink/pen.h"

#include <algorithm>
#include <cmath>

namespace nib {
namespace {

constexpr float kMinRadiusPx = 0.6f;          // thinner lines vanish on a 228 dpi panel
constexpr float kCalligraphyNib = 0.785398f;  // 45°, nib edge from bottom-left to top-right

} // namespace

Brush brushFor(const PenStyle& style, float pressure, float direction, float pxPerMm) {
    const float p = std::clamp(pressure, 0.0f, 1.0f);
    const float base = style.sizeMm * pxPerMm / 2;
    Brush b{base, 1};

    switch (style.kind) {
    case PenKind::Fineliner:
    case PenKind::Eraser:
        break;
    case PenKind::Ballpoint:
        // Soft knee: light touches still leave a visible line.
        b.radiusPx = base * (0.3f + 0.7f * std::pow(p, 0.6f));
        break;
    case PenKind::Marker:
        b.opacity = 0.4f;
        break;
    case PenKind::Calligraphy: {
        // Widest when moving across the nib, thinnest along it.
        const float across = std::abs(std::sin(direction - kCalligraphyNib));
        b.radiusPx = base * (0.15f + 0.85f * across) * (0.6f + 0.4f * p);
        break;
    }
    }
    b.radiusPx = std::max(b.radiusPx, kMinRadiusPx);
    return b;
}

} // namespace nib
