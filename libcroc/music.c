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
#include <vsclib.h>
#include <cJSON.h>
#include <libcroc/checksum.h>
#include <libcroc/music.h>

int croc_music_read(FILE *f, CrocMusicMap *map)
{
    void    *data = NULL;
    size_t   size = 0;
    uint8_t *b;
    uint32_t size_minus_8, checksum;
    int      r;

    if(f == NULL || map == NULL)
        return VSC_ERROR(EINVAL);

    /* A failed read must not look like a valid, partially filled map. */
    memset(map, 0, sizeof(*map));

    if((r = vsc_freadall(&data, &size, f)) < 0)
        return r;

    if(size != CROC_MUSIC_SIZE) {
        r = VSC_ERROR(EINVAL);
        goto done;
    }

    b = data;

    size_minus_8 = vsc_read_leu32(b);
    checksum     = vsc_read_leu32(b + CROC_MUSIC_CHECKSUM_OFF);

    if(size_minus_8 != CROC_MUSIC_SIZE_FIELD || checksum != croc_checksum(b, CROC_MUSIC_CHECKSUM_OFF)) {
        r = VSC_ERROR(EINVAL);
        goto done;
    }

    map->size_minus_8 = size_minus_8;
    map->checksum     = checksum;

    for(size_t i = 0; i < CROC_MUSIC_ENTRIES; ++i)
        map->entry[i] = vsc_read_leu32(b + 4 + i * 4);

    /*
     * The first zero entry terminates the table and the non-zero entry before
     * it is the end/length marker, not a track offset.  Everything from the
     * terminator on is padding, so a non-zero entry there means the table has
     * no single end marker to read.
     */
    for(size_t i = 0; i < CROC_MUSIC_ENTRIES; ++i) {
        if(map->entry[i] == 0) {
            if(i > 0) {
                map->num_tracks = i - 1;
                map->end        = map->entry[i - 1];
            }

            for(size_t j = i; j < CROC_MUSIC_ENTRIES; ++j) {
                if(map->entry[j] != 0) {
                    r = VSC_ERROR(EINVAL);
                    goto done;
                }
            }
            break;
        }

        /* Nothing terminates the table: there is no end marker to read. */
        if(i == CROC_MUSIC_ENTRIES - 1) {
            r = VSC_ERROR(EINVAL);
            goto done;
        }
    }

    r = 0;

done:
    if(data != NULL)
        vsc_free(data);

    return r;
}

cJSON *croc_music_write_json(const CrocMusicMap *map)
{
    cJSON *j, *jentries;

    if(map == NULL || (j = cJSON_CreateObject()) == NULL)
        return NULL;

    if(cJSON_AddNumberToObject(j, "size_minus_8", map->size_minus_8) == NULL ||
       cJSON_AddNumberToObject(j, "checksum", map->checksum) == NULL ||
       cJSON_AddNumberToObject(j, "num_tracks", (double)map->num_tracks) == NULL ||
       cJSON_AddNumberToObject(j, "end", map->end) == NULL)
        goto fail;

    if((jentries = cJSON_AddArrayToObject(j, "entries")) == NULL)
        goto fail;

    for(size_t i = 0; i < CROC_MUSIC_ENTRIES; ++i) {
        cJSON *je = cJSON_CreateNumber(map->entry[i]);
        if(je == NULL)
            goto fail;
        if(!cJSON_AddItemToArray(jentries, je)) {
            cJSON_Delete(je);
            goto fail;
        }
    }

    return j;

fail:
    cJSON_Delete(j);
    return NULL;
}
