#include <libcroc.h>
#include <vector>
#include <cstring>
#include <vscpplib.hpp>
#include "catch.hpp"

bool operator==(const CrocDirEntry& a, const CrocDirEntry& b) noexcept
{
    return memcmp(a.name, b.name, sizeof(a.name)) == 0 &&
           a.size == b.size &&
           a.restart == b.restart &&
           a.offset == b.offset &&
           a.usage == b.usage;
}

TEST_CASE("directory read/write", "[directory]")
{
    uint8_t buf[1024];

    std::vector<CrocDirEntry> directory{
        {
            CrocDirEntry{"BIGFILE.BIN", 0xFEFEFE, 0xAA, 0, 42154},
            CrocDirEntry{"EMPTY.TXT", 0, 0, 0xFEFEFE, 0},
        }};

    vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "wb"));
    REQUIRE(f != nullptr);

    int r = croc_dir_write(f.get(), directory.data(), directory.size(), 0);
    REQUIRE(r == 0);
    size_t fsize = (size_t)vsc_ftello(f.get());
    f.reset();

    /* The writer appends the byte sum of everything before it. */
    REQUIRE(fsize == 4 + directory.size() * CROC_DIRENTRY_SIZE + 4);

    uint32_t stored = (uint32_t)buf[fsize - 4]       |
                      (uint32_t)buf[fsize - 3] << 8  |
                      (uint32_t)buf[fsize - 2] << 16 |
                      (uint32_t)buf[fsize - 1] << 24;
    CHECK(stored == croc_checksum(buf, fsize - 4));

    f.reset(fmemopen(buf, fsize, "rb"));
    REQUIRE(f != nullptr);

    CrocDirEntry               *entries;
    size_t                     nentries;
    int                        old;

    r = croc_dir_read(f.get(), &entries, &nentries, &old);
    REQUIRE(r == 0);
    REQUIRE(entries != nullptr);
    REQUIRE(f != nullptr);
    vsc::vsc_ptr<CrocDirEntry> _entries(entries);

    CHECK(nentries == 2);
    CHECK(old == 0);
    CHECK(entries[0] == directory[0]);
    CHECK(entries[1] == directory[1]);
}

TEST_CASE("directory old-style and trailing checksum", "[directory]")
{
    SECTION("byte-size header with sector offsets")
    {
        uint8_t buf[4 + 3 * 24 + 4] = {0};

        vsc_write_leu32(buf, 3 * 24);

        for(int i = 0; i < 3; ++i) {
            uint8_t        *e = buf + 4 + i * 24;
            const uint32_t  sr = 10;

            e[0] = (uint8_t)('A' + i);
            vsc_write_leu32(e + 12, sr);
            vsc_write_leu32(e + 16, (uint32_t)(i * 7));
            vsc_write_leu32(e + 20, (uint32_t)(100 + i));
        }

        uint32_t ck = 0;
        croc_checksum_append(&ck, buf, 4 + 3 * 24);
        vsc_write_leu32(buf + 4 + 3 * 24, ck);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 0;
        int           old = -1;

        REQUIRE(croc_dir_read(f.get(), &entries, &nentries, &old) == 0);
        vsc::vsc_ptr<CrocDirEntry> holder(entries);
        REQUIRE(nentries == 3);
        CHECK(old == 1);
        CHECK(strcmp(entries[0].name, "A") == 0);
        CHECK(entries[0].size == 10);
        CHECK(entries[0].offset == 0);
        CHECK(entries[1].offset == 7 * CROC_DIRENTRY_SECTOR_SIZE);
        CHECK(entries[2].usage == 102);
    }

    SECTION("entry count without a trailing checksum")
    {
        uint8_t buf[4 + 2 * 24] = {0};

        vsc_write_leu32(buf, 2);
        buf[4]  = 'X';
        buf[28] = 'Y';

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 0;
        int           old = -1;

        REQUIRE(croc_dir_read(f.get(), &entries, &nentries, &old) == 0);
        vsc::vsc_ptr<CrocDirEntry> holder(entries);
        REQUIRE(nentries == 2);
        CHECK(old == 0);
        CHECK(strcmp(entries[0].name, "X") == 0);
        CHECK(strcmp(entries[1].name, "Y") == 0);
    }

    SECTION("header that matches neither layout")
    {
        uint8_t buf[4 + 5] = {0};

        vsc_write_leu32(buf, 12345);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 0;

        CHECK(croc_dir_read(f.get(), &entries, &nentries, nullptr) == VSC_ERROR(EINVAL));
        CHECK(entries == nullptr);
    }
}

