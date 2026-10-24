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
#ifndef _LIBCROC_SCRNDEF_H
#define _LIBCROC_SCRNDEF_H

#include <stdint.h>
#include <stddef.h>

#define CROC_SCRN_MAGIC     "SCRN"
#define CROC_SCRN_HEADER    16
#define CROC_SCRN_CELL_SIZE 128

/*
 * A Saturn SCRN bitmap: an A x B plane of RGB555 cells followed by C 8x8
 * character cells, all big-endian.
 */
typedef struct CrocScrn {
    uint16_t  width, height;
    uint16_t  num_cells;
    uint16_t  cell_size;
    uint16_t *plane; /* width * height, host-endian RGB555 */
    uint8_t  *cells; /* num_cells * cell_size */
    size_t    cells_size;
} CrocScrn;

#endif /* _LIBCROC_SCRNDEF_H */
