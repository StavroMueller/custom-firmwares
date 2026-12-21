// Live input from Linux evdev devices (the tablet, or any Linux machine).
//
// Devices are found by name, never by eventN: probe order is not guaranteed
// (HARDWARE.md). Timestamps are switched to CLOCK_MONOTONIC with
// EVIOCSCLOCKID, which affects only our own file descriptor.
#pragma once

#include "hal/evdev_decoder.h"

#include <string>
#include <vector>

namespace nib {

struct EvdevMatch {
    DeviceRole role;
    std::string nameContains;  // first /dev/input/event* whose name contains this
};

// Device names in reMarkable's driver (elants_spi.c, snvs_pwrkey, gpio-keys).
// The key devices match loosely; check the survey's /proc/bus/input/devices.
std::vector<EvdevMatch> ferrariDevices();

class EvdevInput {
public:
    // Opens every match that exists; reports the ones that don't to stderr.
    // grab = EVIOCGRAB: only use when xochitl is stopped.
    EvdevInput(const std::vector<EvdevMatch>& matches, Size screen, bool grab);
    ~EvdevInput();
    EvdevInput(const EvdevInput&) = delete;
    EvdevInput& operator=(const EvdevInput&) = delete;

    bool empty() const { return devices_.empty(); }
    std::vector<DeviceInfo> deviceInfos() const;

    // Waits up to timeoutMicros (-1 = forever) for input. Every raw event is
    // passed to `onRaw` (for recording) and decoded into `out`.
    // Returns false if poll() failed for a reason other than a signal.
    template <typename OnRaw>
    bool wait(Micros timeoutMicros, std::vector<InputEvent>& out, OnRaw&& onRaw);
    bool wait(Micros timeoutMicros, std::vector<InputEvent>& out) {
        return wait(timeoutMicros, out, [](std::size_t, const RawEvent&) {});
    }

private:
    struct Device {
        int fd;
        std::string path;
        EvdevDecoder decoder;
    };
    // Reads one batch from device i; returns raw events (empty when drained).
    std::vector<RawEvent> readBatch(std::size_t i);
    // Fills ready[i] for devices with data; returns false on poll error.
    bool poll(Micros timeoutMicros, std::vector<bool>& ready);

    std::vector<Device> devices_;
};

template <typename OnRaw>
bool EvdevInput::wait(Micros timeoutMicros, std::vector<InputEvent>& out, OnRaw&& onRaw) {
    std::vector<bool> ready;
    if (!poll(timeoutMicros, ready)) return false;
    for (std::size_t i = 0; i < devices_.size(); ++i) {
        if (!ready[i]) continue;
        for (const RawEvent& e : readBatch(i)) {
            onRaw(i, e);
            devices_[i].decoder.feed(e, out);
        }
    }
    return true;
}

} // namespace nib
