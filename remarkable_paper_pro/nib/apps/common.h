// Small helpers shared by the command-line apps.
#pragma once

#include "core/clock.h"
#include "ink/ink_session.h"
#include "ink/pen.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nib::app {

// The panel, from the ferrari device tree (display-info, HARDWARE.md).
inline constexpr Size kFerrariScreen{1620, 2160};

inline std::optional<PenKind> parsePenKind(std::string_view s) {
    if (s == "fineliner") return PenKind::Fineliner;
    if (s == "ballpoint") return PenKind::Ballpoint;
    if (s == "marker") return PenKind::Marker;
    if (s == "calligraphy") return PenKind::Calligraphy;
    return std::nullopt;
}

inline std::optional<Color> parseColor(std::string_view s) {
    if (s == "black") return Color::black();
    if (s == "darkgray") return Color::gray(0x5A);
    if (s == "lightgray") return Color::gray(0xB4);
    if (s == "red") return Color{0xD0, 0x20, 0x20};
    if (s == "blue") return Color{0x20, 0x40, 0xC0};
    if (s == "green") return Color{0x20, 0x90, 0x40};
    return std::nullopt;
}

inline constexpr const char* kPenOptionsHelp =
    "  --pen KIND      fineliner | ballpoint | marker | calligraphy (default ballpoint)\n"
    "  --size MM       tip width in millimetres (default 0.5; marker 4)\n"
    "  --color NAME    black | darkgray | lightgray | red | blue | green\n"
    "  --no-settle     skip the Content re-render after pen-up\n";

// Consumes a pen option at argv[i] if there is one. Returns false on a bad value.
inline bool parsePenOption(int argc, char** argv, int& i, InkConfig& cfg, bool& matched) {
    const std::string_view a = argv[i];
    matched = true;
    auto value = [&]() -> std::optional<std::string_view> {
        if (i + 1 >= argc) return std::nullopt;
        return std::string_view(argv[++i]);
    };
    if (a == "--pen") {
        auto v = value();
        auto k = v ? parsePenKind(*v) : std::nullopt;
        if (!k) return false;
        cfg.pen.kind = *k;
        if (*k == PenKind::Marker) cfg.pen.sizeMm = 4;
    } else if (a == "--size") {
        auto v = value();
        if (!v) return false;
        cfg.pen.sizeMm = std::strtof(std::string(*v).c_str(), nullptr);
        if (cfg.pen.sizeMm <= 0) return false;
    } else if (a == "--color") {
        auto v = value();
        auto c = v ? parseColor(*v) : std::nullopt;
        if (!c) return false;
        cfg.pen.color = *c;
    } else if (a == "--no-settle") {
        cfg.settlePass = false;
    } else {
        matched = false;
    }
    return true;
}

inline void printStats(const InkStats& s, const char* latencyLabel) {
    std::fprintf(stderr, "samples %d, strokes %d, presents: pen %d, content %d\n", s.samples, s.strokes,
                 s.penPresents, s.contentPresents);
    if (s.inputToPresent.empty()) return;
    std::vector<Micros> v = s.inputToPresent;
    std::sort(v.begin(), v.end());
    auto pct = [&](double p) { return v[std::min(v.size() - 1, std::size_t(p * (v.size() - 1) + 0.5))]; };
    std::fprintf(stderr, "%s (µs): p50 %lld, p95 %lld, max %lld over %zu presents\n", latencyLabel,
                 static_cast<long long>(pct(0.5)), static_cast<long long>(pct(0.95)),
                 static_cast<long long>(v.back()), v.size());
}

} // namespace nib::app
