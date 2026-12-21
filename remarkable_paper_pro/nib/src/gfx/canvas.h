// A view over 32-bit pixels, laid out like QImage::Format_RGB32:
// one uint32_t per pixel, value 0xFFRRGGBB (bytes B, G, R, 0xFF in memory).
// That is the device framebuffer's format (SOFTWARE.md, "Display stack"),
// so the same drawing code writes to the panel and to desktop buffers.
#pragma once

#include "core/geometry.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nib {

struct Color {
    std::uint8_t r = 0, g = 0, b = 0;

    static constexpr Color black() { return {0, 0, 0}; }
    static constexpr Color white() { return {255, 255, 255}; }
    static constexpr Color gray(std::uint8_t v) { return {v, v, v}; }

    constexpr std::uint32_t argb() const {
        return 0xFF000000u | (std::uint32_t{r} << 16) | (std::uint32_t{g} << 8) | b;
    }
    static constexpr Color fromArgb(std::uint32_t p) {
        return {static_cast<std::uint8_t>(p >> 16), static_cast<std::uint8_t>(p >> 8),
                static_cast<std::uint8_t>(p)};
    }
    friend bool operator==(Color, Color) = default;
};

class Canvas {
public:
    Canvas() = default;
    // Borrow external pixels. strideBytes is the distance between rows.
    Canvas(std::uint32_t* pixels, Size size, std::size_t strideBytes)
        : pixels_(pixels), size_(size), stridePixels_(strideBytes / sizeof(std::uint32_t)) {}

    Size size() const { return size_; }
    Rect bounds() const { return Rect::fromSize(size_); }
    std::size_t strideBytes() const { return stridePixels_ * sizeof(std::uint32_t); }

    std::uint32_t* row(int y) { return pixels_ + static_cast<std::size_t>(y) * stridePixels_; }
    const std::uint32_t* row(int y) const { return pixels_ + static_cast<std::size_t>(y) * stridePixels_; }

    Color at(int x, int y) const { return Color::fromArgb(row(y)[x]); }
    void set(int x, int y, Color c) { row(y)[x] = c.argb(); }

    void fill(const Rect& area, Color c);
    // Copy `area` from another canvas of the same size.
    void copyFrom(const Canvas& src, const Rect& area);

private:
    std::uint32_t* pixels_ = nullptr;
    Size size_;
    std::size_t stridePixels_ = 0;
};

// A canvas that owns its pixels.
class Surface {
public:
    explicit Surface(Size size, Color fill = Color::white());
    // Copying would leave canvas_ pointing at the source's pixels; moving keeps
    // the vector's buffer, so the view stays valid.
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;
    Surface(Surface&&) = default;
    Surface& operator=(Surface&&) = default;

    Canvas& canvas() { return canvas_; }
    const Canvas& canvas() const { return canvas_; }

private:
    std::vector<std::uint32_t> pixels_;
    Canvas canvas_;
};

} // namespace nib
