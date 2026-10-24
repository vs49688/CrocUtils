#include <libcroc.h>
#include <vsclib.h>
#include <vscpplib.hpp>
#include "catch.hpp"
#include "utils.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <vector>

struct croctpage_deleter {
    using pointer = CrocTPage *;

    void operator()(pointer p) const noexcept
    { croc_tpage_free(p); }
};

using croctpage_ptr = std::unique_ptr<CrocTPage, croctpage_deleter>;

namespace {

constexpr size_t header_size      = 15;
constexpr size_t retail_rect_size = 12;
constexpr size_t early_rect_size  = 14;

/* A byte-sum checksum trails the page data. */
constexpr size_t checksum_size = 4;

/*
 * A type-5 TPage with no extra block: a 15-byte header, the rectangle table,
 * uncompressed 0x20000-byte pages and the trailing checksum.
 */
class tpage_builder
{
public:
    explicit tpage_builder(size_t rect_size, size_t rect_count = 2, size_t page_count = 1)
        : rect_size_(rect_size)
        , rect_count_(rect_count)
        , rect_off_(header_size)
        , buf_(header_size + rect_count * rect_size + page_count * CROC_TPAGE_PAGE_SIZE + checksum_size, 0)
    {
        vsc_write_leu32(buf_.data(), (uint32_t)(buf_.size() - 8));
        vsc_write_leu16(buf_.data() + 4, 5);
        /* No extra block, no unknown blocks, no animations. */
        buf_[6] = 0;
        vsc_write_leu16(buf_.data() + 7, (uint16_t)rect_count);
        vsc_write_leu16(buf_.data() + 9, (uint16_t)page_count);
    }

    uint8_t *page(size_t index = 0)
    { return buf_.data() + rect_off_ + rect_count_ * rect_size_ + index * CROC_TPAGE_PAGE_SIZE; }

    void set_halfword(size_t index, uint16_t value)
    { vsc_write_leu16(page() + index * 2, value); }

    void set_rect(size_t index, uint8_t texpage, uint8_t colors, uint8_t clut_y,
                  const uint8_t uv[8])
    {
        uint8_t *e = buf_.data() + rect_off_ + index * rect_size_;

        if(rect_size_ == retail_rect_size) {
            e[0] = texpage;
            e[1] = colors;
            e[2] = clut_y;
            e[3] = 0;
            memcpy(e + 4, uv, 8);
        } else {
            memset(e, 0, 6);
            memcpy(e + 6, uv, 8);
        }
    }

