#include "hal/evdev_codes.h"
#include "trace/trace.h"

#include <doctest/doctest.h>

#include <cstdio>
#include <string>
#include <unistd.h>

namespace {

std::string tempPath(const char* name) { return std::string(P_tmpdir) + "/nib-test-" + name; }

} // namespace

TEST_CASE("a trace survives a write/read round trip") {
    const std::string path = tempPath("roundtrip.nibtrace");
    std::vector<nib::DeviceInfo> devices{
        {nib::DeviceRole::Pen, "Elan marker input", {{nib::ev::ABS_X, {0, 11180}}, {nib::ev::ABS_Y, {-5, 15340}}}},
        {nib::DeviceRole::Keys, "snvs-powerkey", {}},
    };
    {
        nib::TraceWriter w(std::fopen(path.c_str(), "wb"), devices);
        w.write({0, {123456789012, nib::ev::ABS, nib::ev::ABS_X, 4242}});
        w.write({1, {123456789999, nib::ev::KEY, nib::ev::KEY_POWER, -1}});
        REQUIRE(w.ok());
    }
    std::string error;
    auto t = nib::readTrace(path, &error);
    REQUIRE_MESSAGE(t, error);
    REQUIRE(t->devices.size() == 2);
    CHECK(t->devices[0].name == "Elan marker input");
    CHECK(t->devices[0].abs.at(nib::ev::ABS_Y).min == -5);
    CHECK(t->devices[0].abs.at(nib::ev::ABS_Y).max == 15340);
    CHECK(t->devices[1].role == nib::DeviceRole::Keys);
    REQUIRE(t->records.size() == 2);
    CHECK(t->records[0].event.time == 123456789012);
    CHECK(t->records[0].event.value == 4242);
    CHECK(t->records[1].device == 1);
    CHECK(t->records[1].event.value == -1);
    std::remove(path.c_str());
}

TEST_CASE("a recording cut off mid-record keeps the complete records") {
    const std::string path = tempPath("cut.nibtrace");
    {
        nib::TraceWriter w(std::fopen(path.c_str(), "wb"), {{nib::DeviceRole::Keys, "k", {}}});
        w.write({0, {1, nib::ev::KEY, 1, 1}});
        w.write({0, {2, nib::ev::KEY, 1, 0}});
    }
    {
        std::FILE* f = std::fopen(path.c_str(), "r+b");
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fclose(f);
        REQUIRE(truncate(path.c_str(), size - 5) == 0);
    }
    auto t = nib::readTrace(path);
    REQUIRE(t);
    CHECK(t->records.size() == 1);
    std::remove(path.c_str());
}

TEST_CASE("other files are rejected") {
    const std::string path = tempPath("bad.nibtrace");
    std::FILE* f = std::fopen(path.c_str(), "wb");
    std::fputs("not a trace at all", f);
    std::fclose(f);
    std::string error;
    CHECK_FALSE(nib::readTrace(path, &error));
    CHECK(error == "not a .nibtrace file");
    std::remove(path.c_str());
}
