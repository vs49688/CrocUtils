/*
 * CrocUtils - Copyright (C) 2026 Zane van Iperen.
 *    Contact: zane@zanevaniperen.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2, and only
 * version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <vsclib.h>
#include <cJSON.h>
#include <libcroc/checksum.h>
#include <libcroc/tpage.h>

static size_t extra_len(uint8_t flag)
{
    switch(flag) {
        case 3:
            return 6;
        case 1:
            return 3;
        default:
            return 0;
    }
}

static int get16(const uint8_t *b, size_t size, size_t off, uint16_t *v)
{
    if(off + 2 > size)
        return -1;

    *v = vsc_read_leu16(b + off);
    return 0;
}

static uint8_t expand5(uint16_t v)
{
    return (uint8_t)((v << 3) | (v >> 2));
}

static CrocColour unpack555(uint16_t v)
{
    CrocColour c;

    c.r   = expand5(v & 0x001f);
    c.g   = expand5((v >> 5) & 0x001f);
    c.b   = expand5((v >> 10) & 0x001f);
    c.pad = v != 0 ? 255 : 0;
    return c;
}

/*
 * Decode a Croc 1 RLE16 stream. Each little-endian u16 is a length word:
 * below 0x8000 it repeats the following halfword LEN+1 times, otherwise it
 * copies (LEN & 0x7fff)+1 halfwords from the stream. Real pages decode to
 * 0x20000 bytes, give or take a couple of bytes, so the output is capped at
 * CROC_TPAGE_RLE16_MAX to keep both the source and destination in bounds.
 */
static int rle16_decode(const uint8_t *src, size_t src_size, uint8_t *dst, size_t *out_size)
{
    size_t si = 0, di = 0;

    while(si < src_size) {
        uint16_t len;
        size_t   count, bytes;

        if(src_size - si < 2)
            return -1;

        len = vsc_read_leu16(src + si);
        si += 2;
        count = (size_t)(len & 0x7fff) + 1;
        bytes = count * 2;

        if(di + bytes > CROC_TPAGE_RLE16_MAX)
            return -1;

        if(len < 0x8000) {
            if(src_size - si < 2)
                return -1;

            for(size_t i = 0; i < count; ++i) {
                dst[di++] = src[si];
                dst[di++] = src[si + 1];
            }
            si += 2;
        } else {
            if(src_size - si < bytes)
                return -1;

            memcpy(dst + di, src + si, bytes);
            di += bytes;
            si += bytes;
        }
    }

    *out_size = di;
    return 0;
}

/*
 * Type-6 pages follow the rectangle table with a u32 compressed size and that
 * many bytes per page, so the rectangle size is not implied by the file size.
 * Try both sizes and keep the one whose page walk ends exactly on the
 * trailing checksum.
 */
static int type6_rect_size(const uint8_t *b, size_t size, size_t rect_off, uint16_t num_rects, uint16_t num_pages, size_t *out_rs)
{
    size_t found = 0;

    for(size_t rs = 12; rs <= 14; rs += 2) {
        size_t off = rect_off + (size_t)num_rects * rs;

        for(uint16_t i = 0; i < num_pages; ++i) {
            if(off + 4 > size - 4) {
                off = SIZE_MAX;
                break;
            }

            off += 4 + (size_t)vsc_read_leu32(b + off);
            if(off > size - 4) {
                off = SIZE_MAX;
                break;
            }
        }

        if(off == size - 4) {
            if(found != 0)
                return -1;
            found = rs;
        }
    }

    if(found == 0)
        return -1;

    *out_rs = found;
    return 0;
}

