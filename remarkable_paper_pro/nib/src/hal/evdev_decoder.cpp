#include "hal/evdev_decoder.h"

#include "hal/evdev_codes.h"

#include <algorithm>
#include <utility>

namespace nib {

EvdevDecoder::EvdevDecoder(DeviceInfo info, Size screen) : info_(std::move(info)), screen_(screen) {}

// Linear map from the axis range to [0, span]. KOReader and quill map the
// Paper Pro's pen this way, with no flips: the driver already rotates the
// axes to portrait (elants_spi.c swap-axes; HARDWARE.md).
float EvdevDecoder::scale(std::uint16_t code, std::int32_t value, float span) const {
    const auto it = info_.abs.find(code);
    if (it == info_.abs.end() || it->second.max <= it->second.min) return 0;
    const float t = float(value - it->second.min) / float(it->second.max - it->second.min);
    return std::clamp(t, 0.0f, 1.0f) * span;
}

void EvdevDecoder::feed(const RawEvent& e, std::vector<InputEvent>& out) {
    if (e.type == ev::SYN) {
        if (e.code == ev::SYN_DROPPED) {
            dropping_ = true;
        } else if (e.code == ev::SYN_REPORT) {
            if (dropping_) {
                dropping_ = false;  // state is stale but the next report resynchronises it
                return;
            }
            if (info_.role == DeviceRole::Pen) reportPen(e.time, out);
            if (info_.role == DeviceRole::Touch) reportTouch(e.time, out);
        }
        return;
    }
    if (dropping_) return;

    if (e.type == ev::KEY || e.type == ev::SW) {
        if (info_.role == DeviceRole::Pen && e.type == ev::KEY) {
            switch (e.code) {
            case ev::BTN_TOOL_PEN: pen_.pen = e.value != 0; return;
            case ev::BTN_TOOL_RUBBER: pen_.rubber = e.value != 0; return;
            case ev::BTN_TOUCH: pen_.touching = e.value != 0; return;
            case ev::BTN_STYLUS: pen_.button = e.value != 0; return;
            default: return;
            }
        }
        if (info_.role == DeviceRole::Keys)
            out.push_back(KeySample{e.time, e.code, e.type == ev::SW, e.value});
        return;
    }

    if (e.type != ev::ABS) return;

    if (info_.role == DeviceRole::Pen) {
        switch (e.code) {
        case ev::ABS_X: pen_.x = e.value; break;
        case ev::ABS_Y: pen_.y = e.value; break;
        case ev::ABS_PRESSURE: pen_.pressure = e.value; break;
        case ev::ABS_TILT_X: pen_.tiltX = e.value; break;
        case ev::ABS_TILT_Y: pen_.tiltY = e.value; break;
        default: break;
        }
    } else if (info_.role == DeviceRole::Touch) {
        if (e.code == ev::ABS_MT_SLOT) {
            currentSlot_ = (e.value >= 0 && e.value < kSlots) ? e.value : -1;
            return;
        }
        if (currentSlot_ < 0) return;  // slot beyond what we track
        Slot& s = slots_[currentSlot_];
        switch (e.code) {
        case ev::ABS_MT_TRACKING_ID: s.trackingId = e.value; break;
        case ev::ABS_MT_POSITION_X: s.x = e.value; break;
        case ev::ABS_MT_POSITION_Y: s.y = e.value; break;
        case ev::ABS_MT_TOOL_TYPE: s.palm = e.value == ev::MT_TOOL_PALM; break;
        default: return;
        }
        s.changed = true;
    }
}

void EvdevDecoder::reportPen(Micros t, std::vector<InputEvent>& out) {
    PenSample s;
    s.time = t;
    s.x = scale(ev::ABS_X, pen_.x, float(screen_.width));
    s.y = scale(ev::ABS_Y, pen_.y, float(screen_.height));
    s.pressure = scale(ev::ABS_PRESSURE, pen_.pressure, 1.0f);
    // Tilt maps min..max to -1..1.
    s.tiltX = scale(ev::ABS_TILT_X, pen_.tiltX, 2.0f) - 1.0f;
    s.tiltY = scale(ev::ABS_TILT_Y, pen_.tiltY, 2.0f) - 1.0f;
    s.tool = pen_.rubber ? PenTool::Eraser : pen_.pen ? PenTool::Pen : PenTool::None;
    s.touching = pen_.touching && s.tool != PenTool::None;
    s.button = pen_.button;
    out.push_back(s);
}

void EvdevDecoder::reportTouch(Micros t, std::vector<InputEvent>& out) {
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = slots_[i];
        if (!s.changed) continue;
        s.changed = false;
        const bool active = s.trackingId >= 0;
        if (!active && !s.wasActive) continue;
        const TouchPhase phase = !active ? TouchPhase::Up : !s.wasActive ? TouchPhase::Down : TouchPhase::Move;
        s.wasActive = active;
        out.push_back(TouchSample{t, i, scale(ev::ABS_MT_POSITION_X, s.x, float(screen_.width)),
                                  scale(ev::ABS_MT_POSITION_Y, s.y, float(screen_.height)), phase, s.palm});
    }
}

} // namespace nib
