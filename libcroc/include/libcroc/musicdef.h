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
#ifndef _LIBCROC_MUSICDEF_H
#define _LIBCROC_MUSICDEF_H

#include <stdint.h>
#include <stddef.h>

#define CROC_MUSIC_SIZE         288
#define CROC_MUSIC_ENTRIES      70
#define CROC_MUSIC_SIZE_FIELD   0x118
#define CROC_MUSIC_CHECKSUM_OFF 0x11c

/*
 * MUSIC.BIN / MAGMUS.BIN.
 *
 * entry[] holds sector offsets into the music audio area. The entries are
 * followed by a final non-zero end marker (the last track's length) and zero
 * padding; the valid tracks are entry[0..num_tracks-1].
 */
typedef struct CrocMusicMap {
    uint32_t size_minus_8;
    uint32_t entry[CROC_MUSIC_ENTRIES];
    uint32_t checksum;
    size_t   num_tracks;
    uint32_t end;
} CrocMusicMap;

#endif /* _LIBCROC_MUSICDEF_H */
