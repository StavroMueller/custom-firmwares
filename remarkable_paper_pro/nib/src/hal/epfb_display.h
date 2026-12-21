// The Paper Pro panel, driven through reMarkable's own display engine
// (libqsgepaper.so, proprietary, used from the device and never shipped).
//
// How it works (SOFTWARE.md, "Display stack"; technique from quill and epfb-re):
//   1. A QCoreApplication must exist. We create one and never destroy it.
//   2. EPFramebuffer::instance() builds the engine. While it runs, we observe
//      the QImage constructor (interposed below) and keep the one RGB32
//      buffer it creates: that is the framebuffer we draw into.
//   3. present() calls EPFramebuffer::swapBuffers(QRect, mode, flags).
//
// The engine's ABI changes between OS releases. Both known swapBuffers
// shapes are looked up by exact mangled name; if neither exists, open()
// fails instead of calling something with the wrong signature.
//
// UNTESTED ON HARDWARE. Symbol names are checked against the 3.29.1.0 SDK's
// libqsgepaper.so (nm -D); the 3.27 shape comes from quill.
#pragma once

#include "hal/display.h"

#include <memory>
#include <string>

namespace nib {

class EpfbDisplay : public Display {
public:
    // Requires xochitl stopped and /tmp/epframebuffer.lock removed
    // (scripts/nib-session.sh does both). Returns null and sets `error` on failure.
    static std::unique_ptr<EpfbDisplay> open(std::string* error);

    Size size() const override { return canvas_.size(); }
    Canvas& canvas() override { return canvas_; }
    void present(const Rect& area, Refresh mode) override;
    void pump() override;

    // Which swapBuffers shape this OS has: "3.28+" or "<=3.27".
    const char* abiName() const;

private:
    EpfbDisplay() = default;
    Canvas canvas_;
};

} // namespace nib