    std::vector<uint8_t> finish()
    {
        vsc_write_leu32(buf_.data() + buf_.size() - checksum_size,
                        croc_checksum(buf_.data(), buf_.size() - checksum_size));
        return buf_;
    }

private:
    size_t               rect_size_;
    size_t               rect_count_;
    size_t               rect_off_;
    std::vector<uint8_t> buf_;
};

croctpage_ptr read_tpage(std::vector<uint8_t>& buf)
{
    vsc::stdio_ptr f(fmemopen(buf.data(), buf.size(), "rb"));
    REQUIRE(f != nullptr);

    CrocTPage *t = nullptr;
    REQUIRE(croc_tpage_read(f.get(), &t) == 0);
    REQUIRE(t != nullptr);
    return croctpage_ptr(t);
}

static void require_tpage_rejected(std::vector<uint8_t>& buf)
{
    vsc::stdio_ptr f(fmemopen(buf.data(), buf.size(), "rb"));
    REQUIRE(f != nullptr);

    CrocTPage *t = nullptr;
    CHECK(croc_tpage_read(f.get(), &t) < 0);
    CHECK(t == nullptr);
}

struct crafted_rect {
    uint8_t texpage, colors, clut_y;
    std::array<uint8_t, 8> uv;
};

/*
 * Assemble a type-6 container: the type-5-style header, a rectangle table, a
 * u32 compressed size per page and the trailing checksum.
 */
std::vector<uint8_t> build_type6_tpage(const std::vector<crafted_rect>& rects,
                                       const std::vector<std::vector<uint8_t>>& pages,
                                       size_t rect_size)
{
    std::vector<uint8_t> buf(header_size, 0);

    vsc_write_leu16(buf.data() + 4, 6);
    vsc_write_leu16(buf.data() + 7, (uint16_t)rects.size());
    vsc_write_leu16(buf.data() + 9, (uint16_t)pages.size());

    buf.resize(header_size + rects.size() * rect_size, 0);
    for(size_t i = 0; i < rects.size(); ++i) {
        uint8_t *e = buf.data() + header_size + i * rect_size;

        if(rect_size == retail_rect_size) {
            e[0] = rects[i].texpage;
            e[1] = rects[i].colors;
            e[2] = rects[i].clut_y;
            e[3] = 0;
            memcpy(e + 4, rects[i].uv.data(), 8);
        } else {
            memcpy(e + 6, rects[i].uv.data(), 8);
        }
    }

    for(const auto& page : pages) {
        size_t off = buf.size();

        buf.resize(off + 4 + page.size(), 0);
        vsc_write_leu32(buf.data() + off, (uint32_t)page.size());
        memcpy(buf.data() + off + 4, page.data(), page.size());
    }

    buf.resize(buf.size() + checksum_size, 0);
    vsc_write_leu32(buf.data() + buf.size() - checksum_size,
                    croc_checksum(buf.data(), buf.size() - checksum_size));
    return buf;
}

/* Encode a complete page as copy runs of at most 0x10000 bytes each. */
std::vector<uint8_t> rle16_copy_page(const std::vector<uint8_t>& page)
{
    std::vector<uint8_t> out;
    size_t               off = 0;

    REQUIRE(page.size() % 2 == 0);

    while(off < page.size()) {
        size_t chunk = std::min<size_t>(page.size() - off, 0x10000);
        uint8_t hdr[2];

        vsc_write_leu16(hdr, (uint16_t)(0x8000 | (chunk / 2 - 1)));
        out.insert(out.end(), hdr, hdr + sizeof(hdr));
        out.insert(out.end(), page.begin() + (std::ptrdiff_t)off,
                   page.begin() + (std::ptrdiff_t)(off + chunk));
        off += chunk;
    }

    return out;
}

class rle16_builder
{
public:
    void fill(uint16_t value, size_t count)
    {
        REQUIRE((count >= 1 && count <= 0x8000));
        append16((uint16_t)(count - 1));
        append16(value);
    }

    void copy(const std::vector<uint8_t>& data)
    {
        REQUIRE((data.size() >= 2 && data.size() <= 0x10000 && data.size() % 2 == 0));
        append16((uint16_t)(0x8000 | (data.size() / 2 - 1)));
        buf_.insert(buf_.end(), data.begin(), data.end());
    }

    std::vector<uint8_t> finish()
    { return buf_; }

private:
    void append16(uint16_t v)
    {
        uint8_t b[2];

        vsc_write_leu16(b, v);
        buf_.insert(buf_.end(), b, b + sizeof(b));
    }

    std::vector<uint8_t> buf_;
};

} /* namespace */

