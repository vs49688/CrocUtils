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
#ifndef _LIBCROC_TPAGEDEF_H
#define _LIBCROC_TPAGEDEF_H

#include <stdint.h>
#include <stddef.h>
#include "coldef.h"

#define CROC_TPAGE_PAGE_SIZE 0x20000

/* RLE16 pages nominally decode to 0x20000 bytes, but real streams vary a little. */
#define CROC_TPAGE_RLE16_MAX (CROC_TPAGE_PAGE_SIZE + 2)

/*
 * A rectangle addresses its page in the six remaining bits of the texpage byte,
 * so 64 pages is the format's own ceiling; the observed files have 1 or 2.
 */
#define CROC_TPAGE_MAX_PAGES 64

/*
 * A texture rectangle.
 *
 * A 12-byte (retail) entry starts with a four-byte prefix: the texpage byte
 * (page index in bits 2-7, halfword x offset / 64 in bits 0-1), the colour
 * byte (low nibble is the texel depth: 0 = 4bpp, 1 = 8bpp, 2 = 16bpp), the
 * CLUT row, and a zero byte.  A 14-byte (early) entry has no prefix.
 *
 * The eight UV bytes are BL, BR, TL, TR.  u/v are pixel coordinates, so the
 * rectangle covers u0..u1 and v0..v1 inclusively in pixels.
 */
typedef struct CrocTPageRect {
    uint8_t  texpage;
    uint8_t  colors;
    uint8_t  clut_y;
    uint8_t  unknown;
    uint8_t  depth;
    uint8_t  uv[8];
    uint16_t u0, v0, u1, v1;
} CrocTPageRect;

typedef struct CrocTPage {
    /* 4, 5 or 6, as stored. */
    uint16_t type;
    uint16_t num_rects;
    uint16_t num_pages;
    /* 12 (retail, CLUT in the page) or 14 (early, no in-page CLUT). */
    size_t rect_size;
    int    early;
    /* Decompressed pages, CROC_TPAGE_PAGE_SIZE bytes each. */
    uint8_t       *data;
    size_t         data_size;
    CrocTPageRect *rects;
    uint32_t       checksum;
} CrocTPage;

#endif /* _LIBCROC_TPAGEDEF_H */
