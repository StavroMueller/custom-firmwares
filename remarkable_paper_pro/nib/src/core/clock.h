// One time base for the whole stack: microseconds on CLOCK_MONOTONIC.
// evdev timestamps are switched to the same clock (EVIOCSCLOCKID), so input
// times and present() times can be subtracted directly.
#pragma once

#include <cstdint>
#include <ctime>

namespace nib {

using Micros = std::int64_t;

inline Micros nowMicros() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<Micros>(ts.tv_sec) * 1'000'000 + ts.tv_nsec / 1'000;
}

} // namespace nib
