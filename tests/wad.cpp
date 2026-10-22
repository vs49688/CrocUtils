#include <libcroc.h>
#include <vsclib.h>
#include <vscpplib.hpp>
#include "catch.hpp"

#include <cstring>
#include <cstdint>

static int parse_index(const char *text, CrocWadEntry **entries, size_t *count)
{
    vsc::stdio_ptr f(fmemopen(const_cast<char *>(text), strlen(text), "rb"));
    REQUIRE(f != nullptr);
    return croc_wad_read_index(f.get(), entries, count);
}

TEST_CASE("wad index parse", "[wad]")
{
    CrocWadEntry *entries = nullptr;
    size_t        count   = 0;

    SECTION("two entries")
    {
        REQUIRE(parse_index("A.BIN,0,4,4,u\nB.BIN,4,2,8,w\n", &entries, &count) == 0);
        REQUIRE(count == 2);
        CHECK(strcmp(entries[0].filename, "A.BIN") == 0);
        CHECK(entries[0].offset == 0);
        CHECK(entries[0].compressed_size == 4);
        CHECK(entries[0].uncompressed_size == 4);
        CHECK(entries[0].rle_type == CROC_WAD_RLE_NONE);
        CHECK(strcmp(entries[1].filename, "B.BIN") == 0);
        CHECK(entries[1].rle_type == CROC_WAD_RLE_WORD);
        croc_wad_free_index(entries, count);
    }

    SECTION("no trailing newline")
    {
        REQUIRE(parse_index("A.BIN,0,4,4,u\nB.BIN,4,2,8,w", &entries, &count) == 0);
        REQUIRE(count == 2);
        CHECK(strcmp(entries[1].filename, "B.BIN") == 0);
        croc_wad_free_index(entries, count);
    }

    SECTION("empty file")
    {
        REQUIRE(parse_index("", &entries, &count) == 0);
        CHECK(count == 0);
        CHECK(entries == nullptr);
    }

    SECTION("malformed lines are refused")
    {
        const char *bad[] = {
            "A.BIN,0,4,4\n",              /* too few fields */
            "A.BIN,0,4,4,u,x\n",          /* too many fields */
            "A.BIN,0,4,,u\n",             /* empty numeric field */
            "A.BIN,0,4294967296,4,u\n",   /* overflow */
            "A.BIN,-1,4,4,u\n",           /* negative */
            "A.BIN,0x10,4,4,u\n",         /* non-decimal */
            "A.BIN,0,4,4,q\n",            /* unknown RLE type */
            "A.BIN,0,4,4,uu\n",           /* RLE field too long */
            "A.BIN,0,4,4,u\r\r\n",        /* only one CR is trimmed */
        };

        for(const char *text : bad) {
            INFO(text);
            entries = nullptr;
            count   = 0;
            CHECK(parse_index(text, &entries, &count) == VSC_ERROR(EINVAL));
            CHECK(entries == nullptr);
        }
    }
}

TEST_CASE("wad RLE decompress", "[wad]")
{
    SECTION("byte literal run")
    {
        const int8_t src[] = {-3, 'a', 'b', 'c'};
        char out[3] = {0};

        REQUIRE(croc_wad_decompressb(out, src, sizeof(src), sizeof(out)) == 0);
        CHECK(memcmp(out, "abc", 3) == 0);
    }

    SECTION("byte repeated run")
    {
        const int8_t src[] = {0, 'x'};
        char out[3] = {0};

        REQUIRE(croc_wad_decompressb(out, src, sizeof(src), sizeof(out)) == 0);
        CHECK(memcmp(out, "xxx", 3) == 0);
    }

    SECTION("word literal run")
    {
        const int8_t src[] = {-2, 0x34, 0x12, 0x78, 0x56};
        uint8_t out[4] = {0};

        REQUIRE(croc_wad_decompressw(out, src, sizeof(src), sizeof(out)) == 0);
        CHECK(vsc_read_leu16(out + 0) == 0x1234);
        CHECK(vsc_read_leu16(out + 2) == 0x5678);
    }

    SECTION("word repeated run")
    {
        const int8_t src[] = {0, 0x34, 0x12};
        uint8_t out[4] = {0};

        REQUIRE(croc_wad_decompressw(out, src, sizeof(src), sizeof(out)) == 0);
        CHECK(vsc_read_leu16(out + 0) == 0x1234);
        CHECK(vsc_read_leu16(out + 2) == 0x1234);
    }

    SECTION("truncated literal is refused")
    {
        const int8_t src[] = {-5, 'a'};
        char out[5] = {0};

        CHECK(croc_wad_decompressb(out, src, sizeof(src), sizeof(out)) == VSC_ERROR(EIO));
    }

    SECTION("run past the output is refused")
    {
        const int8_t src[] = {5, 'x'};
        char out[3] = {0};

        CHECK(croc_wad_decompressb(out, src, sizeof(src), sizeof(out)) == VSC_ERROR(ERANGE));
    }

    SECTION("short output is refused")
    {
        const int8_t src[] = {-2, 'a', 'b'};
        char out[4] = {0};

        CHECK(croc_wad_decompressb(out, src, sizeof(src), sizeof(out)) == VSC_ERROR(EIO));
    }

    SECTION("odd word size is refused")
    {
        const int8_t src[] = {0, 0x00, 0x00};
        uint8_t out[3] = {0};

        CHECK(croc_wad_decompressw(out, src, sizeof(src), sizeof(out)) == VSC_ERROR(EINVAL));
    }
}
