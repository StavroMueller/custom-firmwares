#include "hal/sdl_display.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace nib {
namespace {

constexpr Micros kFlashMicros = 250'000;

SDL_Color flashColor(Refresh mode) {
    switch (mode) {
    case Refresh::Pen: return {230, 40, 40, 255};       // red: fast mono ink
    case Refresh::Mono: return {230, 140, 0, 255};
    case Refresh::Animation: return {200, 0, 200, 255};
    case Refresh::UI: return {0, 140, 230, 255};
    case Refresh::Content: return {0, 170, 70, 255};    // green: full-quality pass
    case Refresh::Full: return {0, 0, 0, 255};
    }
    return {128, 128, 128, 255};
}

} // namespace

SdlDisplay::SdlDisplay(Size size, float scale, bool showRefreshes)
    : surface_(size), scale_(scale), showRefreshes_(showRefreshes) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) throw std::runtime_error(std::string("SDL_Init: ") + SDL_GetError());
    window_ = SDL_CreateWindow("nib", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               int(std::lround(size.width * scale)), int(std::lround(size.height * scale)), 0);
    if (!window_) throw std::runtime_error(std::string("SDL_CreateWindow: ") + SDL_GetError());
    renderer_ = SDL_CreateRenderer(window_, -1, 0);
    if (!renderer_) throw std::runtime_error(std::string("SDL_CreateRenderer: ") + SDL_GetError());
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    SDL_RenderSetLogicalSize(renderer_, size.width, size.height);
    // ARGB8888 is a native-endian 0xAARRGGBB uint32: the canvas format exactly.
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, size.width,
                                 size.height);
    if (!texture_) throw std::runtime_error(std::string("SDL_CreateTexture: ") + SDL_GetError());
    SDL_UpdateTexture(texture_, nullptr, surface_.canvas().row(0), int(surface_.canvas().strideBytes()));
}

SdlDisplay::~SdlDisplay() {
    if (texture_) SDL_DestroyTexture(texture_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

void SdlDisplay::present(const Rect& area, Refresh mode) {
    const Rect r = area.intersected(surface_.canvas().bounds());
    if (r.empty()) return;
    const SDL_Rect sr{r.x0, r.y0, r.width(), r.height()};
    SDL_UpdateTexture(texture_, &sr, surface_.canvas().row(r.y0) + r.x0, int(surface_.canvas().strideBytes()));
    if (showRefreshes_) flashes_.push_back({r, mode, nowMicros() + kFlashMicros});
    dirty_ = true;
}

void SdlDisplay::pump() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit_ = true;
        if (e.type != SDL_MOUSEMOTION && e.type != SDL_MOUSEBUTTONDOWN && e.type != SDL_MOUSEBUTTONUP) continue;

        if (e.type != SDL_MOUSEMOTION) {
            const bool down = e.type == SDL_MOUSEBUTTONDOWN;
            if (e.button.button == SDL_BUTTON_LEFT) leftDown_ = down;
            if (e.button.button == SDL_BUTTON_RIGHT) rightDown_ = down;
        }
        // With a logical size set, SDL reports mouse positions in panel pixels.
        PenSample s;
        s.time = nowMicros();
        s.x = float(e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x);
        s.y = float(e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y);
        s.pressure = 0.6f;
        s.tool = rightDown_ ? PenTool::Eraser : PenTool::Pen;
        s.touching = leftDown_ || rightDown_;
        input_.push_back(s);
    }

    const Micros now = nowMicros();
    const auto expired = std::remove_if(flashes_.begin(), flashes_.end(), [&](const Flash& f) { return f.until <= now; });
    if (expired != flashes_.end()) {
        flashes_.erase(expired, flashes_.end());
        dirty_ = true;
    }
    if (dirty_) redraw();
}

std::vector<InputEvent> SdlDisplay::takeInput() {
    std::vector<InputEvent> out;
    out.swap(input_);
    return out;
}

void SdlDisplay::redraw() {
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    for (const Flash& f : flashes_) {
        const SDL_Color c = flashColor(f.mode);
        SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
        for (int inset = 0; inset < 3; ++inset) {
            const SDL_Rect sr{f.area.x0 + inset, f.area.y0 + inset, f.area.width() - 2 * inset,
                              f.area.height() - 2 * inset};
            SDL_RenderDrawRect(renderer_, &sr);
        }
    }
    SDL_RenderPresent(renderer_);
    dirty_ = false;
}

} // namespace nib
