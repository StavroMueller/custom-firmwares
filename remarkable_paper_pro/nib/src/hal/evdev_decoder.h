// Turns raw evdev events into PenSample / TouchSample / KeySample.
//
// Pure logic, no I/O: the live device reader (evdev_input) and the trace
// replayer feed the same decoder, so replayed traces exercise exactly the
// code that runs on the tablet.
#pragma once

#include "core/clock.h"
#include "core/geometry.h"
#include "hal/input.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nib {

struct RawEvent {
    Micros time = 0;
    std::uint16_t type = 0;
    std::uint16_t code = 0;
    std::int32_t value = 0;
};

enum class DeviceRole : std::uint8_t { Pen = 0, Touch = 1, Keys = 2 };

struct AbsRange {
    std::int32_t min = 0;
    std::int32_t max = 0;
};

// What the decoder needs to know about one input device. Ranges are read
// from the kernel (EVIOCGABS) at open time and stored in traces, never
// hard-coded: HARDWARE.md lists the values seen in reMarkable's driver.
struct DeviceInfo {
    DeviceRole role = DeviceRole::Keys;
    std::string name;
    std::map<std::uint16_t, AbsRange> abs;
};

class EvdevDecoder {
public:
    EvdevDecoder(DeviceInfo info, Size screen);

    // Feed one raw event. Completed samples are appended to `out`.
    void feed(const RawEvent& e, std::vector<InputEvent>& out);

    const DeviceInfo& info() const { return info_; }

private:
    float scale(std::uint16_t code, std::int32_t value, float span) const;
    void reportPen(Micros t, std::vector<InputEvent>& out);
    void reportTouch(Micros t, std::vector<InputEvent>& out);

    DeviceInfo info_;
    Size screen_;
    bool dropping_ = false;  // after SYN_DROPPED, ignore until the next SYN_REPORT

    struct PenState {
        std::int32_t x = 0, y = 0, pressure = 0, tiltX = 0, tiltY = 0;
        bool pen = false, rubber = false, touching = false, button = false;
    } pen_;

    struct Slot {
        std::int32_t trackingId = -1;
        std::int32_t x = 0, y = 0;
        bool palm = false;
        bool wasActive = false;
        bool changed = false;
    };
    static constexpr int kSlots = 16;
    std::array<Slot, kSlots> slots_{};
    int currentSlot_ = 0;
};

} // namespace nib
