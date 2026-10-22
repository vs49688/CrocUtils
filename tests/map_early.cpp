#include <libcroc.h>
#include <vsclib.h>
#include <vscpplib.hpp>
#include "catch.hpp"
#include "utils.hpp"

#include <cstring>
#include <vector>

namespace {

struct MapBuf
{
    std::vector<uint8_t> b;

    void u8(uint8_t v) { b.push_back(v); }
    void u16(uint16_t v) { uint8_t t[2]; vsc_write_leu16(t, v); b.insert(b.end(), t, t + 2); }
    void i16(int16_t v) { uint8_t t[2]; vsc_write_le16(t, v); b.insert(b.end(), t, t + 2); }
    void u32(uint32_t v) { uint8_t t[4]; vsc_write_leu32(t, v); b.insert(b.end(), t, t + 4); }
    void i32(int32_t v) { uint8_t t[4]; vsc_write_le32(t, v); b.insert(b.end(), t, t + 4); }
    void str(const char *s) {
        size_t n = strlen(s);
        u8((uint8_t)n);
        b.insert(b.end(), s, s + n);
    }
    void zeros(size_t n) { b.insert(b.end(), n, 0); }
};

/*
 * A minimal map in the early (4-9) layout: one track, one strat with one
 * waypoint, one door. v5 exercises the short info block, v7/v8/v9 the three
 * door record sizes.
 */
std::vector<uint8_t> build_early(uint16_t version, size_t door_size)
{
    MapBuf m;

    m.u16(version);
    m.str("TEST.MAP");

    if(version >= 7) {
        m.u16(0);                              /* total waypoints */
        m.u16(8); m.u16(8); m.u16(8); m.u16(2); /* w/h/d/style */
        m.u32(0); m.u32(3); m.u32(7); m.u32(1); m.u32(2); m.u32(1);
        m.u16(0);                              /* pad */
        m.u16(1);                              /* tracks */
    } else if(version == 6) {
        m.u16(8); m.u16(8); m.u16(8); m.u16(2);
        m.u32(0); m.u32(3); m.u32(7); m.u32(1); m.u32(2); m.u32(1);
        m.u16(0);
        m.u16(1);
    } else {
        m.u16(8); m.u16(8); m.u16(8); m.u16(2);
        m.u32(0); m.u32(3); m.u32(7); m.u32(1); m.u32(2);
        m.u16(0);
        m.u16(1);
    }

    m.str("Test Name");
    m.zeros(90); /* start record + fixed block */

    /* Track. */
    m.u16(1); m.u16(2); m.u16(3); m.i16(0x400); m.u16(5);

    /* One strat with one waypoint. */
    m.u16(1);
    m.u16(2); m.u32(0x1234); m.u32(0x5678);
    m.i32(1 << 16); m.i32(2 << 16); m.i32(3 << 16);
    m.i16(0x100); m.i16(0x200); m.i16(0x300);
    m.str("StratA");
    m.u16(1);
    m.i32(4 << 16); m.i32(5 << 16); m.i32(6 << 16); m.u32(7);

    /* One door. */
    m.u16(1);
    m.u16(4); m.u16(5); m.u16(6); m.u16(7); m.u16(8); m.u16(0x08);
    if(door_size >= 14)
        m.u16(9);
    if(door_size == 32)
        m.zeros(18);

    uint32_t ck = 0;
    for(uint8_t x : m.b)
        ck += x;
    m.u32(ck);

    return m.b;
}

void check_early(const std::vector<uint8_t> &file, uint16_t version, size_t door_size)
{
    CrocMap map;
    croc_map_init(&map);
    crocmap_ptr holder(&map);

    vsc::stdio_ptr f(fmemopen(const_cast<uint8_t *>(file.data()), file.size(), "rb"));
    REQUIRE(f != nullptr);
    REQUIRE(croc_map_read(f.get(), &map) == 0);

    CHECK(map._version == version);
    CHECK(map._format == CROC_MAP_FMT_EARLY);

    uint32_t ck = 0;
    for(size_t i = 0; i + 4 < file.size(); ++i)
        ck += file[i];
    CHECK(map._checksum == ck);

    CHECK(map.width == 8);
    CHECK(map.height == 8);
    CHECK(map.depth == 8);
    CHECK(map.style == CROC_MAP_STYLE_CASTLE);
    CHECK(map.cd_track == 3);
    CHECK(map.background == 7);
    CHECK(map.effect == CROC_MAP_EFFECT_SNOW);
    CHECK(map.wait == 2);
    CHECK(map.ambience == (version >= 6 ? CROC_MAP_AMBI_BIRD : CROC_MAP_AMBI_NONE));

    REQUIRE(map.num_tracks == 1);
    CHECK(map.track[0].x == 1);
    CHECK(map.track[0].y == 2);
    CHECK(map.track[0].z == 3);
    CHECK(map.track[0].yr.v == 0x400);
    CHECK(map.track[0].index == 5);

    REQUIRE(map.num_strats == 1);
    CHECK(strcmp(map.strat[0].name, "StratA") == 0);
    CHECK(map.strat[0].params[0] == 0x1234);
    CHECK(map.strat[0].params[1] == 0x5678);
    REQUIRE(map.strat[0].num_waypoints == 1);
    CHECK(map.strat[0].waypoint[0].var == 7);

    REQUIRE(map.num_doors == 1);
    CHECK(map.door[0].x == 4);
    CHECK(map.door[0].level == 7);
    CHECK(map.door[0].sublevel == 8);
    CHECK(map.door[0].flags == CROC_MAP_DOOR_START);
    CHECK(map.door[0].id == (door_size >= 14 ? 9 : 0));

    /* The JSON keeps the format and version. */
    cjson_ptr j(croc_map_write_json(&map));
    REQUIRE(j != nullptr);

    CrocMap json;
    croc_map_init(&json);
    crocmap_ptr json_holder(&json);
    REQUIRE(croc_map_read_json(j.get(), &json) == &json);
    CHECK(json._version == version);
    CHECK(json._format == CROC_MAP_FMT_EARLY);
    CHECK(json.num_doors == 1);
    CHECK(json.door[0].level == 7);
}

} /* namespace */

TEST_CASE("early map versions", "[map]")
{
    check_early(build_early(5, 14), 5, 14);
    check_early(build_early(6, 14), 6, 14);
    check_early(build_early(7, 12), 7, 12);
    check_early(build_early(8, 14), 8, 14);
    check_early(build_early(9, 32), 9, 32);
}

TEST_CASE("early map with the wrong door size is refused", "[map]")
{
    /* v9 needs the 18-byte door tail; without it the checksum is eaten. */
    std::vector<uint8_t> file = build_early(9, 14);

    CrocMap map;
    croc_map_init(&map);
    crocmap_ptr holder(&map);

    vsc::stdio_ptr f(fmemopen(file.data(), file.size(), "rb"));
    REQUIRE(f != nullptr);
    CHECK(croc_map_read(f.get(), &map) < 0);
}
