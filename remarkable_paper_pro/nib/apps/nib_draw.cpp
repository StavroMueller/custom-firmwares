// nib-draw: the ink path on the desktop. Left mouse button draws, right
// button erases, `s` saves a PNG, Escape quits. Each present() flashes an
// outline: red for Pen-mode updates, green for the Content pass.
#include "apps/common.h"
#include "gfx/png.h"
#include "hal/sdl_display.h"

#include <SDL.h>

#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    nib::InkConfig cfg;
    float scale = 0.4f;
    for (int i = 1; i < argc; ++i) {
        bool matched = false;
        const bool ok = nib::app::parsePenOption(argc, argv, i, cfg, matched);
        if (ok && matched) continue;
        if (ok && !std::strcmp(argv[i], "--scale") && i + 1 < argc) {
            scale = std::strtof(argv[++i], nullptr);
            continue;
        }
        std::fprintf(stderr, "usage: nib-draw [--scale F] [pen options]\n%s", nib::app::kPenOptionsHelp);
        return 2;
    }

    nib::SdlDisplay display(nib::app::kFerrariScreen, scale, /*showRefreshes=*/true);
    nib::InkSession ink(display, cfg);

    while (!display.quitRequested()) {
        display.pump();
        for (const nib::InputEvent& ev : display.takeInput())
            if (auto* pen = std::get_if<nib::PenSample>(&ev)) ink.handle(*pen);
        ink.tick(nib::nowMicros());

        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_ESCAPE]) break;
        if (keys[SDL_SCANCODE_S]) {
            nib::writePng(display.canvas(), display.canvas().bounds(), "nib-draw.png");
            std::fputs("nib-draw: saved nib-draw.png\n", stderr);
            SDL_Delay(300);
        }
        SDL_Delay(1);
    }
    nib::app::printStats(ink.stats(), "input-to-present (desktop)");
    return 0;
}
