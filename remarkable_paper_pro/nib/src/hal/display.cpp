#include "hal/display.h"

namespace nib {

std::string_view refreshName(Refresh r) {
    switch (r) {
    case Refresh::Pen: return "pen";
    case Refresh::Mono: return "mono";
    case Refresh::Animation: return "animation";
    case Refresh::UI: return "ui";
    case Refresh::Content: return "content";
    case Refresh::Full: return "full";
    }
    return "?";
}

} // namespace nib