TEST_CASE("tpage read", "[tpage]")
{
    SECTION("retail layout reads 8bpp, 4bpp and 16bpp rectangles")
    {
        /* BL, BR, TL, TR in pixels; the rectangle is width x height inclusive. */
        const uint8_t rect8[8]  = {0, 0, 3, 0, 0, 1, 3, 1};
        const uint8_t rect4[8]  = {8, 0, 15, 0, 8, 0, 15, 0};
        const uint8_t rect16[8] = {4, 2, 6, 2, 4, 2, 6, 2};

        tpage_builder b(retail_rect_size, 3);

        /* rect 0: 8bpp, texpage 1 selects halfword x offset 64, CLUT row 3. */
        b.set_rect(0, 1, 0x01, 3, rect8);
        /* rect 1: 4bpp, texpage 0, CLUT row 5. */
        b.set_rect(1, 0, 0x00, 5, rect4);
        /* rect 2: 16bpp, texpage 2 selects halfword x offset 128. */
        b.set_rect(2, 2, 0x02, 0, rect16);

        /* rect 0 texels: rows 0 and 1 at halfwords 64..65 and 320..321. */
        b.set_halfword(64, 0x0201);
        b.set_halfword(65, 0x0403);
        b.set_halfword(320, 0x0001); /* u1 uses index 0 */
        b.set_halfword(321, 0x0403);

        /* rect 0 palette row 3. */
        b.set_halfword(3 * 256 + 0, 0x7fff); /* white, used by index 0 */
        b.set_halfword(3 * 256 + 1, 0x001f); /* red   */
        b.set_halfword(3 * 256 + 2, 0x03e0); /* green */
        b.set_halfword(3 * 256 + 3, 0x7c00); /* blue  */
        b.set_halfword(3 * 256 + 4, 0x0000); /* transparent */

        /* rect 1 nibbles: halfwords 2 and 3 hold indices 0..7. */
        b.set_halfword(2, 0x3210);
        b.set_halfword(3, 0x7654);

        b.set_halfword(5 * 256 + 0, 0x001f); /* red   */
        b.set_halfword(5 * 256 + 1, 0x03e0); /* green */
        b.set_halfword(5 * 256 + 2, 0x7c00); /* blue  */
        b.set_halfword(5 * 256 + 3, 0x7fff); /* white */
        b.set_halfword(5 * 256 + 4, 0x0000); /* transparent */
        b.set_halfword(5 * 256 + 5, 0x001f); /* red   */
        b.set_halfword(5 * 256 + 6, 0x7fff); /* white */
        b.set_halfword(5 * 256 + 7, 0x03e0); /* green */

        /* rect 2: 16bpp values at halfwords 2*256 + 128 + 4..6. */
        b.set_halfword(2 * 256 + 128 + 4, 0x7fff);
        b.set_halfword(2 * 256 + 128 + 5, 0x1234);
        b.set_halfword(2 * 256 + 128 + 6, 0x0000);

        std::vector<uint8_t> buf = b.finish();
        croctpage_ptr        t   = read_tpage(buf);

        CHECK(t->type == 5);
        CHECK(t->num_rects == 3);
        CHECK(t->num_pages == 1);
        CHECK(t->rect_size == retail_rect_size);
        CHECK(t->early == 0);
        CHECK(t->checksum == croc_checksum(buf.data(), buf.size() - checksum_size));

        const CrocTPageRect *r = t->rects + 0;
        CHECK(r->texpage == 1);
        CHECK(r->colors == 0x01);
        CHECK(r->clut_y == 3);
        CHECK(r->depth == 8);
        CHECK(r->u0 == 0);
        CHECK(r->v0 == 0);
        CHECK(r->u1 == 3);
        CHECK(r->v1 == 1);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 4);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 2);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 0);
        CHECK(c.b == 0);
        CHECK(c.pad == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 1, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 255);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 2, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 3, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 0);
        CHECK(c.pad == 0);

        /* Index 0 is opaque when its palette value is non-zero. */
        c = croc_tpage_rect_pixel(t.get(), r, 1, 1);
        CHECK(c.r == 255);
        CHECK(c.g == 255);
        CHECK(c.b == 255);
        CHECK(c.pad == 255);

        r = t->rects + 1;
        CHECK(r->depth == 4);
        CHECK(r->clut_y == 5);
        CHECK(r->u0 == 8);
        CHECK(r->u1 == 15);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 8);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 1);

        c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 0);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 1, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 255);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 2, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 3, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 255);
        CHECK(c.b == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 4, 0);
        CHECK(c.pad == 0);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 5, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 0);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 6, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 255);
        CHECK(c.b == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 7, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 255);
        CHECK(c.b == 0);

        r = t->rects + 2;
        CHECK(r->depth == 16);
        CHECK(r->u0 == 4);
        CHECK(r->v0 == 2);
        CHECK(r->u1 == 6);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 3);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 1);

        c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 255);
        CHECK(c.b == 255);
        CHECK(c.pad == 255);

        /* 0x1234 = BGR555 (4,17,20). */
        c = croc_tpage_rect_pixel(t.get(), r, 1, 0);
        CHECK(c.r == 165);
        CHECK(c.g == 140);
        CHECK(c.b == 33);
        CHECK(c.pad == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 2, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 0);
        CHECK(c.pad == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 3, 0);
        CHECK(c.pad == 0);
    }

    SECTION("early layout parses without a prefix or CLUT")
    {
        const uint8_t rect0[8] = {0, 0, 1, 0, 0, 1, 1, 1};
        const uint8_t rect1[8] = {4, 4, 5, 4, 4, 5, 5, 5};

        tpage_builder b(early_rect_size);
        b.set_rect(0, 0, 0, 0, rect0);
        b.set_rect(1, 0, 0, 0, rect1);

        /* Without a palette the texel index is the grey level. */
        b.page()[0]              = 0x40;
        b.page()[512]            = 0x80;
        b.page()[512 + 4]        = 0x20;

        std::vector<uint8_t> buf = b.finish();
        croctpage_ptr        t   = read_tpage(buf);

        CHECK(t->type == 5);
        CHECK(t->num_rects == 2);
        CHECK(t->rect_size == early_rect_size);
        CHECK(t->early == 1);

        const CrocTPageRect *r = t->rects + 0;
        CHECK(r->texpage == 0);
        CHECK(r->colors == 0);
        CHECK(r->clut_y == 0);
        CHECK(r->depth == 8);
        CHECK(r->u0 == 0);
        CHECK(r->v0 == 0);
        CHECK(r->u1 == 1);
        CHECK(r->v1 == 1);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 2);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 2);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 0x40);
        CHECK(c.g == 0x40);
        CHECK(c.b == 0x40);
        CHECK(c.pad == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 0, 1);
        CHECK(c.r == 0x80);
        CHECK(c.g == 0x80);
        CHECK(c.b == 0x80);
    }
}

