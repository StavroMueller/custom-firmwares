#include "ink/ink_session.h"

#include <cmath>

namespace nib {

InkSession::InkSession(Display& display, InkConfig config)
    : display_(display), config_(config), compositor_(display.size()), pxPerMm_(config.dpi / 25.4f) {}

void InkSession::handle(const PenSample& s) {
    ++stats_.samples;
    const bool down = s.touching && s.tool != PenTool::None;

    if (!down) {
        if (drawing_) {
            drawing_ = false;
            unsettled_ = unsettled_.united(compositor_.commit());
            penUpAt_ = s.time;
            flushNow_ = true;
        }
        return;
    }

    const PointF p{s.x, s.y};
    if (!drawing_) {
        drawing_ = true;
        ++stats_.strokes;
        style_ = s.tool == PenTool::Eraser ? config_.eraser : config_.pen;
        direction_ = 0;
        const Brush b = brushFor(style_, s.pressure, direction_, pxPerMm_);
        compositor_.beginStroke(style_.color, b.opacity);
        dirty_ = dirty_.united(compositor_.addSegment(p, b.radiusPx, p, b.radiusPx));
        last_ = p;
        lastRadius_ = b.radiusPx;
    } else {
        const float dx = p.x - last_.x, dy = p.y - last_.y;
        if (dx * dx + dy * dy < 0.25f) return;  // under half a pixel: wait for real movement
        direction_ = std::atan2(dy, dx);
        const Brush b = brushFor(style_, s.pressure, direction_, pxPerMm_);
        dirty_ = dirty_.united(compositor_.addSegment(last_, lastRadius_, p, b.radiusPx));
        last_ = p;
        lastRadius_ = b.radiusPx;
    }
    if (!oldestUnshown_) oldestUnshown_ = s.time;
}

std::optional<Micros> InkSession::nextDeadline() const {
    if (!dirty_.empty()) return flushNow_ ? lastFlush_ : lastFlush_ + config_.flushInterval;
    if (config_.settlePass && !drawing_ && !unsettled_.empty()) return penUpAt_ + config_.settleDelay;
    return std::nullopt;
}

void InkSession::tick(Micros now) {
    if (!dirty_.empty() && (flushNow_ || now - lastFlush_ >= config_.flushInterval)) flush(now);

    if (config_.settlePass && !drawing_ && !unsettled_.empty() && now - penUpAt_ >= config_.settleDelay) {
        compositor_.compose(display_.canvas(), unsettled_);
        display_.present(unsettled_, Refresh::Content);
        ++stats_.contentPresents;
        unsettled_ = {};
    }
}

void InkSession::flush(Micros now) {
    compositor_.compose(display_.canvas(), dirty_);
    display_.present(dirty_, Refresh::Pen);
    ++stats_.penPresents;
    if (oldestUnshown_) stats_.inputToPresent.push_back(now - *oldestUnshown_);

    if (drawing_) unsettled_ = unsettled_.united(dirty_);
    dirty_ = {};
    oldestUnshown_.reset();
    lastFlush_ = now;
    flushNow_ = false;
}

} // namespace nib
