// A display with no screen: pixels in memory, every present() logged.
// Used by tests and by nib-replay to render traces to PNG.
#pragma once

#include "hal/display.h"

#include <vector>

namespace nib {

class HeadlessDisplay : public Display {
public:
    struct Present {
        Rect area;
        Refresh mode;
    };

    explicit HeadlessDisplay(Size size) : surface_(size) {}

    Size size() const override { return surface_.canvas().size(); }
    Canvas& canvas() override { return surface_.canvas(); }
    void present(const Rect& area, Refresh mode) override { log_.push_back({area, mode}); }

    const std::vector<Present>& presents() const { return log_; }

private:
    Surface surface_;
    std::vector<Present> log_;
};

} // namespace nib
