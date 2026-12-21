#include "hal/headless_display.h"
#include "ink/compositor.h"
#include "ink/ink_session.h"
#include "ink/pen.h"

#include <doctest/doctest.h>

#include <cmath>

using namespace nib;

namespace {

constexpr float kPxPerMm = 228 / 25.4f;

PenSample penAt(Micros t, float x, float y, bool touching, float pressure = 0.5f) {
    PenSample s;
    s.time = t;
    s.x = x;
    s.y = y;
    s.pressure = pressure;
    s.tool = PenTool::Pen;
    s.touching = touching;
    return s;
}

int brightness(Color c) { return (c.r + c.g + c.b) / 3; }

} // namespace

TEST_CASE("pen models") {
    SUBCASE("fineliner ignores pressure") {
        const PenStyle s{PenKind::Fineliner, 0.5f, Color::black()};
        CHECK(brushFor(s, 0.1f, 0, kPxPerMm).radiusPx == brushFor(s, 1.0f, 0, kPxPerMm).radiusPx);
    }
    SUBCASE("ballpoint widens with pressure and never vanishes") {
        const PenStyle s{PenKind::Ballpoint, 0.5f, Color::black()};
        float prev = 0;
        for (float p = 0; p <= 1.0f; p += 0.1f) {
            const float r = brushFor(s, p, 0, kPxPerMm).radiusPx;
            CHECK(r >= prev);
            CHECK(r >= 0.6f);
            prev = r;
        }
    }
    SUBCASE("marker is translucent") {
        CHECK(brushFor({PenKind::Marker, 4, Color::black()}, 1, 0, kPxPerMm).opacity < 1);
    }
    SUBCASE("calligraphy is widest across the 45 degree nib") {
        const PenStyle s{PenKind::Calligraphy, 2.0f, Color::black()};
        const float across = brushFor(s, 1, -0.785398f, kPxPerMm).radiusPx;  // moving perpendicular to the nib
        const float along = brushFor(s, 1, 0.785398f, kPxPerMm).radiusPx;
        CHECK(across > 3 * along);
    }
}

TEST_CASE("a segment covers its centre line and leaves distant paper alone") {
    InkCompositor c({100, 100});
    c.beginStroke(Color::black(), 1);
    const Rect dirty = c.addSegment({10, 50}, 3, {90, 50}, 3);
    CHECK(dirty.contains(50, 50));

    HeadlessDisplay d({100, 100});
    c.compose(d.canvas(), d.canvas().bounds());
    CHECK(d.canvas().at(50, 50) == Color::black());
    CHECK(d.canvas().at(50, 60) == Color::white());
    // Anti-aliased edge: somewhere between paper and ink.
    const int edge = brightness(d.canvas().at(50, 52));
    CHECK(edge < 255);
}

TEST_CASE("a translucent stroke does not darken where it overlaps itself") {
    InkCompositor c({60, 60});
    c.beginStroke(Color::black(), 0.4f);
    c.addSegment({10, 30}, 5, {50, 30}, 5);
    c.addSegment({50, 30}, 5, {10, 30}, 5);  // back over the same pixels
    c.commit();
    const int once = brightness(c.page().at(30, 30));
    CHECK(once == doctest::Approx(153).epsilon(0.02));  // 255 × (1 − 0.4)
}

TEST_CASE("committing burns the stroke into the page") {
    InkCompositor c({40, 40});
    c.beginStroke(Color::black(), 1);
    c.addSegment({20, 20}, 4, {20, 20}, 4);
    CHECK(c.page().at(20, 20) == Color::white());
    const Rect bounds = c.commit();
    CHECK(bounds.contains(20, 20));
    CHECK(c.page().at(20, 20) == Color::black());
    CHECK_FALSE(c.inStroke());
}

TEST_CASE("the ink session batches Pen presents, then settles in Content mode") {
    HeadlessDisplay d({400, 400});
    InkConfig cfg;
    InkSession ink(d, cfg);

    // A 40 ms stroke sampled every millisecond, ticking as a live loop would.
    Micros t = 1'000'000;
    for (int i = 0; i <= 40; ++i, t += 1000) {
        ink.handle(penAt(t, 100 + 5.0f * i, 200, true));
        ink.tick(t);
    }
    ink.handle(penAt(t, 300, 200, false));
    ink.tick(t);

    const auto& p = d.presents();
    REQUIRE_FALSE(p.empty());
    for (const auto& present : p) CHECK(present.mode == Refresh::Pen);
    // One present per 8 ms window, plus the pen-up flush.
    CHECK(p.size() >= 5);
    CHECK(p.size() <= 8);
    for (Micros delay : ink.stats().inputToPresent) CHECK(delay <= cfg.flushInterval);

    // The ink is on the display canvas, not just the page.
    CHECK(brightness(d.canvas().at(200, 200)) < 64);

    // Nothing happens before the settle delay; then one Content pass over the stroke.
    ink.tick(t + cfg.settleDelay - 1);
    CHECK(d.presents().size() == p.size());
    ink.tick(t + cfg.settleDelay);
    REQUIRE(d.presents().back().mode == Refresh::Content);
    CHECK(d.presents().back().area.contains(100, 200));
    CHECK(d.presents().back().area.contains(299, 200));
    CHECK_FALSE(ink.nextDeadline());
}

TEST_CASE("the eraser end paints paper") {
    HeadlessDisplay d({200, 200});
    InkSession ink(d, {});
    ink.handle(penAt(0, 50, 100, true));
    ink.handle(penAt(1000, 150, 100, true));
    ink.handle(penAt(2000, 150, 100, false));
    ink.tick(2000);
    REQUIRE(brightness(d.canvas().at(100, 100)) < 64);

    PenSample e = penAt(10'000, 100, 80, true);
    e.tool = PenTool::Eraser;
    ink.handle(e);
    e.time += 1000;
    e.y = 120;
    ink.handle(e);
    e.touching = false;
    ink.handle(e);
    ink.tick(e.time);
    CHECK(d.canvas().at(100, 100) == Color::white());
}
