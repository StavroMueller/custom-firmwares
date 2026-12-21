// .nibtrace: raw evdev events from one or more devices, with the axis ranges
// needed to decode them. Recorded on the tablet, replayed anywhere.
//
// Layout (all integers little-endian):
//   "NIBTRACE"  u32 version (1)  u32 deviceCount
//   per device: u8 role, u16 nameLen, name bytes, u16 absCount,
//               absCount × (u16 code, i32 min, i32 max)
//   then records until EOF: u8 device, i64 timeMicros, u16 type, u16 code, i32 value
#pragma once

#include "hal/evdev_decoder.h"

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

namespace nib {

struct TraceRecord {
    std::uint8_t device = 0;
    RawEvent event;
};

class TraceWriter {
public:
    // Takes ownership of `file` (may be stdout). Writes the header at once.
    TraceWriter(std::FILE* file, const std::vector<DeviceInfo>& devices);
    ~TraceWriter();
    TraceWriter(const TraceWriter&) = delete;
    TraceWriter& operator=(const TraceWriter&) = delete;

    void write(const TraceRecord& r);
    bool ok() const { return ok_; }

private:
    std::FILE* file_;
    bool ok_ = true;
};

struct Trace {
    std::vector<DeviceInfo> devices;
    std::vector<TraceRecord> records;
};

// Returns nullopt and fills `error` if the file is not a valid trace.
std::optional<Trace> readTrace(const std::string& path, std::string* error = nullptr);

} // namespace nib
