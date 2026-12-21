// nib-scribble: M2 "hello ink" on the Paper Pro. Pen draws, the eraser end
// erases, the power button quits. Prints input-to-present latency on exit.
//
// Run it through scripts/nib-session.sh, which stops xochitl, holds a wake
// lock and always brings xochitl back. UNTESTED ON HARDWARE.
//
//   nib-scribble [--trace FILE] [pen options]
//
// --trace also records the session's raw input, for replay on the desktop.
#include "apps/common.h"
#include "hal/epfb_display.h"
#include "hal/evdev_codes.h"
#include "hal/evdev_input.h"
#include "trace/trace.h"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>

namespace {

volatile std::sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }

// The engine wants its Qt events processed; quill pumps them at least every
// 5 ms, so we never sleep longer than that.
constexpr nib::Micros kMaxWait = 5'000;

} // namespace

int main(int argc, char** argv) {
    nib::InkConfig cfg;
    const char* tracePath = nullptr;
    for (int i = 1; i < argc; ++i) {
        bool matched = false;
        const bool ok = nib::app::parsePenOption(argc, argv, i, cfg, matched);
        if (ok && matched) continue;
        if (ok && !std::strcmp(argv[i], "--trace") && i + 1 < argc) {
            tracePath = argv[++i];
            continue;
        }
        std::fprintf(stderr, "usage: nib-scribble [--trace FILE] [pen options]\n%s", nib::app::kPenOptionsHelp);
        return 2;
    }

    std::string error;
    auto display = nib::EpfbDisplay::open(&error);
    if (!display) {
        std::fprintf(stderr, "nib-scribble: display: %s\n", error.c_str());
        return 1;
    }
    std::fprintf(stderr, "nib-scribble: panel %dx%d, stride %zu, swapBuffers ABI %s\n", display->size().width,
                 display->size().height, display->canvas().strideBytes(), display->abiName());

    nib::EvdevInput input(nib::ferrariDevices(), display->size(), /*grab=*/true);
    if (input.empty()) {
        std::fputs("nib-scribble: no input devices found\n", stderr);
        return 1;
    }

    std::unique_ptr<nib::TraceWriter> trace;
    if (tracePath) {
        std::FILE* f = std::fopen(tracePath, "wb");
        if (!f) {
            std::perror(tracePath);
            return 1;
        }
        trace = std::make_unique<nib::TraceWriter>(f, input.deviceInfos());
    }

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    std::signal(SIGHUP, onSignal);

    nib::InkSession ink(*display, cfg);

    // Start from a clean white page with one full-quality refresh.
    display->canvas().fill(display->canvas().bounds(), nib::Color::white());
    display->present(display->canvas().bounds(), nib::Refresh::Full);

    std::vector<nib::InputEvent> events;
    while (!g_stop) {
        nib::Micros wait = kMaxWait;
        if (auto due = ink.nextDeadline()) wait = std::clamp<nib::Micros>(*due - nib::nowMicros(), 0, kMaxWait);

        events.clear();
        const bool ok = input.wait(wait, events, [&](std::size_t device, const nib::RawEvent& e) {
            if (trace) trace->write({static_cast<std::uint8_t>(device), e});
        });
        if (!ok) break;

        for (const nib::InputEvent& ev : events) {
            if (auto* pen = std::get_if<nib::PenSample>(&ev)) ink.handle(*pen);
            if (auto* key = std::get_if<nib::KeySample>(&ev))
                if (!key->isSwitch && key->code == nib::ev::KEY_POWER && key->value == 1) g_stop = 1;
        }
        ink.tick(nib::nowMicros());
        display->pump();
    }

    nib::app::printStats(ink.stats(), "input-to-present, software only");
    return 0;
}
