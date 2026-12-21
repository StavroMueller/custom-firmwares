#include "ink/compositor.h"

#include <algorithm>
#include <cmath>

namespace nib {
namespace {

std::uint8_t lerp8(std::uint8_t from, std::uint8_t to, std::uint32_t a /* 0..255 */) {
    return static_cast<std::uint8_t>((from * (255 - a) + to * a + 127) / 255);
}

} // namespace

InkCompositor::InkCompositor(Size size, Color paper)
    : size_(size), paper_(paper), page_(size, paper), mask_(static_cast<std::size_t>(size.width) * size.height, 0) {}

void InkCompositor::beginStroke(Color color, float opacity) {
    if (inStroke_) commit();
    strokeColor_ = color;
    strokeAlpha_ = static_cast<std::uint32_t>(std::lround(std::clamp(opacity, 0.0f, 1.0f) * 255));
    strokeBounds_ = {};
    inStroke_ = true;
}

Rect InkCompositor::addSegment(PointF a, float ra, PointF b, float rb) {
    const float maxR = std::max(ra, rb);
    const Rect area = Rect::around(a, maxR).united(Rect::around(b, maxR)).intersected(Rect::fromSize(size_));
    if (area.empty()) return {};

    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len2 = dx * dx + dy * dy;

    for (int y = area.y0; y < area.y1; ++y) {
        const float py = y + 0.5f;
        for (int x = area.x0; x < area.x1; ++x) {
            const float px = x + 0.5f;
            // Nearest point on the segment, and the radius there.
            float t = len2 > 0 ? ((px - a.x) * dx + (py - a.y) * dy) / len2 : 0;
            t = std::clamp(t, 0.0f, 1.0f);
            const float cx = a.x + t * dx - px, cy = a.y + t * dy - py;
            const float r = ra + t * (rb - ra);
            // One-pixel-wide linear ramp at the edge.
            const float coverage = std::clamp(r - std::sqrt(cx * cx + cy * cy) + 0.5f, 0.0f, 1.0f);
            if (coverage <= 0) continue;
            std::uint8_t& m = mask(x, y);
            m = std::max<std::uint8_t>(m, static_cast<std::uint8_t>(coverage * 255 + 0.5f));
        }
    }
    strokeBounds_ = strokeBounds_.united(area);
    return area;
}

void InkCompositor::compose(Canvas& out, const Rect& area) const {
    const Rect r = area.intersected(Rect::fromSize(size_));
    out.copyFrom(page_.canvas(), r);
    blendStroke(out, r);
}

// Blends the live stroke over the page into `out`. `out` may be the page itself:
// each pixel is read before it is written.
void InkCompositor::blendStroke(Canvas& out, const Rect& area) const {
    if (!inStroke_) return;
    const Rect live = area.intersected(strokeBounds_);
    for (int y = live.y0; y < live.y1; ++y) {
        for (int x = live.x0; x < live.x1; ++x) {
            const std::uint32_t m = mask(x, y);
            if (m == 0) continue;
            const std::uint32_t a = (m * strokeAlpha_ + 127) / 255;
            const Color under = page_.canvas().at(x, y);
            out.set(x, y, {lerp8(under.r, strokeColor_.r, a), lerp8(under.g, strokeColor_.g, a),
                           lerp8(under.b, strokeColor_.b, a)});
        }
    }
}

Rect InkCompositor::commit() {
    if (!inStroke_) return {};
    const Rect bounds = strokeBounds_;
    blendStroke(page_.canvas(), bounds);
    for (int y = bounds.y0; y < bounds.y1; ++y)
        std::fill_n(&mask(bounds.x0, y), bounds.width(), std::uint8_t{0});
    inStroke_ = false;
    strokeBounds_ = {};
    return bounds;
}

} // namespace nib
