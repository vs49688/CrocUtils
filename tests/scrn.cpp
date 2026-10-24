#include <libcroc.h>
#include <vsclib.h>
#include <vscpplib.hpp>
#include "catch.hpp"

#include <cstring>
#include <vector>

namespace {

struct ScrnBuf
{
    std::vector<uint8_t> b;

    void u16(uint16_t v) { uint8_t t[2]; vsc_write_beu16(t, v); b.insert(b.end(), t, t + 2); }
};

std::vector<uint8_t> build_scrn(uint16_t a, uint16_t h, uint16_t cells)
{
    ScrnBuf m;

    m.b.insert(m.b.end(), {'S', 'C', 'R', 'N'});
    m.u16(a);
    m.u16(h);
    m.u16(cells);
    m.u16(CROC_SCRN_CELL_SIZE);
    m.u16(1);
    m.u16(0);

    /* Plane: red, green, blue, black. */
    m.u16(0x7c00);
    m.u16(0x03e0);
    m.u16(0x001f);
    m.u16(0x0000);

    /* One cell: top-left red, everything else zero. */
    m.u16(0x7c00);
    for(int i = 1; i < 64; ++i)
        m.u16(0);

    return m.b;
}

/* A SCRN of the given dimensions and cell count, with a zeroed plane. */
std::vector<uint8_t> build_empty_scrn(uint16_t w, uint16_t h, uint16_t cells)
{
    ScrnBuf m;

    m.b.insert(m.b.end(), {'S', 'C', 'R', 'N'});
    m.u16(w);
    m.u16(h);
    m.u16(cells);
    m.u16(CROC_SCRN_CELL_SIZE);
    m.u16(1);
    m.u16(0);

    for(size_t i = 0; i < (size_t)w * h; ++i)
        m.u16(0);

    for(size_t i = 0; i < (size_t)cells * CROC_SCRN_CELL_SIZE / 2; ++i)
        m.u16(0);

    return m.b;
}

void require_scrn_rejected(std::vector<uint8_t>& file)
{
    vsc::stdio_ptr f(fmemopen(file.data(), file.size(), "rb"));
    REQUIRE(f != nullptr);

    CrocScrn *s = nullptr;
    CHECK(croc_scrn_read(f.get(), &s) == VSC_ERROR(EINVAL));
    CHECK(s == nullptr);
}

} /* namespace */

TEST_CASE("scrn read", "[scrn]")
{
    std::vector<uint8_t> file = build_scrn(2, 2, 1);

    vsc::stdio_ptr f(fmemopen(file.data(), file.size(), "rb"));
    REQUIRE(f != nullptr);

    CrocScrn *s = nullptr;
    REQUIRE(croc_scrn_read(f.get(), &s) == 0);
    REQUIRE(s != nullptr);

    CHECK(s->width == 2);
    CHECK(s->height == 2);
    CHECK(s->num_cells == 1);
    CHECK(s->cell_size == CROC_SCRN_CELL_SIZE);

    CrocColour c = croc_scrn_plane_pixel(s, 0, 0);
    CHECK(c.r == 255);
    CHECK(c.g == 0);
    CHECK(c.b == 0);

    c = croc_scrn_plane_pixel(s, 1, 0);
    CHECK(c.r == 0);
    CHECK(c.g == 255);
    CHECK(c.b == 0);

    c = croc_scrn_plane_pixel(s, 0, 1);
    CHECK(c.r == 0);
    CHECK(c.g == 0);
    CHECK(c.b == 255);

    c = croc_scrn_cell_pixel(s, 0, 0, 0);
    CHECK(c.r == 255);
    CHECK(c.pad == 255);

    c = croc_scrn_cell_pixel(s, 0, 1, 0);
    CHECK(c.r == 0);
    CHECK(c.pad == 0);

    croc_scrn_free(s);
}

TEST_CASE("scrn rejects bad input", "[scrn]")
{
    SECTION("bad magic")
    {
        std::vector<uint8_t> file = build_scrn(2, 2, 1);
        file[0] = 'X';

        vsc::stdio_ptr f(fmemopen(file.data(), file.size(), "rb"));
        REQUIRE(f != nullptr);

        CrocScrn *s = nullptr;
        CHECK(croc_scrn_read(f.get(), &s) == VSC_ERROR(EINVAL));
        CHECK(s == nullptr);
    }

    SECTION("size formula does not hold")
    {
        std::vector<uint8_t> file = build_scrn(2, 2, 1);
        file.pop_back();

        vsc::stdio_ptr f(fmemopen(file.data(), file.size(), "rb"));
        REQUIRE(f != nullptr);

        CrocScrn *s = nullptr;
        CHECK(croc_scrn_read(f.get(), &s) == VSC_ERROR(EINVAL));
        CHECK(s == nullptr);
    }
}

TEST_CASE("scrn rejects a plane with no pixels", "[scrn]")
{
    /* Both files satisfy the documented size formula: 16 + 2 * 0 * 1 + 0. */
    SECTION("zero width")
    {
        std::vector<uint8_t> file = build_empty_scrn(0, 1, 0);
        require_scrn_rejected(file);
    }

    SECTION("zero height")
    {
        std::vector<uint8_t> file = build_empty_scrn(1, 0, 0);
        require_scrn_rejected(file);
    }
}
