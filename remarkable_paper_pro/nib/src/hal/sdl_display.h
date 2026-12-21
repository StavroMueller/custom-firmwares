// Desktop window standing in for the panel.
//
// The window is the panel scaled down. Each present() outlines its area for
// a moment in a colour per Refresh mode, so the refresh policy can be seen
// while drawing. Mouse input becomes pen samples: left button draws, right
// button erases. Pressure is fixed, because SDL2 has no tablet pressure.
#pragma once

#include "hal/display.h"
#include "hal/input.h"

#include <vector>

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;

namespace nib {

class SdlDisplay : public Display {
public:
    // `scale` is window pixels per panel pixel.
    SdlDisplay(Size size, float scale, bool showRefreshes);
    ~SdlDisplay() override;
    SdlDisplay(const SdlDisplay&) = delete;
    SdlDisplay& operator=(const SdlDisplay&) = delete;

    Size size() const override { return surface_.canvas().size(); }
    Canvas& canvas() override { return surface_.canvas(); }
    void present(const Rect& area, Refresh mode) override;
    void pump() override;

    // Input gathered by pump(), in panel pixels.
    std::vector<InputEvent> takeInput();
    bool quitRequested() const { return quit_; }

private:
    void redraw();

    Surface surface_;
    float scale_;
    bool showRefreshes_;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;

    struct Flash {
        Rect area;
        Refresh mode;
        Micros until;
    };
    std::vector<Flash> flashes_;
    std::vector<InputEvent> input_;
    bool quit_ = false;
    bool leftDown_ = false, rightDown_ = false;
    bool dirty_ = true;
};

} // namespace nib
