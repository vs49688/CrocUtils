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
#include <libcroc/scrn.h>

static CrocColour unpack555(uint16_t v)
{
    CrocColour c;

    /* Saturn RGB555: red in the high bits. */
    c.r   = (uint8_t)((((v >> 10) & 0x1f) * 255) / 31);
    c.g   = (uint8_t)((((v >> 5) & 0x1f) * 255) / 31);
    c.b   = (uint8_t)(((v & 0x1f) * 255) / 31);
    c.pad = 255;
    return c;
}

int croc_scrn_read(FILE *f, CrocScrn **out)
{
    void     *file = NULL;
    size_t    size = 0;
    uint8_t  *b;
    CrocScrn *s = NULL;
    uint64_t  expect;
    int       r;

    if(f == NULL || out == NULL)
        return VSC_ERROR(EINVAL);

    *out = NULL;

    if((r = vsc_freadall(&file, &size, f)) < 0)
        return r;

    if(size < CROC_SCRN_HEADER || memcmp(file, CROC_SCRN_MAGIC, 4) != 0) {
        r = VSC_ERROR(EINVAL);
        goto fail;
    }

    b = file;

    if((s = vsc_calloc(1, sizeof(CrocScrn))) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    s->width     = vsc_read_beu16(b + 4);
    s->height    = vsc_read_beu16(b + 6);
    s->num_cells = vsc_read_beu16(b + 8);
    s->cell_size = vsc_read_beu16(b + 10);
    /* b + 12 is always 1 and b + 14 is always 0 in the observed files. */

    if(s->cell_size != CROC_SCRN_CELL_SIZE) {
        r = VSC_ERROR(EINVAL);
        goto fail;
    }

    /* A plane with no pixels is not a bitmap, and no consumer can express one. */
    if(s->width == 0 || s->height == 0) {
        r = VSC_ERROR(EINVAL);
        goto fail;
    }

    expect = CROC_SCRN_HEADER + (uint64_t)s->width * s->height * 2 + (uint64_t)s->num_cells * s->cell_size;

    if(expect != size) {
        r = VSC_ERROR(EINVAL);
        goto fail;
    }

    if((s->plane = vsc_calloc((size_t)s->width * s->height, sizeof(uint16_t))) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    for(size_t i = 0; i < (size_t)s->width * s->height; ++i)
        s->plane[i] = vsc_read_beu16(b + CROC_SCRN_HEADER + i * 2);

    s->cells_size = (size_t)s->num_cells * s->cell_size;

    if(s->cells_size > 0) {
        if((s->cells = vsc_malloc(s->cells_size)) == NULL) {
            r = VSC_ERROR(ENOMEM);
            goto fail;
        }

        memcpy(s->cells, b + CROC_SCRN_HEADER + (size_t)s->width * s->height * 2, s->cells_size);
    }

    vsc_free(file);
    *out = s;
    return 0;

fail:
    if(s != NULL)
        croc_scrn_free(s);

    if(file != NULL)
        vsc_free(file);

    return r;
}

void croc_scrn_free(CrocScrn *s)
{
    if(s == NULL)
        return;

    if(s->plane != NULL)
        vsc_free(s->plane);

    if(s->cells != NULL)
        vsc_free(s->cells);

    vsc_free(s);
}

CrocColour croc_scrn_plane_pixel(const CrocScrn *s, size_t x, size_t y)
{
    if(x >= s->width || y >= s->height) {
        CrocColour c = {0, 0, 0, 0};
        return c;
    }

    return unpack555(s->plane[y * s->width + x]);
}

CrocColour croc_scrn_cell_pixel(const CrocScrn *s, size_t cell, size_t x, size_t y)
{
    CrocColour c = {0, 0, 0, 0};
    size_t     off;
    uint16_t   v;

    if(cell >= s->num_cells || x >= 8 || y >= 8)
        return c;

    off = cell * s->cell_size + (y * 8 + x) * 2;

    if(off + 2 > s->cells_size)
        return c;

    v = vsc_read_beu16(s->cells + off);

    c     = unpack555(v);
    c.pad = v == 0 ? 0 : 255;
    return c;
}
