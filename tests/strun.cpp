#include <libcroc.h>
#include <vsclib.h>
#include <vscpplib.hpp>
#include "catch.hpp"

#include <cstring>
#include <cstdint>

static void put_entry(uint8_t *p, const char *name, const char *filename, uint16_t pc, uint16_t unk)
{
    memset(p, 0, CROC_STRUN_ENTRY_SIZE);
    memcpy(p, name, strlen(name));
    memcpy(p + CROC_STRUN_NAME_SIZE, filename, strlen(filename));
    vsc_write_leu16(p + 32, pc);
    vsc_write_leu16(p + 34, unk);
}

TEST_CASE("strun read", "[strun]")
{
    uint8_t buf[4 + 2 * CROC_STRUN_ENTRY_SIZE] = {0};
    size_t  count = 0;

    vsc_write_leu32(buf, sizeof(buf) - 4);
    put_entry(buf + 4, "FIRST", "F1.BIN", 0x1234, 0x5678);
    put_entry(buf + 4 + CROC_STRUN_ENTRY_SIZE, "SECOND", "F2.BIN", 0x0001, 0x0002);

    vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
    REQUIRE(f != nullptr);

    CrocStRunEntry *entries = croc_strun_read(f.get(), &count);
    REQUIRE(entries != nullptr);
    REQUIRE(count == 2);

    CHECK(strcmp(entries[0].name, "FIRST") == 0);
    CHECK(strcmp(entries[0].filename, "F1.BIN") == 0);
    CHECK(entries[0].program_counter == 0x1234);
    CHECK(entries[0].unknown == 0x5678);
    CHECK(strcmp(entries[1].name, "SECOND") == 0);
    CHECK(entries[1].program_counter == 1);

    vsc_free(entries);
}

TEST_CASE("strun rejects a bad size", "[strun]")
{
    uint8_t buf[8] = {0};
    size_t  count  = 0;

    SECTION("not a whole number of entries")
    {
        vsc_write_leu32(buf, 1);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        errno = 0;
        CHECK(croc_strun_read(f.get(), &count) == nullptr);
        CHECK(errno == EINVAL);
    }

    SECTION("larger than the file")
    {
        vsc_write_leu32(buf, CROC_STRUN_ENTRY_SIZE * 4);

        vsc::stdio_ptr f(fmemopen(buf, sizeof(buf), "rb"));
        REQUIRE(f != nullptr);

        errno = 0;
        CHECK(croc_strun_read(f.get(), &count) == nullptr);
        CHECK(errno == EIO);
    }
}
