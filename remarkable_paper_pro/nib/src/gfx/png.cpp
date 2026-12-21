#include "gfx/png.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace nib {
namespace {

std::uint32_t crc32(const std::uint8_t* data, std::size_t len, std::uint32_t crc = 0) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (std::size_t i = 0; i < len; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

void putBe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.insert(out.end(), {std::uint8_t(v >> 24), std::uint8_t(v >> 16), std::uint8_t(v >> 8), std::uint8_t(v)});
}

void writeChunk(std::FILE* f, const char type[4], const std::vector<std::uint8_t>& body) {
    std::vector<std::uint8_t> chunk;
    putBe32(chunk, static_cast<std::uint32_t>(body.size()));
    chunk.insert(chunk.end(), type, type + 4);
    chunk.insert(chunk.end(), body.begin(), body.end());
    putBe32(chunk, crc32(chunk.data() + 4, chunk.size() - 4));
    std::fwrite(chunk.data(), 1, chunk.size(), f);
}

// zlib stream of stored deflate blocks (RFC 1950/1951), max 65535 bytes each.
std::vector<std::uint8_t> zlibStored(const std::vector<std::uint8_t>& raw) {
    std::vector<std::uint8_t> out{0x78, 0x01};
    std::size_t pos = 0;
    do {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - pos);
        const bool last = pos + n == raw.size();
        out.push_back(last ? 1 : 0);
        out.insert(out.end(), {std::uint8_t(n), std::uint8_t(n >> 8), std::uint8_t(~n), std::uint8_t(~n >> 8)});
        out.insert(out.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    } while (pos < raw.size());

    std::uint32_t a = 1, b = 0;  // Adler-32
    for (std::uint8_t byte : raw) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    putBe32(out, (b << 16) | a);
    return out;
}

} // namespace

bool writePng(const Canvas& canvas, const Rect& area, const std::string& path) {
    const Rect r = area.intersected(canvas.bounds());
    if (r.empty()) return false;

    // Each scanline: filter byte 0 (none), then RGB triples.
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(r.height()) * (1 + 3 * r.width()));
    for (int y = r.y0; y < r.y1; ++y) {
        raw.push_back(0);
        for (int x = r.x0; x < r.x1; ++x) {
            const Color c = canvas.at(x, y);
            raw.insert(raw.end(), {c.r, c.g, c.b});
        }
    }

    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    static const std::uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::fwrite(signature, 1, sizeof signature, f);

    std::vector<std::uint8_t> ihdr;
    putBe32(ihdr, static_cast<std::uint32_t>(r.width()));
    putBe32(ihdr, static_cast<std::uint32_t>(r.height()));
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8-bit, truecolour, deflate, no filter, no interlace
    writeChunk(f, "IHDR", ihdr);
    writeChunk(f, "IDAT", zlibStored(raw));
    writeChunk(f, "IEND", {});
    return std::fclose(f) == 0;
}

} // namespace nib
