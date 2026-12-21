#include "trace/trace.h"

#include <cstring>
#include <type_traits>

namespace nib {
namespace {

constexpr char kMagic[8] = {'N', 'I', 'B', 'T', 'R', 'A', 'C', 'E'};
constexpr std::uint32_t kVersion = 1;

// Explicit little-endian encoding, so traces move between the tablet and any host.
template <typename T>
void put(std::vector<std::uint8_t>& out, T v) {
    using U = std::make_unsigned_t<T>;
    U u = static_cast<U>(v);
    for (std::size_t i = 0; i < sizeof(T); ++i) out.push_back(std::uint8_t(u >> (8 * i)));
}

class Reader {
public:
    explicit Reader(std::FILE* f) : f_(f) {}

    template <typename T>
    bool get(T& v) {
        std::uint8_t b[sizeof(T)];
        if (std::fread(b, 1, sizeof b, f_) != sizeof b) return false;
        std::make_unsigned_t<T> u = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i) u |= std::make_unsigned_t<T>(b[i]) << (8 * i);
        v = static_cast<T>(u);
        return true;
    }
    bool bytes(void* dst, std::size_t n) { return std::fread(dst, 1, n, f_) == n; }

private:
    std::FILE* f_;
};

} // namespace

TraceWriter::TraceWriter(std::FILE* file, const std::vector<DeviceInfo>& devices) : file_(file) {
    std::vector<std::uint8_t> h(kMagic, kMagic + 8);
    put(h, kVersion);
    put(h, static_cast<std::uint32_t>(devices.size()));
    for (const DeviceInfo& d : devices) {
        put(h, static_cast<std::uint8_t>(d.role));
        put(h, static_cast<std::uint16_t>(d.name.size()));
        h.insert(h.end(), d.name.begin(), d.name.end());
        put(h, static_cast<std::uint16_t>(d.abs.size()));
        for (const auto& [code, range] : d.abs) {
            put(h, code);
            put(h, range.min);
            put(h, range.max);
        }
    }
    ok_ = std::fwrite(h.data(), 1, h.size(), file_) == h.size();
}

TraceWriter::~TraceWriter() {
    if (file_ == stdout) std::fflush(file_);
    else std::fclose(file_);
}

void TraceWriter::write(const TraceRecord& r) {
    std::vector<std::uint8_t> b;
    b.reserve(19);
    put(b, r.device);
    put(b, r.event.time);
    put(b, r.event.type);
    put(b, r.event.code);
    put(b, r.event.value);
    ok_ = ok_ && std::fwrite(b.data(), 1, b.size(), file_) == b.size();
}

std::optional<Trace> readTrace(const std::string& path, std::string* error) {
    auto fail = [&](const char* why) -> std::optional<Trace> {
        if (error) *error = why;
        return std::nullopt;
    };

    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return fail("cannot open file");
    struct Closer {
        std::FILE* f;
        ~Closer() { std::fclose(f); }
    } closer{f};
    Reader in(f);

    char magic[8];
    std::uint32_t version = 0, deviceCount = 0;
    if (!in.bytes(magic, 8) || std::memcmp(magic, kMagic, 8) != 0) return fail("not a .nibtrace file");
    if (!in.get(version) || version != kVersion) return fail("unsupported trace version");
    if (!in.get(deviceCount) || deviceCount > 32) return fail("bad device count");

    Trace t;
    for (std::uint32_t i = 0; i < deviceCount; ++i) {
        DeviceInfo d;
        std::uint8_t role = 0;
        std::uint16_t nameLen = 0, absCount = 0;
        if (!in.get(role) || role > 2 || !in.get(nameLen)) return fail("truncated device header");
        d.role = static_cast<DeviceRole>(role);
        d.name.resize(nameLen);
        if (!in.bytes(d.name.data(), nameLen) || !in.get(absCount)) return fail("truncated device header");
        for (std::uint16_t a = 0; a < absCount; ++a) {
            std::uint16_t code = 0;
            AbsRange r;
            if (!in.get(code) || !in.get(r.min) || !in.get(r.max)) return fail("truncated axis table");
            d.abs[code] = r;
        }
        t.devices.push_back(std::move(d));
    }

    for (;;) {
        TraceRecord r;
        if (!in.get(r.device)) break;  // clean end of file
        if (!in.get(r.event.time) || !in.get(r.event.type) || !in.get(r.event.code) || !in.get(r.event.value))
            break;  // a recording cut off mid-record keeps everything before it
        if (r.device >= t.devices.size()) return fail("record names an unknown device");
        t.records.push_back(r);
    }
    return t;
}

} // namespace nib
