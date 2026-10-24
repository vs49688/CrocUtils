#include <libcroc.h>
#include <vsclib.h>
#include <vscpplib.hpp>
#include "catch.hpp"

#include <cstring>

namespace {

constexpr uint32_t first_offset = 0x1000;

/*
 * Three track offsets followed by the non-zero end marker; the remaining
 * entries are zero padding.
 */
constexpr size_t num_tracks = 3;

void build_music(uint8_t *buf)
{
    memset(buf, 0, CROC_MUSIC_SIZE);
    vsc_write_leu32(buf, CROC_MUSIC_SIZE_FIELD);

    for(size_t i = 0; i <= num_tracks; ++i)
        vsc_write_leu32(buf + 4 + i * 4, first_offset * (uint32_t)(i + 1));

    vsc_write_leu32(buf + CROC_MUSIC_CHECKSUM_OFF,
                    croc_checksum(buf, CROC_MUSIC_CHECKSUM_OFF));
}

} /* namespace */

TEST_CASE("music read", "[music]")
{
    uint8_t      buf[CROC_MUSIC_SIZE];
    CrocMusicMap map;

    build_music(buf);

    vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
    REQUIRE(f != nullptr);

    REQUIRE(croc_music_read(f.get(), &map) == 0);

    CHECK(map.size_minus_8 == CROC_MUSIC_SIZE_FIELD);
    CHECK(map.checksum == croc_checksum(buf, CROC_MUSIC_CHECKSUM_OFF));
    CHECK(map.num_tracks == num_tracks);
    CHECK(map.end == first_offset * (num_tracks + 1));
    CHECK(map.entry[0] == first_offset);
    CHECK(map.entry[num_tracks - 1] == first_offset * num_tracks);
    CHECK(map.entry[CROC_MUSIC_ENTRIES - 1] == 0);
}

TEST_CASE("music rejects a bad header", "[music]")
{
    uint8_t      buf[CROC_MUSIC_SIZE];
    CrocMusicMap map;

    SECTION("wrong size field")
    {
        build_music(buf);
        vsc_write_leu32(buf, CROC_MUSIC_SIZE_FIELD + 8);
        vsc_write_leu32(buf + CROC_MUSIC_CHECKSUM_OFF,
                        croc_checksum(buf, CROC_MUSIC_CHECKSUM_OFF));

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CHECK(croc_music_read(f.get(), &map) < 0);
    }

    SECTION("wrong checksum")
    {
        build_music(buf);
        buf[CROC_MUSIC_CHECKSUM_OFF] ^= 0xff;

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CHECK(croc_music_read(f.get(), &map) < 0);
    }

    SECTION("wrong file size")
    {
        build_music(buf);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf) - 1, "rb"));
        REQUIRE(f != nullptr);

        CHECK(croc_music_read(f.get(), &map) < 0);
    }
}

TEST_CASE("music rejects a table with no terminator", "[music]")
{
    uint8_t      buf[CROC_MUSIC_SIZE];
    CrocMusicMap map;

    /* All 70 entries non-zero: nothing terminates the table, so there is no
     * end marker to read. */
    memset(buf, 0, sizeof(buf));
    vsc_write_leu32(buf, CROC_MUSIC_SIZE_FIELD);

    for(size_t i = 0; i < CROC_MUSIC_ENTRIES; ++i)
        vsc_write_leu32(buf + 4 + i * 4, first_offset * (uint32_t)(i + 1));

    vsc_write_leu32(buf + CROC_MUSIC_CHECKSUM_OFF,
                    croc_checksum(buf, CROC_MUSIC_CHECKSUM_OFF));

    vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
    REQUIRE(f != nullptr);

    CHECK(croc_music_read(f.get(), &map) == VSC_ERROR(EINVAL));
}

TEST_CASE("music rejects an entry after the terminator", "[music]")
{
    uint8_t      buf[CROC_MUSIC_SIZE];
    CrocMusicMap map;

    /* Entry 0 terminates the table, so entry 1 cannot be a track offset. */
    memset(buf, 0, sizeof(buf));
    vsc_write_leu32(buf, CROC_MUSIC_SIZE_FIELD);
    vsc_write_leu32(buf + 4 + 1 * 4, first_offset);
    vsc_write_leu32(buf + CROC_MUSIC_CHECKSUM_OFF,
                    croc_checksum(buf, CROC_MUSIC_CHECKSUM_OFF));

    vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
    REQUIRE(f != nullptr);

    CHECK(croc_music_read(f.get(), &map) == VSC_ERROR(EINVAL));
}

TEST_CASE("music leaves no map behind when the read fails", "[music]")
{
    uint8_t      buf[CROC_MUSIC_SIZE];
    CrocMusicMap map, zero;

    memset(&zero, 0, sizeof(zero));

    SECTION("short file")
    {
        build_music(buf);
        memset(&map, 0xa5, sizeof(map));

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf) - 1, "rb"));
        REQUIRE(f != nullptr);

        CHECK(croc_music_read(f.get(), &map) < 0);
        CHECK(memcmp(&map, &zero, sizeof(map)) == 0);
    }

    SECTION("bad checksum")
    {
        build_music(buf);
        buf[CROC_MUSIC_CHECKSUM_OFF] ^= 0xff;
        memset(&map, 0xa5, sizeof(map));

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CHECK(croc_music_read(f.get(), &map) < 0);
        CHECK(memcmp(&map, &zero, sizeof(map)) == 0);
    }
}