int croc_tpage_read(FILE *f, CrocTPage **out)
{
    void          *file = NULL;
    size_t         size = 0;
    const uint8_t *b;
    CrocTPage     *t = NULL;
    uint16_t       n, pages, tmp;
    size_t         p, rect_off, rs;
    uint64_t       page_bytes, rem;
    int            r;

    if(f == NULL || out == NULL)
        return VSC_ERROR(EINVAL);

    *out = NULL;

    if((r = vsc_freadall(&file, &size, f)) < 0)
        return r;

    if(size < 32) {
        r = VSC_ERROR(EINVAL);
        goto fail;
    }

    b = file;

    if((t = vsc_calloc(1, sizeof(CrocTPage))) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    t->type = vsc_read_leu16(b);

    if(t->type == 4) {
        /* type(2), extra flag(1), extra, num_rects, num_pages, unknown */
        size_t ex = extra_len(b[2]);

        p = 3 + ex;
        if(get16(b, size, p, &n) < 0 || get16(b, size, p + 2, &pages) < 0 || get16(b, size, p + 4, &tmp) < 0) {
            r = VSC_ERROR(EINVAL);
            goto fail;
        }
        p += 6;
    } else {
        if(size < 7) {
            r = VSC_ERROR(EINVAL);
            goto fail;
        }

        t->type = vsc_read_leu16(b + 4);
        if(t->type != 5 && t->type != 6) {
            r = VSC_ERROR(EINVAL);
            goto fail;
        }

        /* Size(4), type(2), extra flag(1), extra, num_rects, num_pages,
         * unknown block count, unknown blocks, animation count, anims. */
        {
            size_t   ex = extra_len(b[6]);
            uint16_t nunk, nanim;

            p = 7 + ex;
            if(get16(b, size, p, &n) < 0 || get16(b, size, p + 2, &pages) < 0 || get16(b, size, p + 4, &nunk) < 0) {
                r = VSC_ERROR(EINVAL);
                goto fail;
            }
            p += 6;

            for(uint16_t i = 0; i < nunk; ++i) {
                uint16_t items;

                if(get16(b, size, p + 2, &items) < 0) {
                    r = VSC_ERROR(EINVAL);
                    goto fail;
                }
                p += 4 + (size_t)items * 6;
            }

            if(get16(b, size, p, &nanim) < 0) {
                r = VSC_ERROR(EINVAL);
                goto fail;
            }
            p += 2;

            for(uint16_t i = 0; i < nanim; ++i) {
                uint16_t frames, w, h;

                if(get16(b, size, p, &frames) < 0 || get16(b, size, p + 2, &w) < 0 || get16(b, size, p + 4, &h) < 0) {
                    r = VSC_ERROR(EINVAL);
                    goto fail;
                }
                p += 12 + (size_t)frames * w * 2 * h;
            }
        }
    }

    /*
     * A rectangle names its page in texpage bits 2-7, so the format itself tops
     * out at 64 pages; the whole corpus uses 1 or 2.  Rejecting more also keeps
     * a type-6 header from allocating pages * 0x20000 bytes out of the few
     * dozen compressed bytes a page can occupy.
     */
    if(n == 0 || pages == 0 || pages > CROC_TPAGE_MAX_PAGES) {
        r = VSC_ERROR(EINVAL);
        goto fail;
    }

    rect_off = p;

    if(t->type == 6) {
        if(type6_rect_size(b, size, rect_off, n, pages, &rs) < 0) {
            r = VSC_ERROR(EINVAL);
            goto fail;
        }
    } else {
        page_bytes = (uint64_t)pages * CROC_TPAGE_PAGE_SIZE;

        if((uint64_t)rect_off + page_bytes + 4 > size) {
            r = VSC_ERROR(EINVAL);
            goto fail;
        }

        rem = (uint64_t)size - rect_off - page_bytes - 4;
        if(rem % n != 0 || (rs = (size_t)(rem / n)) < 12 || rs > 14 || (rs != 12 && rs != 14)) {
            r = VSC_ERROR(EINVAL);
            goto fail;
        }
    }

    /* A 12-byte rectangle table marks the retail layout, whose entries carry
     * a texpage/colour/CLUT prefix.  The 14-byte early layout has none. */
    t->num_rects = n;
    t->num_pages = pages;
    t->rect_size = rs;
    t->early     = rs == 14;
    t->data_size = (size_t)pages * CROC_TPAGE_PAGE_SIZE;
    t->checksum  = vsc_read_leu32(b + size - 4);

    if(t->checksum != croc_checksum(b, size - 4)) {
        r = VSC_ERROR(EINVAL);
        goto fail;
    }

    if((t->data = vsc_calloc(t->data_size, 1)) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    if(t->type == 6) {
        uint8_t *pagebuf = vsc_malloc(CROC_TPAGE_RLE16_MAX);
        size_t   off     = rect_off + (size_t)n * rs;

        if(pagebuf == NULL) {
            r = VSC_ERROR(ENOMEM);
            goto fail;
        }

        for(uint16_t i = 0; i < pages; ++i) {
            uint32_t csize = vsc_read_leu32(b + off);
            size_t   dsize;

            off += 4;
            if(rle16_decode(b + off, csize, pagebuf, &dsize) < 0 || dsize == 0) {
                vsc_free(pagebuf);
                r = VSC_ERROR(EINVAL);
                goto fail;
            }
            off += csize;

            memcpy(t->data + (size_t)i * CROC_TPAGE_PAGE_SIZE, pagebuf,
                   dsize < CROC_TPAGE_PAGE_SIZE ? dsize : CROC_TPAGE_PAGE_SIZE);
        }

        vsc_free(pagebuf);
    } else {
        memcpy(t->data, b + rect_off + (size_t)n * rs, t->data_size);
    }

    if((t->rects = vsc_calloc(n, sizeof(CrocTPageRect))) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    for(uint16_t i = 0; i < n; ++i) {
        const uint8_t *e  = b + rect_off + (size_t)i * rs;
        const uint8_t *uv = e + (rs == 12 ? 4 : 6);
        CrocTPageRect *rr = t->rects + i;

        if(rs == 12) {
            uint8_t depth = e[1] & 0x0f;

            if(depth > 2) {
                r = VSC_ERROR(EINVAL);
                goto fail;
            }

            rr->texpage = e[0];
            rr->colors  = e[1];
            rr->clut_y  = e[2];
            rr->unknown = e[3];
            rr->depth   = depth == 0 ? 4 : depth == 1 ? 8 : 16;
        } else {
            /* The early layout has no prefix; it falls back to 8bpp with no
             * in-page CLUT. */
            rr->texpage = 0;
            rr->colors  = 0;
            rr->clut_y  = 0;
            rr->unknown = 0;
            rr->depth   = 8;
        }

        memcpy(rr->uv, uv, 8);

        rr->u0 = uv[0];
        rr->v0 = uv[1];
        rr->u1 = uv[6];
        rr->v1 = uv[7];

        if(rr->u1 < rr->u0 || rr->v1 < rr->v0) {
            r = VSC_ERROR(EINVAL);
            goto fail;
        }
    }

    vsc_free(file);
    *out = t;
    return 0;

fail:
    if(t != NULL)
        croc_tpage_free(t);

    if(file != NULL)
        vsc_free(file);

    return r;
}

void croc_tpage_free(CrocTPage *t)
{
    if(t == NULL)
        return;

    if(t->rects != NULL)
        vsc_free(t->rects);

    if(t->data != NULL)
        vsc_free(t->data);

    vsc_free(t);
}

size_t croc_tpage_rect_width(const CrocTPage *t, const CrocTPageRect *r)
{
    (void)t;

    if(r->u1 < r->u0)
        return 0;

    return (size_t)(r->u1 - r->u0 + 1);
}

size_t croc_tpage_rect_height(const CrocTPage *t, const CrocTPageRect *r)
{
    (void)t;

    if(r->v1 < r->v0)
        return 0;

    return (size_t)(r->v1 - r->v0 + 1);
}

CrocColour croc_tpage_rect_pixel(const CrocTPage *t, const CrocTPageRect *r, size_t x, size_t y)
{
    CrocColour     transparent = {0, 0, 0, 0};
    const uint8_t *page;
    size_t         page_index, x_off, u, v, hw, off;
    uint16_t       mem;
    uint8_t        idx;

    if(x >= croc_tpage_rect_width(t, r) || y >= croc_tpage_rect_height(t, r))
        return transparent;

    u = (size_t)r->u0 + x;
    v = (size_t)r->v0 + y;

    if(t->early) {
        /* No texpage prefix and no in-page CLUT: the texel byte is its own
         * grey level. */
        off = v * 512 + u;

        if(off >= t->data_size)
            return transparent;

        idx = t->data[off];
        {
            CrocColour c = {idx, idx, idx, idx == 0 ? 0 : 255};
            return c;
        }
    }

    page_index = (size_t)(r->texpage >> 2);
    if(page_index >= t->num_pages)
        return transparent;

    page  = t->data + page_index * CROC_TPAGE_PAGE_SIZE;
    x_off = (size_t)(r->texpage & 3) * 64;

    if(r->depth == 4)
        hw = v * 256 + x_off + u / 4;
    else if(r->depth == 8)
        hw = v * 256 + x_off + u / 2;
    else if(r->depth == 16)
        hw = v * 256 + x_off + u;
    else
        return transparent;

    /*
     * x_off is up to 192 halfwords and u up to 255 pixels, so at 8bpp and 16bpp
     * an index can leave the page's 256-halfword row and, on the last page, the
     * page buffer.  A texel outside the page is absent.
     */
    if(hw >= CROC_TPAGE_PAGE_SIZE / 2)
        return transparent;

    mem = vsc_read_leu16(page + hw * 2);

    if(r->depth == 4) {
        idx = (uint8_t)((mem >> ((u % 4) * 4)) & 0x0f);
    } else if(r->depth == 8) {
        idx = (uint8_t)((mem >> ((u % 2) * 8)) & 0xff);
    } else {
        return unpack555(mem);
    }

    /*
     * The palette row starts at clut_y * 512 and holds 256 halfwords, so the
     * largest entry (clut_y 255, index 255) ends exactly on the page end.
     */
    off = (size_t)r->clut_y * 512 + (size_t)idx * 2;
    if(off + 2 > CROC_TPAGE_PAGE_SIZE)
        return transparent;

    return unpack555(vsc_read_leu16(page + off));
}

cJSON *croc_tpage_write_json(const CrocTPage *t)
{
    cJSON *j, *jrects;

    if(t == NULL || (j = cJSON_CreateObject()) == NULL)
        return NULL;

    if(cJSON_AddNumberToObject(j, "type", t->type) == NULL || cJSON_AddNumberToObject(j, "num_rects", t->num_rects) == NULL ||
       cJSON_AddNumberToObject(j, "num_pages", t->num_pages) == NULL ||
       cJSON_AddNumberToObject(j, "rect_size", (double)t->rect_size) == NULL ||
       cJSON_AddBoolToObject(j, "early", t->early) == NULL || cJSON_AddNumberToObject(j, "checksum", t->checksum) == NULL)
        goto fail;

    if((jrects = cJSON_AddArrayToObject(j, "rects")) == NULL)
        goto fail;

    for(uint16_t i = 0; i < t->num_rects; ++i) {
        const CrocTPageRect *r  = t->rects + i;
        cJSON               *jr = cJSON_CreateObject();

        if(jr == NULL)
            goto fail;

        if(!cJSON_AddItemToArray(jrects, jr))
            goto fail;

        if(cJSON_AddNumberToObject(jr, "texpage", r->texpage) == NULL ||
           cJSON_AddNumberToObject(jr, "colors", r->colors) == NULL ||
           cJSON_AddNumberToObject(jr, "clut_y", r->clut_y) == NULL || cJSON_AddNumberToObject(jr, "depth", r->depth) == NULL ||
           cJSON_AddNumberToObject(jr, "u0", r->u0) == NULL || cJSON_AddNumberToObject(jr, "v0", r->v0) == NULL ||
           cJSON_AddNumberToObject(jr, "u1", r->u1) == NULL || cJSON_AddNumberToObject(jr, "v1", r->v1) == NULL ||
           cJSON_AddNumberToObject(jr, "width", (double)croc_tpage_rect_width(t, r)) == NULL ||
           cJSON_AddNumberToObject(jr, "height", (double)croc_tpage_rect_height(t, r)) == NULL)
            goto fail;
    }

    return j;

fail:
    cJSON_Delete(j);
    return NULL;
}
