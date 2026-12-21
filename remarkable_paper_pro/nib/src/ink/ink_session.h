// The latency-critical loop: pen samples in, pixels and present() calls out.
//
//   pen sample → brush → segment into the live stroke → mark dirty
//   tick(): every flushInterval, compose the dirty area and present(Pen)
//   once the pen has been up for settleDelay, present(Content) over the new
//   strokes, so fast-mode monochrome ink is redrawn in full grey and colour
//
// Time comes from the samples and from tick(now), never from the wall clock,
// so a replayed trace produces the same frames every time.
#pragma once

#include "hal/display.h"
#include "hal/input.h"
#include "ink/compositor.h"
#include "ink/pen.h"

#include <optional>
#include <vector>

namespace nib {

struct InkConfig {
    float dpi = 228;  // ferrari DT display-dpi
    PenStyle pen{PenKind::Ballpoint, 0.5f, Color::black()};
    PenStyle eraser{PenKind::Eraser, 6.0f, Color::white()};
    Micros flushInterval = 8'000;   // batch pen updates; quill uses 8 ms
    Micros settleDelay = 300'000;   // pen-up idle time before the Content pass
    bool settlePass = true;
};

struct InkStats {
    int samples = 0;
    int strokes = 0;
    int penPresents = 0;
    int contentPresents = 0;
    // For each Pen present: present time minus the oldest sample it shows.
    // Software only; the panel's own delay comes on top (see ARCHITECTURE.md).
    std::vector<Micros> inputToPresent;
};

class InkSession {
public:
    InkSession(Display& display, InkConfig config);

    void handle(const PenSample& s);
    // Presents whatever is due at `now`.
    void tick(Micros now);
    // When tick() next has work to do, if anything is pending.
    std::optional<Micros> nextDeadline() const;

    const InkStats& stats() const { return stats_; }
    InkCompositor& compositor() { return compositor_; }

private:
    void flush(Micros now);

    Display& display_;
    InkConfig config_;
    InkCompositor compositor_;
    float pxPerMm_;

    bool drawing_ = false;
    PenStyle style_;
    PointF last_;
    float lastRadius_ = 0;
    float direction_ = 0;

    Rect dirty_;                       // drawn but not yet presented
    std::optional<Micros> oldestUnshown_;
    Micros lastFlush_ = 0;
    bool flushNow_ = false;            // set on pen-up: show the stroke's end at once

    Rect unsettled_;                   // presented in Pen mode, awaiting the Content pass
    Micros penUpAt_ = 0;

    InkStats stats_;
};

} // namespace nib
