#include <vscpplib.hpp>
#include <libcroc.h>
#include "catch.hpp"
#include "utils.hpp"
#include <iostream>
#include <string>

TEST_CASE("map read", "[map]")
{
    int            r;
    vsc::stdio_ptr f;
    crocmap_ptr    mptr;
    cjson_ptr      expected, actual;

    CrocMap map;
    croc_map_init(&map);
    mptr.reset(&map);

    const char *fname = "testdata/MP010_00.MAP";

    f.reset(fopen(fname, "rb"));
    REQUIRE(f != nullptr);

    r = croc_map_read(f.get(), &map);
    REQUIRE(r == 0);

    croc_extract_level_info(fname, &map._level, &map._sublevel);

    actual.reset(croc_map_write_json(&map));
    REQUIRE(actual != nullptr);
    expected = read_json("testdata/MP010_00.json");

    require_json_equal(expected.get(), actual.get());
}

TEST_CASE("map write", "[map]")
{
    int            r;
    vsc::stdio_ptr f;
    crocmap_ptr    mptr;
    cjson_ptr      input;
    CrocMap        *pmap;
    uint8_t        buf[2452];

    CrocMap map;
    croc_map_init(&map);
    mptr.reset(&map);

    input = read_json("testdata/MP010_00.json");

    pmap = croc_map_read_json(input.get(), &map);
    REQUIRE(pmap == &map);

    f.reset(fmemopen(buf, sizeof(buf), "wb"));
    REQUIRE(f != nullptr);

    /*
     * NB: This will write it in v21, so the size will be
     * different to the input.
     */
    r = croc_map_write(f.get(), &map);
    REQUIRE(r == 0);

    fflush(f.get());
    size_t fsize = vsc_ftello(f.get());
    f.reset();

    REQUIRE(fsize == 2451);

    /* The trailing checksum covers every byte before it. */
    uint32_t stored = (uint32_t)buf[fsize - 4]       |
                      (uint32_t)buf[fsize - 3] << 8  |
                      (uint32_t)buf[fsize - 2] << 16 |
                      (uint32_t)buf[fsize - 1] << 24;
    REQUIRE(stored == croc_checksum(buf, fsize - 4));
    REQUIRE(croc_checksum(buf, fsize) == 51869);
}

TEST_CASE("extract level info", "[map]")
{
    uint16_t level, sublevel;
    int r;

    r = croc_extract_level_info("MP010_00.MAP", &level, &sublevel);
    CHECK(r == 0);
    CHECK(level == 10);
    CHECK(sublevel == 00);

    r = croc_extract_level_info("MP999_99.MAP", &level, &sublevel);
    CHECK(r == 0);
    CHECK(level == 999);
    CHECK(sublevel == 99);

    r = croc_extract_level_info("asdfasd", &level, &sublevel);
    CHECK(r < 0);

    r = croc_extract_level_info("/path/to/MP123_45.MAP", &level, &sublevel);
    CHECK(r == 0);
    CHECK(level == 123);
    CHECK(sublevel == 45);

    r = croc_extract_level_info("/path/to/MPAAA_00.MAP", &level, &sublevel);
    CHECK(r < 0);
}
TEST_CASE("map json rejects out-of-range values", "[map]")
{
    auto parses = [](const cJSON *j) {
        CrocMap map;
        croc_map_init(&map);
        crocmap_ptr holder(&map);
        return croc_map_read_json(j, &map) != nullptr;
    };

    SECTION("width beyond uint16")
    {
        cjson_ptr j = read_json("testdata/MP010_00.json");
        cJSON *w = cJSON_GetObjectItemCaseSensitive(j.get(), "width");
        REQUIRE(w != nullptr);
        w->valuedouble = 70000.0;
        CHECK_FALSE(parses(j.get()));
    }

    SECTION("strat param beyond uint32")
    {
        cjson_ptr j = read_json("testdata/MP010_00.json");
        cJSON *s0 = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j.get(), "strats"), 0);
        REQUIRE(s0 != nullptr);
        cJSON *p0 = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(s0, "params"), 0);
        REQUIRE(p0 != nullptr);
        p0->valuedouble = 4294967296.0;
        CHECK_FALSE(parses(j.get()));
    }

    SECTION("position beyond x1616")
    {
        cjson_ptr j = read_json("testdata/MP010_00.json");
        cJSON *s0 = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j.get(), "strats"), 0);
        REQUIRE(s0 != nullptr);
        cJSON *x = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(s0, "position"), 0);
        REQUIRE(x != nullptr);
        x->valuedouble = 1e30;
        CHECK_FALSE(parses(j.get()));
    }

    SECTION("x1616 upper bound")
    {
        cjson_ptr j = read_json("testdata/MP010_00.json");
        cJSON *s0 = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j.get(), "strats"), 0);
        REQUIRE(s0 != nullptr);
        cJSON *x = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(s0, "position"), 0);
        REQUIRE(x != nullptr);
        x->valuedouble = 32768.0;
        CHECK_FALSE(parses(j.get()));
    }

    SECTION("x1616 lower bound is allowed")
    {
        cjson_ptr j = read_json("testdata/MP010_00.json");
        cJSON *s0 = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j.get(), "strats"), 0);
        REQUIRE(s0 != nullptr);
        cJSON *x = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(s0, "position"), 0);
        REQUIRE(x != nullptr);
        x->valuedouble = -32768.0;
        CHECK(parses(j.get()));
    }

    SECTION("colour beyond uint8")
    {
        cjson_ptr j = read_json("testdata/MP010_00.json");
        cJSON *c = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j.get(), "ambient_colour"), 0);
        REQUIRE(c != nullptr);
        c->valuedouble = 999.0;
        CHECK_FALSE(parses(j.get()));
    }

    SECTION("wrong number of direct lights")
    {
        cjson_ptr j = read_json("testdata/MP010_00.json");
        cJSON *l = cJSON_GetObjectItemCaseSensitive(j.get(), "direct_lights");
        REQUIRE(l != nullptr);
        cJSON_DeleteItemFromArray(l, 2);
        CHECK_FALSE(parses(j.get()));
    }

    SECTION("mapstring too long")
    {
        auto file = read_file("testdata/MP010_00.json");
        std::string text(file.first.get(), file.second);
        const std::string old = "AND SO THE ADVENTURE BEGINS";
        size_t pos = text.find(old);
        REQUIRE(pos != std::string::npos);
        text.replace(pos, old.size(), std::string(300, 'x'));

        cJSON *raw = cJSON_ParseWithLength(text.data(), text.size());
        REQUIRE(raw != nullptr);
        cjson_ptr j(raw);
        CHECK_FALSE(parses(j.get()));
    }
}
