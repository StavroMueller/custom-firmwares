// Integer screen geometry. Rects are half-open: [x0, x1) × [y0, y1).
#pragma once

#include <algorithm>
#include <cmath>

namespace nib {

struct Size {
    int width = 0;
    int height = 0;
    friend bool operator==(Size, Size) = default;
};

struct PointF {
    float x = 0;
    float y = 0;
};

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;

    static Rect fromSize(Size s) { return {0, 0, s.width, s.height}; }

    // Smallest integer rect covering a circle; used for brush stamps.
    static Rect around(PointF p, float radius) {
        return {static_cast<int>(std::floor(p.x - radius)), static_cast<int>(std::floor(p.y - radius)),
                static_cast<int>(std::ceil(p.x + radius)) + 1, static_cast<int>(std::ceil(p.y + radius)) + 1};
    }

    int width() const { return x1 - x0; }
    int height() const { return y1 - y0; }
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    bool contains(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }

    // Union; an empty rect is the identity.
    Rect united(const Rect& o) const {
        if (empty()) return o;
        if (o.empty()) return *this;
        return {std::min(x0, o.x0), std::min(y0, o.y0), std::max(x1, o.x1), std::max(y1, o.y1)};
    }

    Rect intersected(const Rect& o) const {
        Rect r{std::max(x0, o.x0), std::max(y0, o.y0), std::min(x1, o.x1), std::min(y1, o.y1)};
        return r.empty() ? Rect{} : r;
    }

    Rect inflated(int by) const { return empty() ? *this : Rect{x0 - by, y0 - by, x1 + by, y1 + by}; }

    friend bool operator==(const Rect&, const Rect&) = default;
};

} // namespace nib
