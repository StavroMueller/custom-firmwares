// nib-record: record the tablet's pen, touch and buttons to a .nibtrace.
//
// Read-only on the device: it does not grab the devices (xochitl keeps
// working while you draw) and, by default, writes the trace to stdout so it
// streams to the host over SSH:
//
//   ssh root@10.11.99.1 /home/root/nib/nib-record > traces/spiral.nibtrace
//
// Stop with Ctrl-C (or --seconds N).
#include "apps/common.h"
#include "hal/evdev_input.h"
#include "trace/trace.h"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unistd.h>

namespace {

volatile std::sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }

void usage() {
    std::fputs("usage: nib-record [-o FILE] [--seconds N]\n"
               "Records pen, touch and button events from the Paper Pro to a .nibtrace (stdout by default).\n",
               stderr);
}

} // namespace

int main(int argc, char** argv) {
    const char* outPath = nullptr;
    double seconds = 0;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "-o") && i + 1 < argc) outPath = argv[++i];
        else if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = std::atof(argv[++i]);
        else {
            usage();
            return 2;
        }
    }
    if (!outPath && isatty(STDOUT_FILENO)) {
        std::fputs("nib-record: refusing to write binary to a terminal; redirect stdout or use -o\n", stderr);
        return 2;
    }

    nib::EvdevInput input(nib::ferrariDevices(), nib::app::kFerrariScreen, /*grab=*/false);
    if (input.empty()) {
        std::fputs("nib-record: no input devices found\n", stderr);
        return 1;
    }
    for (const nib::DeviceInfo& d : input.deviceInfos())
        std::fprintf(stderr, "nib-record: %s (%zu axes)\n", d.name.c_str(), d.abs.size());

    std::FILE* out = outPath ? std::fopen(outPath, "wb") : stdout;
    if (!out) {
        std::perror(outPath);
        return 1;
    }
    nib::TraceWriter writer(out, input.deviceInfos());

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    std::signal(SIGPIPE, onSignal);  // the SSH session went away

    const nib::Micros end = seconds > 0 ? nib::nowMicros() + nib::Micros(seconds * 1e6) : 0;
    std::size_t count = 0;
    std::vector<nib::InputEvent> ignored;
    while (!g_stop && writer.ok() && (!end || nib::nowMicros() < end)) {
        ignored.clear();
        if (!input.wait(100'000, ignored, [&](std::size_t device, const nib::RawEvent& e) {
                writer.write({static_cast<std::uint8_t>(device), e});
                ++count;
            }))
            break;
    }
    std::fprintf(stderr, "nib-record: %zu events%s\n", count, writer.ok() ? "" : " (write error)");
    return writer.ok() ? 0 : 1;
}
