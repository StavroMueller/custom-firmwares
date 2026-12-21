// The one seam between nib and a screen.
//
// Callers draw into canvas(), then call present() with the region and what
// it is for. A backend maps Refresh to its own update modes, so device ABI
// details (EPScreenMode values, the 3.28 signature change) stay inside the
// device backend.
#pragma once

#include "core/geometry.h"
#include "gfx/canvas.h"

#include <string_view>

namespace nib {

// What an update is for, in order of increasing quality and latency.
enum class Refresh {
    Pen,      // live ink: fastest, monochrome
    Mono,     // fast black-and-white UI changes
    Animation,// repeated small updates (scrolling, progress)
    UI,       // menus and chrome
    Content,  // page content: full grey and colour
    Full,     // Content plus a full flash to clear ghosting
};

std::string_view refreshName(Refresh r);

class Display {
public:
    virtual ~Display() = default;

    virtual Size size() const = 0;
    virtual Canvas& canvas() = 0;

    // Ask the panel to show `area` of canvas(). Must not block on the
    // waveform; returns once the update is queued.
    virtual void present(const Rect& area, Refresh mode) = 0;

    // Let the backend do periodic work (window events, Qt events). Called
    // from the main loop at least every few milliseconds.
    virtual void pump() {}
};

} // namespace nib
