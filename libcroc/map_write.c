/*
 * CrocUtils - Copyright (C) 2020 Zane van Iperen.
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

#include <stdio.h>
#include <vsclib.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <libcroc/utildef.h>
#include <libcroc/vec.h>
#include <libcroc/col.h>
#include <libcroc/checksum.h>
#include <libcroc/map.h>

/*
 * Accumulates the checksum as the map is written.
 * Everything after the leading size field is included; the size field's
 * own contribution is added once its final value is known.
 */
typedef struct MapWriter {
    FILE    *f;
    uint32_t checksum;
} MapWriter;

static int mw_write(MapWriter *w, const void *p, size_t size)
{
    const uint8_t *d = p;

    if(size == 0)
        return 0;

    if(fwrite(d, size, 1, w->f) != 1) {
        errno = EIO;
        return -1;
    }

    croc_checksum_append(&w->checksum, d, size);

    return 0;
}

static int mw_write_le16(MapWriter *w, int16_t v)
{
    uint8_t buf[2];
    vsc_write_le16(buf, v);
    return mw_write(w, buf, sizeof(buf));
}

static int mw_write_leu16(MapWriter *w, uint16_t v)
{
    uint8_t buf[2];
    vsc_write_leu16(buf, v);
    return mw_write(w, buf, sizeof(buf));
}

static int mw_write_leu32(MapWriter *w, uint32_t v)
{
    uint8_t buf[4];
    vsc_write_leu32(buf, v);
    return mw_write(w, buf, sizeof(buf));
}

static int write_mapstring(MapWriter *w, const char *s)
{
    size_t  len = s ? strlen(s) : 0;
    uint8_t l;

    if(len > 255)
        len = 255;

    l = (uint8_t)len;

    if(mw_write(w, &l, sizeof(l)) < 0)
        return -1;

    if(len == 0)
        return 0;

    return mw_write(w, s, len);
}

static int write_tracks(MapWriter *w, const CrocMapTrack *tracks, uint16_t num)
{
    uint8_t buf[CROC_MAP_TRACK_SIZE];

    for(int i = 0; i < num; ++i) {
        const CrocMapTrack *t = tracks + i;

        vsc_write_leu16(buf + 0, t->x);
        vsc_write_leu16(buf + 2, t->y);
        vsc_write_leu16(buf + 4, t->z);
        vsc_write_le16(buf + 6, t->yr.v);
        vsc_write_leu16(buf + 8, t->index);
        vsc_write_leu16(buf + 10, t->reserved0);
        vsc_write_leu16(buf + 12, t->reserved1);

        if(mw_write(w, buf, CROC_MAP_TRACK_SIZE) < 0)
            return -1;
    }

    return 0;
}

static int write_strats(MapWriter *w, const CrocMapStrat *strats, uint16_t num)
{
    uint8_t buf[CROC_MAX(CROC_MAP_BASE_STRAT_SIZE, CROC_MAP_WAYPOINT_SIZE)];

    for(int i = 0; i < num; ++i) {
        const CrocMapStrat *s = strats + i;

        for(int p = 0; p < CROC_MAP_MAX_PARAMS; ++p) {
            vsc_write_leu32(buf + 4 * p, s->params[p]);
        }

        vsc_write_le32(buf + 32, s->x.v);
        vsc_write_le32(buf + 36, s->y.v);
        vsc_write_le32(buf + 40, s->z.v);
        vsc_write_le16(buf + 44, s->xr.v);
        vsc_write_le16(buf + 46, s->yr.v);
        vsc_write_le16(buf + 48, s->zr.v);

        if(mw_write(w, buf, CROC_MAP_BASE_STRAT_SIZE) < 0)
            return -1;

        if(write_mapstring(w, s->name) < 0)
            return -1;

        if(mw_write_leu16(w, s->num_waypoints) < 0)
            return -1;

        for(int wp_i = 0; wp_i < s->num_waypoints; ++wp_i) {
            const CrocMapWaypoint *wp = s->waypoint + wp_i;

            vsc_write_le32(buf + 0, wp->x.v);
            vsc_write_le32(buf + 4, wp->y.v);
            vsc_write_le32(buf + 8, wp->z.v);
            vsc_write_leu32(buf + 12, wp->var);

            if(mw_write(w, buf, CROC_MAP_WAYPOINT_SIZE) < 0)
                return -1;
        }
    }

    return 0;
}

static int write_doors(MapWriter *w, const CrocMapDoor *doors, uint16_t num)
{
    uint8_t buf[CROC_MAP_DOOR_SIZE];

    for(int i = 0; i < num; ++i) {
        const CrocMapDoor *d = doors + i;

        /* TODO: See if these aren't actually fixed-point. */
        vsc_write_leu16(buf + 0, d->x);
        vsc_write_leu16(buf + 2, d->y);
        vsc_write_leu16(buf + 4, d->z);
        vsc_write_leu16(buf + 6, d->level);
        vsc_write_leu16(buf + 8, d->sublevel);
        vsc_write_leu16(buf + 10, d->flags);
        vsc_write_leu16(buf + 12, d->id);

        if(mw_write(w, buf, CROC_MAP_DOOR_SIZE) < 0)
            return -1;
    }

    return 0;
}

