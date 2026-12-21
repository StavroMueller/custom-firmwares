// Device-independent input events, in screen pixels.
#pragma once

#include "core/clock.h"

#include <variant>

namespace nib {

enum class PenTool { None, Pen, Eraser };

// One complete pen report (one evdev SYN_REPORT).
struct PenSample {
    Micros time = 0;
    float x = 0, y = 0;       // screen pixels
    float pressure = 0;       // 0..1
    float tiltX = 0, tiltY = 0;  // -1..1 of the digitiser's range (units UNVERIFIED; see HARDWARE.md)
    PenTool tool = PenTool::None;  // None = out of range
    bool touching = false;    // tip (or eraser end) on the glass
    bool button = false;      // barrel button
};

enum class TouchPhase { Down, Move, Up };

struct TouchSample {
    Micros time = 0;
    int slot = 0;             // multitouch slot, stable for one contact
    float x = 0, y = 0;       // screen pixels
    TouchPhase phase = TouchPhase::Move;
    bool palm = false;        // firmware palm flag (ABS_MT_TOOL_TYPE == MT_TOOL_PALM)
};

// Keys (EV_KEY) and switches (EV_SW): power button, folio lid, pen docked.
struct KeySample {
    Micros time = 0;
    int code = 0;             // linux/input-event-codes.h value
    bool isSwitch = false;
    int value = 0;            // 1 pressed/closed, 0 released/open, 2 autorepeat
};

using InputEvent = std::variant<PenSample, TouchSample, KeySample>;

} // namespace nib
