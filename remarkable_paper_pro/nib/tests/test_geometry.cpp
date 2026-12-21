#include "core/geometry.h"

#include <doctest/doctest.h>

using nib::Rect;

TEST_CASE("an empty rect is the identity for union") {
    const Rect r{1, 2, 3, 4};
    CHECK(Rect{}.united(r) == r);
    CHECK(r.united(Rect{}) == r);
    CHECK(Rect{0, 0, 2, 2}.united(Rect{5, 5, 6, 6}) == Rect{0, 0, 6, 6});
}

TEST_CASE("intersection clips, and disjoint rects give an empty rect") {
    CHECK(Rect{0, 0, 10, 10}.intersected(Rect{5, -5, 20, 5}) == Rect{5, 0, 10, 5});
    CHECK(Rect{0, 0, 2, 2}.intersected(Rect{3, 3, 4, 4}).empty());
}

TEST_CASE("Rect::around covers the whole circle") {
    const Rect r = Rect::around({10.5f, 10.5f}, 2.0f);
    CHECK(r.contains(8, 8));
    CHECK(r.contains(12, 12));
}
