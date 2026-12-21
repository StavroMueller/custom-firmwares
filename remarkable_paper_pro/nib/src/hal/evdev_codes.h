// The few Linux input constants nib uses, copied from the stable kernel ABI
// (include/uapi/linux/input-event-codes.h, input.h) so the decoder and the
// trace format also build on macOS for desktop development.
#pragma once

#include <cstdint>

namespace nib::ev {

// Event types
inline constexpr std::uint16_t SYN = 0x00, KEY = 0x01, ABS = 0x03, SW = 0x05;

// EV_SYN codes
inline constexpr std::uint16_t SYN_REPORT = 0, SYN_DROPPED = 3;

// EV_ABS codes
inline constexpr std::uint16_t ABS_X = 0x00, ABS_Y = 0x01, ABS_PRESSURE = 0x18, ABS_DISTANCE = 0x19,
                               ABS_TILT_X = 0x1a, ABS_TILT_Y = 0x1b, ABS_MT_SLOT = 0x2f,
                               ABS_MT_TOUCH_MAJOR = 0x30, ABS_MT_POSITION_X = 0x35, ABS_MT_POSITION_Y = 0x36,
                               ABS_MT_TOOL_TYPE = 0x37, ABS_MT_TRACKING_ID = 0x39;
inline constexpr std::uint16_t ABS_CNT = 0x40;

// EV_KEY codes
inline constexpr std::uint16_t KEY_POWER = 116, BTN_TOOL_PEN = 0x140, BTN_TOOL_RUBBER = 0x141,
                               BTN_TOUCH = 0x14a, BTN_STYLUS = 0x14b, BTN_STYLUS2 = 0x14c;

// EV_SW codes
inline constexpr std::uint16_t SW_LID = 0x00, SW_PEN_INSERTED = 0x0f;

// ABS_MT_TOOL_TYPE values
inline constexpr int MT_TOOL_FINGER = 0, MT_TOOL_PALM = 2;

} // namespace nib::ev