TEST_CASE("tpage write json", "[tpage]")
{
    const uint8_t rect0[8] = {0, 0, 3, 0, 0, 1, 3, 1};
    const uint8_t rect1[8] = {8, 0, 15, 0, 8, 0, 15, 0};

    tpage_builder b(retail_rect_size);
    b.set_rect(0, 1, 0x01, 3, rect0);
    b.set_rect(1, 0, 0x00, 5, rect1);

    std::vector<uint8_t> buf = b.finish();
    croctpage_ptr        t   = read_tpage(buf);

    cjson_ptr j(croc_tpage_write_json(t.get()));
    REQUIRE(j != nullptr);

    CHECK(cJSON_GetObjectItemCaseSensitive(j.get(), "type")->valueint == 5);
    CHECK(cJSON_GetObjectItemCaseSensitive(j.get(), "num_pages")->valueint == 1);
    CHECK(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(j.get(), "early")));

    const cJSON *rects = cJSON_GetObjectItemCaseSensitive(j.get(), "rects");
    REQUIRE(cJSON_IsArray(rects));
    REQUIRE(cJSON_GetArraySize(rects) == 2);

    const cJSON *r = cJSON_GetArrayItem(rects, 0);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "texpage")->valueint == 1);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "colors")->valueint == 1);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "clut_y")->valueint == 3);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "depth")->valueint == 8);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "u0")->valueint == 0);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "v0")->valueint == 0);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "u1")->valueint == 3);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "v1")->valueint == 1);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "width")->valueint == 4);
    CHECK(cJSON_GetObjectItemCaseSensitive(r, "height")->valueint == 2);
}

TEST_CASE("tpage rejects a bad checksum", "[tpage]")
{
    const uint8_t rect0[8] = {0, 0, 1, 0, 0, 1, 1, 1};
    const uint8_t rect1[8] = {8, 8, 9, 8, 8, 9, 9, 9};

    tpage_builder b(retail_rect_size);
    b.set_rect(0, 0, 0x01, 0, rect0);
    b.set_rect(1, 0, 0x01, 0, rect1);

    std::vector<uint8_t> buf = b.finish();
    buf.back() ^= 0xff;

    require_tpage_rejected(buf);
}

