// nib-replay: run a recorded .nibtrace through the real decoder and ink path.
//
//   nib-replay trace.nibtrace --png out.png     render to a PNG (headless)
//   nib-replay trace.nibtrace --window          watch it in real time (SDL builds)
//   nib-replay trace.nibtrace --dump            print the decoded events
//
// Time comes from the trace, so headless output is identical on every run.
#include "apps/common.h"
#include "gfx/png.h"
#include "hal/headless_display.h"
#include "trace/trace.h"

#ifdef NIB_HAVE_SDL
#include "hal/sdl_display.h"
#include <SDL.h>
#endif

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>

namespace {

void usage() {
    std::fprintf(stderr,
                 "usage: nib-replay TRACE [--png FILE] [--window [--scale F] [--speed X]] [--dump] [pen options]\n%s",
                 nib::app::kPenOptionsHelp);
}

void dump(const nib::InputEvent& ev) {
    std::visit(
        [](const auto& s) {
            using T = std::decay_t<decltype(s)>;
            if constexpr (std::is_same_v<T, nib::PenSample>)
                std::printf("%12lld pen   x %7.1f y %7.1f p %.3f tilt %+.2f %+.2f tool %d touch %d btn %d\n",
                            static_cast<long long>(s.time), s.x, s.y, s.pressure, s.tiltX, s.tiltY, int(s.tool),
                            s.touching, s.button);
            else if constexpr (std::is_same_v<T, nib::TouchSample>)
                std::printf("%12lld touch slot %d x %7.1f y %7.1f phase %d palm %d\n",
                            static_cast<long long>(s.time), s.slot, s.x, s.y, int(s.phase), s.palm);
            else
                std::printf("%12lld %s code %d value %d\n", static_cast<long long>(s.time),
                            s.isSwitch ? "sw " : "key", s.code, s.value);
        },
        ev);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        usage();
        return 2;
    }
    const char* tracePath = argv[1];
    const char* pngPath = nullptr;
    bool window = false, dumpEvents = false;
    [[maybe_unused]] float scale = 0.4f, speed = 1.0f;  // used by --window builds only
    nib::InkConfig cfg;

    for (int i = 2; i < argc; ++i) {
        bool matched = false;
        if (!nib::app::parsePenOption(argc, argv, i, cfg, matched)) {
            usage();
            return 2;
        }
        if (matched) continue;
        if (!std::strcmp(argv[i], "--png") && i + 1 < argc) pngPath = argv[++i];
        else if (!std::strcmp(argv[i], "--window")) window = true;
        else if (!std::strcmp(argv[i], "--scale") && i + 1 < argc) scale = std::strtof(argv[++i], nullptr);
        else if (!std::strcmp(argv[i], "--speed") && i + 1 < argc) speed = std::strtof(argv[++i], nullptr);
        else if (!std::strcmp(argv[i], "--dump")) dumpEvents = true;
        else {
            usage();
            return 2;
        }
    }

    std::string error;
    auto trace = nib::readTrace(tracePath, &error);
    if (!trace) {
        std::fprintf(stderr, "nib-replay: %s: %s\n", tracePath, error.c_str());
        return 1;
    }

    std::unique_ptr<nib::Display> display;
#ifdef NIB_HAVE_SDL
    nib::SdlDisplay* sdl = nullptr;
    if (window) {
        auto d = std::make_unique<nib::SdlDisplay>(nib::app::kFerrariScreen, scale, /*showRefreshes=*/true);
        sdl = d.get();
        display = std::move(d);
    }
#else
    if (window) {
        std::fputs("nib-replay: built without SDL; --window is unavailable\n", stderr);
        return 2;
    }
#endif
    if (!display) display = std::make_unique<nib::HeadlessDisplay>(nib::app::kFerrariScreen);

    std::vector<nib::EvdevDecoder> decoders;
    for (const nib::DeviceInfo& d : trace->devices) decoders.emplace_back(d, nib::app::kFerrariScreen);

    nib::InkSession ink(*display, cfg);
    const nib::Micros traceStart = trace->records.empty() ? 0 : trace->records.front().event.time;
    [[maybe_unused]] const nib::Micros wallStart = nib::nowMicros();

    // Fire every flush that falls due before `until`, in trace time.
    auto advanceTo = [&](nib::Micros until) {
        while (auto due = ink.nextDeadline()) {
            if (*due > until) break;
            ink.tick(std::max(*due, traceStart));
        }
    };

    std::vector<nib::InputEvent> events;
    for (const nib::TraceRecord& r : trace->records) {
#ifdef NIB_HAVE_SDL
        if (sdl) {  // pace to real time
            const nib::Micros target = wallStart + nib::Micros((r.event.time - traceStart) / speed);
            while (nib::nowMicros() < target && !sdl->quitRequested()) {
                sdl->pump();
                SDL_Delay(1);
            }
            if (sdl->quitRequested()) return 0;
        }
#endif
        advanceTo(r.event.time);
        events.clear();
        decoders[r.device].feed(r.event, events);
        for (const nib::InputEvent& ev : events) {
            if (dumpEvents) dump(ev);
            if (auto* pen = std::get_if<nib::PenSample>(&ev)) ink.handle(*pen);
        }
        ink.tick(r.event.time);
    }
    advanceTo(INT64_MAX);  // the last strokes' Content pass

    nib::app::printStats(ink.stats(), "sample-to-present delay from batching");

    if (pngPath) {
        if (!nib::writePng(display->canvas(), display->canvas().bounds(), pngPath)) {
            std::fprintf(stderr, "nib-replay: cannot write %s\n", pngPath);
            return 1;
        }
        std::fprintf(stderr, "nib-replay: wrote %s\n", pngPath);
    }

#ifdef NIB_HAVE_SDL
    while (sdl && !sdl->quitRequested()) {  // keep the window up until closed
        sdl->pump();
        SDL_Delay(16);
    }
#endif
    return 0;
}
