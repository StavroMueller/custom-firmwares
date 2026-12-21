#include "gfx/canvas.h"

#include <algorithm>

namespace nib {

void Canvas::fill(const Rect& area, Color c) {
    const Rect r = area.intersected(bounds());
    const std::uint32_t v = c.argb();
    for (int y = r.y0; y < r.y1; ++y) std::fill(row(y) + r.x0, row(y) + r.x1, v);
}

void Canvas::copyFrom(const Canvas& src, const Rect& area) {
    const Rect r = area.intersected(bounds()).intersected(src.bounds());
    for (int y = r.y0; y < r.y1; ++y) std::copy(src.row(y) + r.x0, src.row(y) + r.x1, row(y) + r.x0);
}

Surface::Surface(Size size, Color fill)
    : pixels_(static_cast<std::size_t>(size.width) * size.height, fill.argb()),
      canvas_(pixels_.data(), size, static_cast<std::size_t>(size.width) * sizeof(std::uint32_t)) {}

} // namespace nib
