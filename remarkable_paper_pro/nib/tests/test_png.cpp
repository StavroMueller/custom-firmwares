#include "gfx/png.h"

#include <doctest/doctest.h>

#include <cstdio>
#include <string>
#include <vector>

TEST_CASE("PNG output has the right signature and dimensions") {
    nib::Surface s({7, 3}, nib::Color{10, 20, 30});
    const std::string path = std::string(P_tmpdir) + "/nib-test.png";
    REQUIRE(nib::writePng(s.canvas(), s.canvas().bounds(), path));

    std::FILE* f = std::fopen(path.c_str(), "rb");
    REQUIRE(f);
    std::vector<unsigned char> b(64);
    b.resize(std::fread(b.data(), 1, b.size(), f));
    std::fclose(f);
    std::remove(path.c_str());

    REQUIRE(b.size() >= 24);
    const unsigned char sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    CHECK(std::equal(sig, sig + 8, b.begin()));
    CHECK(std::string(b.begin() + 12, b.begin() + 16) == "IHDR");
    CHECK(b[19] == 7);  // width, big-endian
    CHECK(b[23] == 3);  // height
}