TEST_CASE("tpage rejects an unknown texel depth", "[tpage]")
{
    const uint8_t rect0[8] = {0, 0, 1, 0, 0, 1, 1, 1};
    const uint8_t rect1[8] = {8, 8, 9, 8, 8, 9, 9, 9};

    tpage_builder b(retail_rect_size);
    b.set_rect(0, 0, 0x03, 0, rect0);
    b.set_rect(1, 0, 0x01, 0, rect1);

    std::vector<uint8_t> buf = b.finish();
    require_tpage_rejected(buf);
}

TEST_CASE("tpage reads RLE16 pages", "[tpage]")
{
    constexpr size_t row_halfwords = 512 / 2;

    SECTION("copy runs and an in-page CLUT")
    {
        std::vector<uint8_t> page(CROC_TPAGE_PAGE_SIZE, 0);

        /* Palette at row 4. */
        vsc_write_leu16(page.data() + 4 * 512 + 1 * 2, 0x7fff); /* white */
        vsc_write_leu16(page.data() + 4 * 512 + 2 * 2, 0x001f); /* red   */
        vsc_write_leu16(page.data() + 4 * 512 + 3 * 2, 0x03e0); /* green */
        vsc_write_leu16(page.data() + 4 * 512 + 4 * 2, 0x7c00); /* blue  */

        /* Row 0 holds indices 1, 2; row 1 holds indices 3, 4. */
        page[0]       = 1;
        page[1]       = 2;
        page[512 + 0] = 3;
        page[512 + 1] = 4;

        const crafted_rect   rect = {0, 0x01, 4, {0, 0, 3, 0, 0, 1, 3, 1}};
        std::vector<uint8_t> buf  = build_type6_tpage({rect}, {rle16_copy_page(page)},
                                                      retail_rect_size);
        croctpage_ptr        t    = read_tpage(buf);

        CHECK(t->type == 6);
        CHECK(t->num_rects == 1);
        CHECK(t->num_pages == 1);
        CHECK(t->rect_size == retail_rect_size);
        CHECK(t->early == 0);
        CHECK(t->data_size == CROC_TPAGE_PAGE_SIZE);

        const CrocTPageRect *r = t->rects + 0;
        CHECK(r->depth == 8);
        CHECK(r->clut_y == 4);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 4);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 2);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 255);
        CHECK(c.b == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 1, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 0);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 0, 1);
        CHECK(c.r == 0);
        CHECK(c.g == 255);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 1, 1);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 255);
    }

    SECTION("fill runs")
    {
        std::vector<uint8_t> palette(512, 0);

        vsc_write_leu16(palette.data() + 1 * 2, 0x7fff); /* white */
        vsc_write_leu16(palette.data() + 2 * 2, 0x001f); /* red   */
        vsc_write_leu16(palette.data() + 3 * 2, 0x03e0); /* green */
        vsc_write_leu16(palette.data() + 4 * 2, 0x7c00); /* blue  */

        rle16_builder rle;
        rle.fill(0x0201, row_halfwords); /* row 0 */
        rle.fill(0x0403, row_halfwords); /* row 1 */
        rle.copy(palette);               /* row 2: CLUT */

        const crafted_rect   rect = {0, 0x01, 2, {0, 0, 3, 0, 0, 1, 3, 1}};
        std::vector<uint8_t> buf  = build_type6_tpage({rect}, {rle.finish()},
                                                      retail_rect_size);
        croctpage_ptr        t    = read_tpage(buf);

        const CrocTPageRect *r = t->rects + 0;
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 4);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 2);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 255);
        CHECK(c.b == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 1, 0);
        CHECK(c.r == 255);
        CHECK(c.g == 0);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 0, 1);
        CHECK(c.r == 0);
        CHECK(c.g == 255);
        CHECK(c.b == 0);

        c = croc_tpage_rect_pixel(t.get(), r, 1, 1);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 255);
    }

    SECTION("14-byte table without a CLUT")
    {
        std::vector<uint8_t> page(CROC_TPAGE_PAGE_SIZE, 0);

        page[0]     = 0x40;
        page[512]   = 0x80;

        const crafted_rect   rect = {0, 0, 0, {0, 0, 1, 0, 0, 1, 1, 1}};
        std::vector<uint8_t> buf  = build_type6_tpage({rect}, {rle16_copy_page(page)},
                                                      early_rect_size);
        croctpage_ptr        t    = read_tpage(buf);

        CHECK(t->type == 6);
        CHECK(t->num_rects == 1);
        CHECK(t->rect_size == early_rect_size);
        CHECK(t->early == 1);

        const CrocTPageRect *r = t->rects + 0;
        CHECK(r->depth == 8);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 2);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 2);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 0x40);
        CHECK(c.g == 0x40);
        CHECK(c.b == 0x40);
        CHECK(c.pad == 255);

        c = croc_tpage_rect_pixel(t.get(), r, 0, 1);
        CHECK(c.r == 0x80);
        CHECK(c.g == 0x80);
        CHECK(c.b == 0x80);
    }
}