TEST_CASE("directory tolerates padding and empty tables", "[directory]")
{
    SECTION("padded new-style")
    {
        uint8_t buf[4 + 2 * 24 + 4 + 16] = {0};

        vsc_write_leu32(buf, 2);
        buf[4]  = 'X';
        buf[28] = 'Y';
        vsc_write_leu32(buf + 4 + 12, 5);  /* entry X size */
        vsc_write_leu32(buf + 28 + 16, 7); /* entry Y byte offset */

        uint32_t ck = 0;
        croc_checksum_append(&ck, buf, 4 + 2 * 24);
        vsc_write_leu32(buf + 4 + 2 * 24, ck);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 0;
        int           old = -1;

        REQUIRE(croc_dir_read(f.get(), &entries, &nentries, &old) == 0);
        vsc::vsc_ptr<CrocDirEntry> holder(entries);
        REQUIRE(nentries == 2);
        CHECK(old == 0);
    }

    SECTION("padded old-style")
    {
        uint8_t buf[4 + 2 * 24 + 4 + 16] = {0};

        vsc_write_leu32(buf, 2 * 24);
        buf[4]  = 'X';
        buf[28] = 'Y';
        vsc_write_leu32(buf + 4 + 12, 5);  /* entry X size */
        vsc_write_leu32(buf + 4 + 16, 3);  /* sector offset for entry X */
        vsc_write_leu32(buf + 28 + 16, 1); /* sector offset for entry Y */

        uint32_t ck = 0;
        croc_checksum_append(&ck, buf, 4 + 2 * 24);
        vsc_write_leu32(buf + 4 + 2 * 24, ck);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 0;
        int           old = -1;

        REQUIRE(croc_dir_read(f.get(), &entries, &nentries, &old) == 0);
        vsc::vsc_ptr<CrocDirEntry> holder(entries);
        REQUIRE(nentries == 2);
        CHECK(old == 1);
        CHECK(entries[0].offset == 3 * CROC_DIRENTRY_SECTOR_SIZE);
    }

    SECTION("sector-padded old-style")
    {
        uint8_t buf[4 + 2 * 24 + 4 + 2048] = {0};

        vsc_write_leu32(buf, 2 * 24);
        buf[4]  = 'X';
        buf[28] = 'Y';
        vsc_write_leu32(buf + 4 + 12, 5);  /* entry X size */
        vsc_write_leu32(buf + 4 + 16, 1);  /* entry X lives at sector 1 */
        vsc_write_leu32(buf + 28 + 16, 1); /* entry Y lives at sector 1 */

        uint32_t ck = 0;
        croc_checksum_append(&ck, buf, 4 + 2 * 24);
        vsc_write_leu32(buf + 4 + 2 * 24, ck);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 0;
        int           old = -1;

        REQUIRE(croc_dir_read(f.get(), &entries, &nentries, &old) == 0);
        vsc::vsc_ptr<CrocDirEntry> holder(entries);
        REQUIRE(nentries == 2);
        CHECK(old == 1);
        CHECK(entries[0].offset == CROC_DIRENTRY_SECTOR_SIZE);
    }

    SECTION("sector-padded new-style stays new-style")
    {
        uint8_t buf[4 + 2 * 24 + 4 + 2048] = {0};

        vsc_write_leu32(buf, 2);
        buf[4]  = 'X';
        buf[28] = 'Y';
        vsc_write_leu32(buf + 4 + 12, 5);  /* entry X size */
        vsc_write_leu32(buf + 4 + 16, 7);  /* byte offset for entry X */
        vsc_write_leu32(buf + 28 + 16, 9); /* byte offset for entry Y */

        uint32_t ck = 0;
        croc_checksum_append(&ck, buf, 4 + 2 * 24);
        vsc_write_leu32(buf + 4 + 2 * 24, ck);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 0;
        int           old = -1;

        REQUIRE(croc_dir_read(f.get(), &entries, &nentries, &old) == 0);
        vsc::vsc_ptr<CrocDirEntry> holder(entries);
        REQUIRE(nentries == 2);
        CHECK(old == 0);
        CHECK(entries[0].offset == 7);
    }

    SECTION("header-only empty directory")
    {
        uint8_t buf[4] = {0};

        vsc_write_leu32(buf, 0);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        CrocDirEntry *entries = nullptr;
        size_t        nentries = 1;
        int           old = -1;

        REQUIRE(croc_dir_read(f.get(), &entries, &nentries, &old) == 0);
        CHECK(nentries == 0);
        CHECK(entries == nullptr);
    }
}
