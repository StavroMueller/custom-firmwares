#include "hal/evdev_codes.h"
#include "hal/evdev_decoder.h"

#include <doctest/doctest.h>

namespace ev = nib::ev;
using nib::DeviceInfo;
using nib::DeviceRole;
using nib::EvdevDecoder;
using nib::InputEvent;
using nib::PenSample;
using nib::PenTool;
using nib::RawEvent;
using nib::TouchPhase;
using nib::TouchSample;

namespace {

constexpr nib::Size kScreen{1620, 2160};

// Axis ranges reMarkable's driver reports (elants_spi.c:1199-1206, DTS:495-498).
DeviceInfo ferrariPen() {
    return {DeviceRole::Pen,
            "Elan marker input",
            {{ev::ABS_X, {0, 11180}},
             {ev::ABS_Y, {0, 15340}},
             {ev::ABS_PRESSURE, {0, 4096}},
             {ev::ABS_TILT_X, {-9000, 9000}},
             {ev::ABS_TILT_Y, {-9000, 9000}}}};
}

DeviceInfo ferrariTouch() {
    return {DeviceRole::Touch,
            "Elan touch input",
            {{ev::ABS_MT_POSITION_X, {0, 2064}}, {ev::ABS_MT_POSITION_Y, {0, 2832}}}};
}

std::vector<InputEvent> feed(EvdevDecoder& d, std::initializer_list<RawEvent> events) {
    std::vector<InputEvent> out;
    for (const RawEvent& e : events) d.feed(e, out);
    return out;
}

RawEvent abs(std::uint16_t code, int value) { return {1000, ev::ABS, code, value}; }
RawEvent key(std::uint16_t code, int value) { return {1000, ev::KEY, code, value}; }
RawEvent syn() { return {1000, ev::SYN, ev::SYN_REPORT, 0}; }

} // namespace

TEST_CASE("pen coordinates map linearly onto the portrait panel") {
    EvdevDecoder d(ferrariPen(), kScreen);
    auto out = feed(d, {key(ev::BTN_TOOL_PEN, 1), key(ev::BTN_TOUCH, 1), abs(ev::ABS_X, 11180), abs(ev::ABS_Y, 7670),
                        abs(ev::ABS_PRESSURE, 4096), abs(ev::ABS_TILT_X, 0), abs(ev::ABS_TILT_Y, 9000), syn()});
    REQUIRE(out.size() == 1);
    const auto& s = std::get<PenSample>(out[0]);
    CHECK(s.x == doctest::Approx(1620));
    CHECK(s.y == doctest::Approx(1080));
    CHECK(s.pressure == doctest::Approx(1));
    CHECK(s.tiltX == doctest::Approx(0));
    CHECK(s.tiltY == doctest::Approx(1));
    CHECK(s.tool == PenTool::Pen);
    CHECK(s.touching);
    CHECK(s.time == 1000);
}

TEST_CASE("the inverted pen reports the eraser tool") {
    EvdevDecoder d(ferrariPen(), kScreen);
    auto out = feed(d, {key(ev::BTN_TOOL_RUBBER, 1), key(ev::BTN_TOUCH, 1), syn()});
    REQUIRE(out.size() == 1);
    CHECK(std::get<PenSample>(out[0]).tool == PenTool::Eraser);
}

TEST_CASE("contact without a tool in range is not touching") {
    EvdevDecoder d(ferrariPen(), kScreen);
    auto out = feed(d, {key(ev::BTN_TOUCH, 1), syn()});
    REQUIRE(out.size() == 1);
    CHECK_FALSE(std::get<PenSample>(out[0]).touching);
}

TEST_CASE("events after SYN_DROPPED are discarded until the next report") {
    EvdevDecoder d(ferrariPen(), kScreen);
    auto out = feed(d, {key(ev::BTN_TOOL_PEN, 1), {1000, ev::SYN, ev::SYN_DROPPED, 0}, abs(ev::ABS_X, 500), syn(),
                        abs(ev::ABS_X, 11180), syn()});
    REQUIRE(out.size() == 1);
    CHECK(std::get<PenSample>(out[0]).x == doctest::Approx(1620));
}

TEST_CASE("multitouch slots produce down, move and up") {
    EvdevDecoder d(ferrariTouch(), kScreen);
    auto down = feed(d, {abs(ev::ABS_MT_SLOT, 1), abs(ev::ABS_MT_TRACKING_ID, 7), abs(ev::ABS_MT_POSITION_X, 1032),
                         abs(ev::ABS_MT_POSITION_Y, 2832), syn()});
    REQUIRE(down.size() == 1);
    const auto& t = std::get<TouchSample>(down[0]);
    CHECK(t.slot == 1);
    CHECK(t.phase == TouchPhase::Down);
    CHECK(t.x == doctest::Approx(810));
    CHECK(t.y == doctest::Approx(2160));

    auto move = feed(d, {abs(ev::ABS_MT_POSITION_X, 0), syn()});
    REQUIRE(move.size() == 1);
    CHECK(std::get<TouchSample>(move[0]).phase == TouchPhase::Move);

    auto up = feed(d, {abs(ev::ABS_MT_TRACKING_ID, -1), syn()});
    REQUIRE(up.size() == 1);
    CHECK(std::get<TouchSample>(up[0]).phase == TouchPhase::Up);

    CHECK(feed(d, {syn()}).empty());
}

TEST_CASE("palm contacts are flagged") {
    EvdevDecoder d(ferrariTouch(), kScreen);
    auto out = feed(d, {abs(ev::ABS_MT_SLOT, 0), abs(ev::ABS_MT_TRACKING_ID, 1),
                        abs(ev::ABS_MT_TOOL_TYPE, ev::MT_TOOL_PALM), syn()});
    REQUIRE(out.size() == 1);
    CHECK(std::get<TouchSample>(out[0]).palm);
}

TEST_CASE("key devices pass keys and switches straight through") {
    EvdevDecoder d({DeviceRole::Keys, "snvs-powerkey", {}}, kScreen);
    auto out = feed(d, {key(ev::KEY_POWER, 1), {1000, ev::SW, ev::SW_LID, 1}});
    REQUIRE(out.size() == 2);
    CHECK(std::get<nib::KeySample>(out[0]).code == ev::KEY_POWER);
    CHECK(std::get<nib::KeySample>(out[1]).isSwitch);
}