TEST_CASE("tpage rejects bad RLE16 streams", "[tpage]")
{
    const crafted_rect rect = {0, 0x01, 0, {0, 0, 0, 0, 0, 0, 0, 0}};

    SECTION("truncated fill run")
    {
        std::vector<uint8_t> stream = {0x01, 0x00}; /* LEN with no value */
        std::vector<uint8_t> buf    = build_type6_tpage({rect}, {stream}, retail_rect_size);
        require_tpage_rejected(buf);
    }

    SECTION("truncated copy run")
    {
        std::vector<uint8_t> stream = {0x03, 0x80, 0xaa, 0xbb}; /* claims four halfwords */
        std::vector<uint8_t> buf    = build_type6_tpage({rect}, {stream}, retail_rect_size);
        require_tpage_rejected(buf);
    }

    SECTION("overrunning stream")
    {
        rle16_builder rle;
        rle.fill(0, 0x8000);
        rle.fill(0, 0x8000);
        rle.fill(0, 0x8000);

        std::vector<uint8_t> buf = build_type6_tpage({rect}, {rle.finish()}, retail_rect_size);
        require_tpage_rejected(buf);
    }
}

TEST_CASE("tpage texel fetch stays inside the page", "[tpage]")
{
    /*
     * texpage 3 puts the rectangle at halfword x offset 192 and every UV byte
     * is 255, so its last texel sits at halfword 255 * 256 + 192 + 255 / n:
     * 65535 at 4bpp (the page's own last halfword), 65599 at 8bpp and 65727 at
     * 16bpp, both past the 65536-halfword page. The second page is filled
     * exactly where those two indices land, so a fetch that leaves page 0
     * returns a colour instead of the transparent pixel the bound requires.
     */
    const uint8_t uv[8] = {255, 255, 255, 255, 255, 255, 255, 255};

    SECTION("4bpp reads the last halfword of the page")
    {
        /* 4bpp is the depth the change leaves alone: this passes on the
         * pre-change code too, and pins that the new bound is not too tight. */
        tpage_builder b(retail_rect_size, 1, 2);
        b.set_rect(0, 3, 0x00, 0, uv);

        b.set_halfword(65535, 0x7000); /* index 7 is nibble 3 */
        b.set_halfword(7, 0x03e0);     /* palette entry 7: green */

        std::vector<uint8_t> buf = b.finish();
        croctpage_ptr        t   = read_tpage(buf);
        const CrocTPageRect *r   = t->rects;

        REQUIRE(croc_tpage_rect_width(t.get(), r) == 1);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 1);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 255);
        CHECK(c.b == 0);
        CHECK(c.pad == 255);
    }

    SECTION("8bpp texel past the page is transparent")
    {
        tpage_builder b(retail_rect_size, 1, 2);
        b.set_rect(0, 3, 0x01, 0, uv);

        /* Halfword 65599 is byte 126 of page 1, and u % 2 == 1 takes its high
         * byte, so the fetch would find index 5 and a red palette entry. */
        b.page(1)[126] = 0x00;
        b.page(1)[127] = 0x05;
        b.set_halfword(5, 0x001f); /* palette entry 5: red */

        std::vector<uint8_t> buf = b.finish();
        croctpage_ptr        t   = read_tpage(buf);
        const CrocTPageRect *r   = t->rects;

        REQUIRE(r->depth == 8);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 1);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 1);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 0);
        CHECK(c.pad == 0);
    }

    SECTION("16bpp texel past the page is transparent")
    {
        tpage_builder b(retail_rect_size, 1, 2);
        b.set_rect(0, 3, 0x02, 0, uv);

        /* Halfword 65727 is bytes 382 and 383 of page 1. */
        b.page(1)[382] = 0x1f; /* a red BGR555 word */
        b.page(1)[383] = 0x00;

        std::vector<uint8_t> buf = b.finish();
        croctpage_ptr        t   = read_tpage(buf);
        const CrocTPageRect *r   = t->rects;

        REQUIRE(r->depth == 16);
        REQUIRE(croc_tpage_rect_width(t.get(), r) == 1);
        REQUIRE(croc_tpage_rect_height(t.get(), r) == 1);

        CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
        CHECK(c.r == 0);
        CHECK(c.g == 0);
        CHECK(c.b == 0);
        CHECK(c.pad == 0);
    }
}

