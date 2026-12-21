#include "hal/evdev_input.h"

// This file alone uses the kernel header. Its macros (ABS_X, ...) would clash
// with nib::ev, so evdev_codes.h is not included here.
#include <linux/input.h>

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace nib {

std::vector<EvdevMatch> ferrariDevices() {
    // Names from K329: elants_spi.c:1187 and :1141; snvs_pwrkey.c:209 takes the
    // platform device name (node "snvs-powerkey", imx8mm.dtsi:696); gpio_keys.c:883
    // takes the DT label "Hall effect sensors" (ferrari.dtsi:170).
    return {
        {DeviceRole::Pen, "Elan marker input"},
        {DeviceRole::Touch, "Elan touch input"},
        {DeviceRole::Keys, "snvs-powerkey"},
        {DeviceRole::Keys, "Hall effect sensors"},
    };
}

namespace {

std::string deviceName(int fd) {
    char name[256] = {};
    if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) < 0) return {};
    return name;
}

// Reads the range of every absolute axis the device reports.
std::map<std::uint16_t, AbsRange> absRanges(int fd) {
    constexpr std::size_t kBitsPerLong = sizeof(long) * 8;
    unsigned long bits[(ABS_CNT + kBitsPerLong - 1) / kBitsPerLong] = {};
    std::map<std::uint16_t, AbsRange> out;
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof bits), bits) < 0) return out;
    for (std::uint16_t code = 0; code < ABS_CNT; ++code) {
        if (!(bits[code / kBitsPerLong] & (1UL << (code % kBitsPerLong)))) continue;
        input_absinfo info{};
        if (ioctl(fd, EVIOCGABS(code), &info) == 0) out[code] = {info.minimum, info.maximum};
    }
    return out;
}

} // namespace

EvdevInput::EvdevInput(const std::vector<EvdevMatch>& matches, Size screen, bool grab) {
    // Collect name → path for every event node once.
    std::vector<std::pair<std::string, std::string>> nodes;
    if (DIR* dir = opendir("/dev/input")) {
        while (dirent* d = readdir(dir)) {
            if (std::strncmp(d->d_name, "event", 5) != 0) continue;
            const std::string path = std::string("/dev/input/") + d->d_name;
            const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
            if (fd < 0) continue;
            nodes.emplace_back(deviceName(fd), path);
            close(fd);
        }
        closedir(dir);
    }

    for (const EvdevMatch& m : matches) {
        const std::string* path = nullptr;
        for (const auto& [name, p] : nodes)
            if (name.find(m.nameContains) != std::string::npos) {
                path = &p;
                break;
            }
        if (!path) {
            std::fprintf(stderr, "nib: no input device named like \"%s\"\n", m.nameContains.c_str());
            continue;
        }
        const int fd = open(path->c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            std::fprintf(stderr, "nib: cannot open %s: %s\n", path->c_str(), std::strerror(errno));
            continue;
        }
        int clock = CLOCK_MONOTONIC;
        if (ioctl(fd, EVIOCSCLOCKID, &clock) < 0)
            std::fprintf(stderr, "nib: %s: cannot switch to CLOCK_MONOTONIC; latency numbers will be wrong\n",
                         path->c_str());
        if (grab && ioctl(fd, EVIOCGRAB, 1) < 0)
            std::fprintf(stderr, "nib: %s: EVIOCGRAB failed: %s\n", path->c_str(), std::strerror(errno));

        DeviceInfo info{m.role, deviceName(fd), absRanges(fd)};
        devices_.push_back({fd, *path, EvdevDecoder(std::move(info), screen)});
    }
}

EvdevInput::~EvdevInput() {
    for (const Device& d : devices_) close(d.fd);  // closing also releases EVIOCGRAB
}

std::vector<DeviceInfo> EvdevInput::deviceInfos() const {
    std::vector<DeviceInfo> out;
    for (const Device& d : devices_) out.push_back(d.decoder.info());
    return out;
}

bool EvdevInput::poll(Micros timeoutMicros, std::vector<bool>& ready) {
    std::vector<pollfd> fds;
    for (const Device& d : devices_) fds.push_back({d.fd, POLLIN, 0});
    const int timeoutMs = timeoutMicros < 0 ? -1
                          : timeoutMicros / 1000 > INT_MAX ? INT_MAX
                                                           : int((timeoutMicros + 999) / 1000);
    ready.assign(devices_.size(), false);
    const int n = ::poll(fds.data(), fds.size(), timeoutMs);
    if (n < 0) return errno == EINTR;
    for (std::size_t i = 0; i < fds.size(); ++i) ready[i] = fds[i].revents & POLLIN;
    return true;
}

std::vector<RawEvent> EvdevInput::readBatch(std::size_t i) {
    std::vector<RawEvent> out;
    input_event buf[64];
    for (;;) {
        const ssize_t n = read(devices_[i].fd, buf, sizeof buf);
        if (n <= 0) break;  // EAGAIN: drained
        for (ssize_t k = 0; k < n / ssize_t(sizeof(input_event)); ++k) {
            const input_event& e = buf[k];
            out.push_back({Micros(e.input_event_sec) * 1'000'000 + Micros(e.input_event_usec), e.type, e.code,
                           e.value});
        }
    }
    return out;
}

} // namespace nib