static int write_point(MapWriter *w, const CrocMapPointLight *point, uint16_t num)
{
    uint8_t buf[CROC_MAP_POINT_LIGHT_SIZE];

    for(int i = 0; i < num; ++i) {
        const CrocMapPointLight *l = point + i;

        vsc_write_le32(buf + 0, l->x.v);
        vsc_write_le32(buf + 4, l->y.v);
        vsc_write_le32(buf + 8, l->z.v);

        croc_colour_write(buf + 12, &l->colour);

        vsc_write_le32(buf + 16, l->fade_from.v);
        vsc_write_le32(buf + 20, l->fade_to.v);

        if(mw_write(w, buf, CROC_MAP_POINT_LIGHT_SIZE) < 0)
            return -1;
    }

    return 0;
}

static int write_direct(MapWriter *w, const CrocMap *map)
{
    uint8_t  buf[CROC_MAP_DIRECT_LIGHT_SIZE * CROC_MAP_MAX_DIRECT_LIGHTS];
    uint8_t *tmp = buf;

    for(int i = 0; i < CROC_MAP_MAX_DIRECT_LIGHTS; ++i, tmp += CROC_MAP_DIRECT_LIGHT_SIZE) {
        const CrocMapDirectLight *l = map->direct_light + i;
        croc_vector_write(tmp + 0, &l->vector);
        croc_colour_write(tmp + 8, &l->colour);
    }

    return mw_write(w, buf, sizeof(buf));
}

/* Add the bytes of a value as they would appear in the file. */
static uint32_t checksum_leu32(uint32_t v)
{
    return (v & 0xFF) + ((v >> 8) & 0xFF) + ((v >> 16) & 0xFF) + ((v >> 24) & 0xFF);
}

int croc_map_write(FILE *f, const CrocMap *map)
{
    unsigned int wpc;
    long         startoffset, endoffset;
    MapWriter    w;
    uint32_t     checksum, size;

    if(f == NULL || map == NULL) {
        errno = EINVAL;
        return -1;
    }

    /* Get the total waypoint count. */
    wpc = 0;
    for(int i = 0; i < map->num_strats; ++i) {
        wpc += map->strat[i].num_waypoints;
    }

    if(wpc > UINT16_MAX) {
        errno = ERANGE;
        return -1;
    }

    if((startoffset = ftell(f)) < 0)
        return -1;

    /* Size, we fix this later. */
    if(vsc_fwrite_leu32(f, 0) != 1)
        goto iofail;

    /* The size field is accounted for separately, once it's known. */
    w.f        = f;
    w.checksum = 0;

    /* Version */
    if(mw_write_leu16(&w, 21) < 0)
        goto iofail;

    if(mw_write_leu16(&w, 0) < 0)
        goto iofail;

    if(write_mapstring(&w, map->path) < 0)
        goto iofail;

    if(mw_write_leu16(&w, (uint16_t)wpc) < 0)
        goto iofail;

    if(mw_write_leu16(&w, map->width) < 0)
        goto iofail;

    if(mw_write_leu16(&w, map->height) < 0)
        goto iofail;

    if(mw_write_leu16(&w, map->depth) < 0)
        goto iofail;

    if(mw_write_leu16(&w, (uint16_t)map->style) < 0)
        goto iofail;

    if(mw_write_leu32(&w, map->flags) < 0)
        goto iofail;

    if(mw_write_leu32(&w, map->cd_track) < 0)
        goto iofail;

    if(mw_write_leu32(&w, map->background) < 0)
        goto iofail;

    if(mw_write_leu32(&w, map->effect) < 0)
        goto iofail;

    if(mw_write_leu32(&w, map->wait) < 0)
        goto iofail;

    if(mw_write_leu32(&w, map->ambience) < 0)
        goto iofail;

    if(mw_write_leu16(&w, 0) < 0) /* pad */
        goto iofail;

    if(mw_write_leu16(&w, map->num_tracks) < 0)
        goto iofail;

    if(write_mapstring(&w, map->name) < 0)
        goto iofail;

    if(mw_write_le16(&w, map->start_rotation.v) < 0)
        goto iofail;

    if(write_tracks(&w, map->track, map->num_tracks) < 0)
        goto iofail;

    if(mw_write_leu16(&w, map->num_strats) < 0)
        goto iofail;

    if(write_strats(&w, map->strat, map->num_strats) < 0)
        goto iofail;

    if(mw_write_leu16(&w, map->num_doors) < 0)
        goto iofail;

    if(write_doors(&w, map->door, map->num_doors) < 0)
        goto iofail;

    if(mw_write_leu16(&w, map->num_point_lights) < 0)
        goto iofail;

    if(write_point(&w, map->point_light, map->num_point_lights) < 0)
        goto iofail;

    if(write_direct(&w, map) < 0)
        goto iofail;

    {
        uint8_t buf[CROC_COLOUR_SIZE];
        croc_colour_write(buf, &map->ambient_colour);

        if(mw_write(&w, buf, sizeof(buf)) < 0)
            goto iofail;
    }

    /* Write the size field. */

    if((endoffset = ftell(f)) < 0) /* Sets errno */
        return -1;

    if(endoffset - startoffset - 4 > UINT32_MAX) {
        errno = ERANGE;
        return -1;
    }

    size = (uint32_t)((endoffset - startoffset) - 4);

    if(fseek(f, startoffset, SEEK_SET) < 0)
        return -1;

    if(vsc_fwrite_leu32(f, size) != 1)
        goto iofail;

    /*
     * The checksum covers every byte before it, including the size field.
     * The size field is the only part written before its value was known.
     */
    checksum = w.checksum + checksum_leu32(size);

    if(fseek(f, 0, SEEK_END) < 0)
        return -1;

    if(vsc_fwrite_leu32(f, checksum) != 1)
        goto iofail;

    return 0;

iofail:
    errno = EIO;
    return -1;
}
