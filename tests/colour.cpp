#include <libcroc.h>
#include <vscpplib.hpp>
#include "catch.hpp"

TEST_CASE("asdf", "[colour]")
{
    uint8_t tmp[5];
    int r;
    vsc::stdio_ptr f(fmemopen(tmp, sizeof(tmp), "wb"));
    REQUIRE(f != nullptr);

    CrocColour col = {0xAA, 0xBB, 0xCC, 0xEE};
    r = croc_colour_fwrite(f.get(), &col);
    REQUIRE(r == 0);
    f.reset();

    CHECK(tmp[0] == 0xAA);
    CHECK(tmp[1] == 0xBB);
    CHECK(tmp[2] == 0xCC);
    CHECK(tmp[3] == 0xEE);
}

TEST_CASE("colour pack", "[colour]")
{
    SECTION("rgba8888")
    {
        CrocColour c = {0xFF, 0x80, 0x40, 0xAB};
        CHECK(croc_colour_pack_rgba8888(c) == 0xFF8040ABu);
    }

    SECTION("rgb565 round trip")
    {
        CrocColour c = {0xF8, 0xFC, 0xF8, 0xFF};
        CrocColour r = croc_colour_unpack_rgb565(croc_colour_pack_rgb565(c));
        CHECK(r.r == 0xF8);
        CHECK(r.g == 0xFC);
        CHECK(r.b == 0xF8);
    }
}