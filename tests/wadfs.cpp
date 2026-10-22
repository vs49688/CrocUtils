#include <libcroc.h>
#include <vsclib.h>
#include <vscpplib.hpp>
#include "catch.hpp"

#include <cstdio>
#include <cstring>

static const char *IDX_PATH = "testdata/wadfs_test.idx";
static const char *WAD_PATH = "testdata/wadfs_test.wad";

static void put_file(const char *path, const void *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    REQUIRE(f != nullptr);
    if(size > 0)
        REQUIRE(fwrite(data, size, 1, f) == 1);
    fclose(f);
}

static void remove_files()
{
    remove(IDX_PATH);
    remove(WAD_PATH);
}

TEST_CASE("wadfs open, load and close", "[wad]")
{
    const char idx[] =
        "A.BIN,0,4,4,u\n"
        "B.BIN,4,2,6,b\n"
        "W.BIN,6,3,3,w\n"
        "O.BIN,9,2,3,b\n"
        "M.BIN,11,2,4,u\n";

    const uint8_t wad[] = {
        'A', 'B', 'C', 'D',          /* A.BIN */
        3, 'y',                      /* B.BIN: six copies of 'y' */
        0, 0x34, 0x12,               /* W.BIN: two words, declared as 3 bytes */
        0, 'z',                      /* O.BIN: three copies of 'z' */
        'X', 'Y',                    /* M.BIN: sizes disagree */
    };

    remove_files();
    put_file(IDX_PATH, idx, sizeof(idx) - 1);
    put_file(WAD_PATH, wad, sizeof(wad));

    CrocWadFs *fs = nullptr;
    REQUIRE(croc_wadfs_open(&fs, "testdata/wadfs_test") == 0);
    REQUIRE(fs != nullptr);

    SECTION("uncompressed entry")
    {
        void               *data = nullptr;
        const CrocWadEntry *entry = nullptr;

        REQUIRE(croc_wadfs_load(fs, "A.BIN", &data, &entry) == 0);
        REQUIRE(entry != nullptr);
        CHECK(entry->uncompressed_size == 4);
        CHECK(memcmp(data, "ABCD", 4) == 0);
        vsc_free(data);
    }

    SECTION("byte RLE entry")
    {
        void               *data = nullptr;
        const CrocWadEntry *entry = nullptr;

        REQUIRE(croc_wadfs_load(fs, "B.BIN", &data, &entry) == 0);
        REQUIRE(entry != nullptr);
        CHECK(entry->uncompressed_size == 6);
        CHECK(memcmp(data, "yyyyyy", 6) == 0);
        vsc_free(data);
    }

    SECTION("odd-sized word RLE entry keeps its decoded word")
    {
        void               *data = nullptr;
        const CrocWadEntry *entry = nullptr;

        REQUIRE(croc_wadfs_load(fs, "W.BIN", &data, &entry) == 0);
        REQUIRE(entry != nullptr);
        CHECK(entry->uncompressed_size == 3);
        CHECK(vsc_read_leu16((const uint8_t *)data + 0) == 0x1234);
        CHECK(vsc_read_leu16((const uint8_t *)data + 2) == 0x1234);
        vsc_free(data);
    }

    SECTION("odd-sized byte RLE entry")
    {
        void               *data = nullptr;
        const CrocWadEntry *entry = nullptr;

        REQUIRE(croc_wadfs_load(fs, "O.BIN", &data, &entry) == 0);
        REQUIRE(entry != nullptr);
        CHECK(entry->uncompressed_size == 3);
        CHECK(memcmp(data, "zzz", 3) == 0);
        vsc_free(data);
    }

    SECTION("uncompressed entry whose sizes disagree")
    {
        void *data = nullptr;

        CHECK(croc_wadfs_load(fs, "M.BIN", &data, nullptr) == VSC_ERROR(EINVAL));
    }

    SECTION("missing entry")
    {
        void *data = nullptr;

        CHECK(croc_wadfs_load(fs, "NOPE.BIN", &data, nullptr) == VSC_ERROR(ENOENT));
        CHECK(data == nullptr);
    }

    croc_wadfs_close(fs);
    remove_files();
}

TEST_CASE("wadfs rejects a missing data file", "[wad]")
{
    const char idx[] = "A.BIN,0,4,4,u\n";

    remove_files();
    put_file(IDX_PATH, idx, sizeof(idx) - 1);

    CrocWadFs *fs = nullptr;
    CHECK(croc_wadfs_open(&fs, "testdata/wadfs_test") < 0);
    CHECK(fs == nullptr);

    remove_files();
}

TEST_CASE("wadfs handles an empty index", "[wad]")
{
    remove_files();
    put_file(IDX_PATH, "", 0);
    put_file(WAD_PATH, "", 0);

    CrocWadFs *fs = nullptr;
    REQUIRE(croc_wadfs_open(&fs, "testdata/wadfs_test") == 0);
    REQUIRE(fs != nullptr);
    CHECK(fs->num_entries == 0);
    CHECK(fs->entries == nullptr);

    void *data = nullptr;
    CHECK(croc_wadfs_load(fs, "ANY.BIN", &data, nullptr) == VSC_ERROR(ENOENT));

    croc_wadfs_close(fs);
    remove_files();
}
