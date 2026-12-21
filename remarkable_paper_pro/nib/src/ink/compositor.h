// Page pixels plus the stroke being drawn.
//
// The live stroke is kept as an 8-bit coverage mask, combined with max(),
// and composited over the page only when shown. That gives each stroke one
// uniform opacity (a translucent marker doesn't darken where it overlaps
// itself), and committing a stroke is a single composite into the page.
#pragma once

#include "gfx/canvas.h"
#include "ink/pen.h"

#include <cstdint>
#include <vector>

namespace nib {

class InkCompositor {
public:
    explicit InkCompositor(Size size, Color paper = Color::white());

    Canvas& page() { return page_.canvas(); }
    Color paper() const { return paper_; }

    void beginStroke(Color color, float opacity);
    // Adds a tapered capsule from a (radius ra) to b (radius rb), anti-aliased.
    // Returns the pixels it may have changed.
    Rect addSegment(PointF a, float ra, PointF b, float rb);
    bool inStroke() const { return inStroke_; }

    // Writes page + live stroke for `area` into `out` (same size as the page).
    void compose(Canvas& out, const Rect& area) const;
    // Burns the live stroke into the page. Returns its bounds.
    Rect commit();

private:
    void blendStroke(Canvas& out, const Rect& area) const;
    std::uint8_t& mask(int x, int y) { return mask_[static_cast<std::size_t>(y) * size_.width + x]; }
    std::uint8_t mask(int x, int y) const { return mask_[static_cast<std::size_t>(y) * size_.width + x]; }

    Size size_;
    Color paper_;
    Surface page_;
    std::vector<std::uint8_t> mask_;
    Rect strokeBounds_;
    Color strokeColor_;
    std::uint32_t strokeAlpha_ = 255;  // opacity × 255
    bool inStroke_ = false;
};

} // namespace nib
