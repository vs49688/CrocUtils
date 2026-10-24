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
#ifndef _LIBCROC_TPAGE_H
#define _LIBCROC_TPAGE_H

#include <stdio.h>
#include "tpagedef.h"

struct cJSON;
typedef struct cJSON cJSON;

#ifdef __cplusplus
extern "C" {
#endif

int  croc_tpage_read(FILE *f, CrocTPage **out);
void croc_tpage_free(CrocTPage *t);

size_t     croc_tpage_rect_width(const CrocTPage *t, const CrocTPageRect *r);
size_t     croc_tpage_rect_height(const CrocTPage *t, const CrocTPageRect *r);
CrocColour croc_tpage_rect_pixel(const CrocTPage *t, const CrocTPageRect *r, size_t x, size_t y);

cJSON *croc_tpage_write_json(const CrocTPage *t);

#ifdef __cplusplus
}
#endif

#endif /* _LIBCROC_TPAGE_H */