TEST_CASE("tpage palette fetch stays inside the page", "[tpage]")
{
    /*
     * The last palette entry the rectangle fields can name is row 255,
     * index 255: its halfword is the page's last one, so the read ends exactly
     * on the page boundary and must still happen.
     *
     * This is an over-restriction guard, not a regression test: the bound is
     * arithmetically unreachable for any byte clut_y and index, so the
     * pre-change code returns the same colour.
     */
    const uint8_t uv[8] = {0, 0, 1, 0, 0, 0, 1, 0};

    tpage_builder b(retail_rect_size, 1);
    b.set_rect(0, 0, 0x01, 255, uv);

    b.set_halfword(0, 0x00ff);               /* texel 0: index 255, low byte */
    b.set_halfword(255 * 256 + 255, 0x7c00); /* palette entry 255: blue */

    std::vector<uint8_t> buf = b.finish();
    croctpage_ptr        t   = read_tpage(buf);
    const CrocTPageRect *r   = t->rects;

    REQUIRE(r->clut_y == 255);
    REQUIRE(croc_tpage_rect_width(t.get(), r) == 2);

    CrocColour c = croc_tpage_rect_pixel(t.get(), r, 0, 0);
    CHECK(c.r == 0);
    CHECK(c.g == 0);
    CHECK(c.b == 255);
    CHECK(c.pad == 255);
}

TEST_CASE("tpage bounds the page count", "[tpage]")
{
    /*
     * A rectangle names its page in texpage bits 2-7, so 64 pages is the
     * format's ceiling.
     */
    constexpr size_t max_pages = 64;

    const crafted_rect rect = {0, 0x01, 0, {0, 0, 0, 0, 0, 0, 0, 0}};

    auto build = [&](size_t pages) {
        rle16_builder                     rle;
        std::vector<std::vector<uint8_t>> streams;

        rle.fill(0, 1);
        for(size_t i = 0; i < pages; ++i)
            streams.push_back(rle.finish());

        return build_type6_tpage({rect}, streams, retail_rect_size);
    };

    SECTION("64 pages parse")
    {
        /* The pre-change code accepted any count; this pins that the new
         * ceiling still admits the format's own maximum. */
        std::vector<uint8_t> buf = build(max_pages);
        croctpage_ptr        t   = read_tpage(buf);

        CHECK(t->num_pages == max_pages);
        CHECK(t->data_size == max_pages * CROC_TPAGE_PAGE_SIZE);
    }

    SECTION("65 pages are rejected")
    {
        std::vector<uint8_t> buf = build(max_pages + 1);
        require_tpage_rejected(buf);
    }
}
