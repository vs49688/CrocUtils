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

#include <libcroc/map.h>
#include <libcroc/vec.h>
#include <libcroc/col.h>

/* Read an 8-bit length-prefixed string. */
static int read_mapstring(FILE *f, char *buf)
{
    uint8_t l;

    l = vsc_fread_uint8(f);
    if(feof(f) || ferror(f)) {
        errno = EIO;
        return -1;
    }

    if(l == 0) {
        *buf = '\0';
        return l;
    }

    if(fread(buf, l, 1, f) != 1) {
        errno = EIO;
        return -1;
    }

    buf[l] = '\0';

    return l;
}

static CrocMapTrack *read_tracks(FILE *f, uint16_t version, uint16_t num_tracks)
{
    CrocMapTrack *tracks = NULL;
    size_t        size   = version >= 21 ? CROC_MAP_TRACK_SIZE : CROC_MAP_TRACK_SIZE_PREV21;

    if((tracks = vsc_calloc(num_tracks, sizeof(CrocMapTrack))) == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    for(int i = 0; i < num_tracks; ++i) {
        CrocMapTrack *t = tracks + i;
        uint8_t       tmp[CROC_MAP_TRACK_SIZE];
        if(fread(&tmp, size, 1, f) != 1) {
            vsc_free(tracks);
            errno = EIO;
            return NULL;
        }

        t->x     = vsc_read_leu16(tmp + 0);
        t->y     = vsc_read_leu16(tmp + 2);
        t->z     = vsc_read_leu16(tmp + 4);
        t->yr.v  = vsc_read_le16(tmp + 6);
        t->index = vsc_read_leu16(tmp + 8);

        if(version >= 21) {
            t->reserved0 = vsc_read_leu16(tmp + 10);
            t->reserved1 = vsc_read_leu16(tmp + 12);
        } else {
            t->reserved0 = 0;
            t->reserved1 = 0;
        }
    }

    errno = 0;
    return tracks;
}

static void croc_mapstrat_free(CrocMapStrat *s, size_t count)
{
    if(s == NULL)
        return;

    for(size_t i = 0; i < count; ++i) {
        CrocMapStrat *ms = s + i;

        if(ms->waypoint != NULL)
            vsc_free(ms->waypoint);
    }

    vsc_free(s);
}

static int read_strat_v12(FILE *f, CrocMapStrat *s)
{
    uint16_t nparam;

    nparam = vsc_fread_leu16(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        return -1;
    }

    if(nparam > CROC_MAP_MAX_PARAMS) {
        errno = ERANGE;
        return -1;
    }

    if(fread(s->params, sizeof(uint32_t), nparam, f) != nparam) {
        errno = EIO;
        return -1;
    }

    for(int p = nparam; p < CROC_MAP_MAX_PARAMS; ++p)
        s->params[p] = 0;

    s->x.v  = vsc_fread_leu32(f);
    s->y.v  = vsc_fread_leu32(f);
    s->z.v  = vsc_fread_leu32(f);
    s->xr.v = vsc_fread_leu16(f);
    s->yr.v = vsc_fread_leu16(f);
    s->zr.v = vsc_fread_leu16(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        return -1;
    }

    return 0;
}

static int read_strat(FILE *f, CrocMapStrat *s)
{
    if(fread(s->params, sizeof(uint32_t), CROC_MAP_MAX_PARAMS, f) != CROC_MAP_MAX_PARAMS) {
        errno = EIO;
        return -1;
    }

    s->x.v  = vsc_fread_le32(f);
    s->y.v  = vsc_fread_le32(f);
    s->z.v  = vsc_fread_le32(f);
    s->xr.v = vsc_fread_le16(f);
    s->yr.v = vsc_fread_le16(f);
    s->zr.v = vsc_fread_le16(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        return -1;
    }

    return 0;
}

static CrocMapStrat *read_strats(FILE *f, uint16_t format, uint16_t num_strats)
{
    CrocMapStrat *strats = NULL;
    int           err    = 0;

    if((strats = vsc_calloc(num_strats, sizeof(CrocMapStrat))) == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    for(int i = 0; i < num_strats; ++i) {
        CrocMapStrat *s = strats + i;
        if(format == CROC_MAP_FMT_NORMAL)
            err = read_strat(f, s);
        else
            err = read_strat_v12(f, s);

        if(err < 0) {
            err = errno;
            goto fail;
        }

        for(int p = 0; p < CROC_MAP_MAX_PARAMS; ++p)
            s->params[p] = vsc_leu32_to_native(s->params[p]);

        /* Strats must have names. */
        if(read_mapstring(f, s->name) <= 0) {
            err = EIO;
            goto fail;
        }

        s->num_waypoints = vsc_fread_leu16(f);
        if(feof(f) || ferror(f)) {
            err = EIO;
            goto fail;
        }

        if((s->waypoint = vsc_calloc(s->num_waypoints, sizeof(CrocMapWaypoint))) == NULL) {
            err = ENOMEM;
            goto fail;
        }

        for(int w = 0; w < s->num_waypoints; ++w) {
            CrocMapWaypoint *wp = s->waypoint + w;
            uint8_t          buf[CROC_MAP_WAYPOINT_SIZE];

            if(fread(buf, sizeof(buf), 1, f) != 1) {
                err = EIO;
                goto fail;
            }

            wp->x.v = vsc_read_le32(buf + 0);
            wp->y.v = vsc_read_le32(buf + 4);
            wp->z.v = vsc_read_le32(buf + 8);
            wp->var = vsc_read_leu32(buf + 12);
        }
    }

    errno = 0;
    return strats;

fail:
    croc_mapstrat_free(strats, num_strats);
    errno = err;
    return NULL;
}

static CrocMapDoor *read_doors(FILE *f, uint16_t num_doors, size_t recsize)
{
    CrocMapDoor *doors = NULL;
    uint8_t      buf[CROC_MAP_DOOR_SIZE];

    if((doors = vsc_calloc(num_doors, sizeof(CrocMapDoor))) == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    for(int i = 0; i < num_doors; ++i) {
        CrocMapDoor *d = doors + i;

        if(fread(buf, recsize < CROC_MAP_DOOR_SIZE ? recsize : CROC_MAP_DOOR_SIZE, 1, f) != 1) {
            vsc_free(doors);
            errno = EIO;
            return NULL;
        }

        /* Later records carry a tail after the common door fields. */
        if(recsize > CROC_MAP_DOOR_SIZE && fseek(f, (long)(recsize - CROC_MAP_DOOR_SIZE), SEEK_CUR) < 0) {
            vsc_free(doors);
            errno = EIO;
            return NULL;
        }

        d->x        = vsc_read_leu16(buf + 0);
        d->y        = vsc_read_leu16(buf + 2);
        d->z        = vsc_read_leu16(buf + 4);
        d->level    = vsc_read_leu16(buf + 6);
        d->sublevel = vsc_read_leu16(buf + 8);
        d->flags    = vsc_read_leu16(buf + 10);
        d->id       = recsize >= CROC_MAP_DOOR_SIZE ? vsc_read_leu16(buf + 12) : 0;
    }

    errno = 0;
    return doors;
}

static CrocMapPointLight *read_point(FILE *f, uint16_t num)
{
    CrocMapPointLight *point = NULL;
    uint8_t            buf[CROC_MAP_POINT_LIGHT_SIZE];

    if((point = vsc_calloc(num, sizeof(CrocMapPointLight))) == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    for(int i = 0; i < num; ++i) {
        CrocMapPointLight *l = point + i;

        if(fread(buf, CROC_MAP_POINT_LIGHT_SIZE, 1, f) != 1) {
            vsc_free(point);
            errno = EIO;
            return NULL;
        }

        l->x.v = vsc_read_le32(buf + 0);
        l->y.v = vsc_read_le32(buf + 4);
        l->z.v = vsc_read_le32(buf + 8);

        croc_colour_read(buf + 12, &l->colour);

        l->fade_from.v = vsc_read_le32(buf + 16);
        l->fade_to.v   = vsc_read_le32(buf + 20);
    }

    return point;
}

static CrocMapDirectLight *read_direct(FILE *f, CrocMap *map)
{
    uint8_t buf[CROC_MAP_DIRECT_LIGHT_SIZE * CROC_MAP_MAX_DIRECT_LIGHTS];

    if(fread(buf, CROC_MAP_DIRECT_LIGHT_SIZE, CROC_MAP_MAX_DIRECT_LIGHTS, f) != CROC_MAP_MAX_DIRECT_LIGHTS) {
        errno = EIO;
        return NULL;
    }

    uint8_t *tmp = buf;
    for(int i = 0; i < CROC_MAP_MAX_DIRECT_LIGHTS; ++i, tmp += CROC_MAP_DIRECT_LIGHT_SIZE) {
        CrocMapDirectLight *l = map->direct_light + i;
        croc_vector_read(tmp + 0, &l->vector);
        croc_colour_read(tmp + 8, &l->colour);
    }

    return map->direct_light;
}

void croc_map_free(CrocMap *map)
{
    if(map == NULL)
        return;

    if(map->point_light)
        vsc_free(map->point_light);

    if(map->door)
        vsc_free(map->door);

    croc_mapstrat_free(map->strat, map->num_strats);

    if(map->track)
        vsc_free(map->track);

    croc_map_init(map);
}

int croc_map_read(FILE *f, CrocMap *map)
{
    uint16_t tmp;
    int      err = 0;
    long     stratstart;
    uint8_t  buf[CROC_MAP_INFO_SIZE];

    croc_map_free(map);

    memset(map, 0, sizeof(CrocMap));

    tmp = vsc_fread_leu16(f);

    if(tmp == 12) {
        map->_format  = CROC_MAP_FMT_V12_OLD;
        map->_version = 12;
        vsc_fread_uint8(f); /* pad */
    } else if(tmp >= 4 && tmp <= 9) {
        /* Early maps: version, then the path string with no pad byte. */
        map->_format  = CROC_MAP_FMT_EARLY;
        map->_version = tmp;
    } else {
        /* Skip the rest of the size. */
        vsc_fread_leu16(f);

        map->_version = vsc_fread_leu16(f);
        if(map->_version == 12 || map->_version == 20 || map->_version == 21)
            map->_format = CROC_MAP_FMT_NORMAL;
        else
            map->_format = CROC_MAP_FMT_INVALID;

        vsc_fread_leu16(f); /* pad */
    }

    if(feof(f) || ferror(f)) {
        errno = EIO;
        goto fail;
    }

    if(map->_format == CROC_MAP_FMT_INVALID) {
        errno = EINVAL;
        goto fail;
    }

    if(read_mapstring(f, map->path) < 0)
        goto fail;

    {
        size_t info_size = CROC_MAP_INFO_SIZE;
        int    o_w = 2, o_h = 4, o_d = 6, o_style = 8, o_flags = 10, o_cd = 14;
        int    o_bg = 18, o_effect = 22, o_wait = 26, o_amb = 30, o_ntrk = 36;

        /*
         * The early info block is the modern one with fields progressively
         * removed from the front: v6 drops the waypoint total, v4/v5 also
         * drop the ambience value.
         */
        if(map->_format == CROC_MAP_FMT_EARLY) {
            if(map->_version >= 7) {
                info_size = CROC_MAP_INFO_SIZE;
            } else if(map->_version == 6) {
                info_size = 36;
                o_w       = 0;
                o_h       = 2;
                o_d       = 4;
                o_style   = 6;
                o_flags   = 8;
                o_cd      = 12;
                o_bg      = 16;
                o_effect  = 20;
                o_wait    = 24;
                o_amb     = 28;
                o_ntrk    = 34;
            } else {
                info_size = 32;
                o_w       = 0;
                o_h       = 2;
                o_d       = 4;
                o_style   = 6;
                o_flags   = 8;
                o_cd      = 12;
                o_bg      = 16;
                o_effect  = 20;
                o_wait    = 24;
                o_amb     = -1;
                o_ntrk    = 30;
            }
        }

        if(fread(buf, info_size, 1, f) != 1) {
            errno = EIO;
            goto fail;
        }

        map->width      = vsc_read_leu16(buf + o_w);
        map->height     = vsc_read_leu16(buf + o_h);
        map->depth      = vsc_read_leu16(buf + o_d);
        map->style      = vsc_read_leu16(buf + o_style);
        map->flags      = vsc_read_leu32(buf + o_flags);
        map->cd_track   = vsc_read_leu32(buf + o_cd);
        map->background = vsc_read_leu32(buf + o_bg);
        map->effect     = vsc_read_leu32(buf + o_effect);
        map->wait       = vsc_read_leu32(buf + o_wait);
        map->ambience   = o_amb >= 0 ? (CrocMapAmbience)vsc_read_leu32(buf + o_amb) : CROC_MAP_AMBI_NONE;
        map->num_tracks = vsc_read_leu16(buf + o_ntrk);
    }

    if(map->style >= CROC_MAP_STYLE_MAX) {
        errno = EIO;
        goto fail;
    }

    if(map->effect >= CROC_MAP_EFFECT_MAX) {
        errno = EIO;
        goto fail;
    }

    if(map->ambience >= CROC_MAP_AMBI_MAX) {
        errno = EIO;
        goto fail;
    }

    if(read_mapstring(f, map->name) < 0)
        goto fail;

    if(map->_format == CROC_MAP_FMT_EARLY) {
        /* 20-byte start record followed by a fixed 70-byte block. */
        map->start_rotation.v = 0;

        if(fseek(f, 90, SEEK_CUR) < 0) {
            errno = EIO;
            goto fail;
        }
    } else {
        map->start_rotation.v = vsc_fread_le16(f);

        if(feof(f) || ferror(f)) {
            errno = EIO;
            goto fail;
        }
    }

    if((map->track = read_tracks(f, map->_version, map->num_tracks)) == NULL)
        goto fail;

    map->num_strats = vsc_fread_leu16(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        goto fail;
    }

    if((stratstart = ftell(f)) < 0)
        goto fail;

    if((map->strat = read_strats(f, map->_format, map->num_strats)) == NULL) {
        /*
         * If reading fails, and we're a CROC_MAP_FMT_NORMAL, version 12 map,
         * we might actually be a CROC_MAP_FMT_V12.
         *
         * This is nasty, but there's no other way to check.
         */
        if(map->_version != 12 || map->_format != CROC_MAP_FMT_NORMAL || ferror(f))
            goto fail;

        if(fseek(f, stratstart, SEEK_SET) < 0)
            goto fail;

        map->_format = CROC_MAP_FMT_V12;
        if((map->strat = read_strats(f, map->_format, map->num_strats)) == NULL)
            goto fail;
    }

    map->num_doors = vsc_fread_leu16(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        goto fail;
    }

    {
        size_t door_size = CROC_MAP_DOOR_SIZE;

        if(map->_format == CROC_MAP_FMT_EARLY) {
            switch(map->_version) {
                case 7:
                    door_size = 12;
                    break;
                case 8:
                    door_size = 14;
                    break;
                case 9:
                    door_size = 32;
                    break;
                default:
                    door_size = 14;
                    break; /* v4-v6: not established */
            }
        }

        if((map->door = read_doors(f, map->num_doors, door_size)) == NULL)
            goto fail;
    }

    if(map->_format == CROC_MAP_FMT_EARLY) {
        /* Early maps have no light sections and always carry a checksum. */
        map->_checksum = vsc_fread_leu32(f);

        if(feof(f) || ferror(f)) {
            errno = EIO;
            goto fail;
        }

        return 0;
    }

    map->num_point_lights = vsc_fread_leu16(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        goto fail;
    }

    if((map->point_light = read_point(f, map->num_point_lights)) == NULL)
        goto fail;

    if(read_direct(f, map) == NULL)
        goto fail;

    if(croc_colour_fread(f, &map->ambient_colour) == NULL) {
        /*
         * Only the old v12 format may be missing the ambient colour;
         * anything else is a truncated or corrupt map.
         */
        if(map->_format != CROC_MAP_FMT_V12_OLD || ferror(f))
            goto fail;

        map->ambient_colour.r   = 64;
        map->ambient_colour.g   = 64;
        map->ambient_colour.b   = 64;
        map->ambient_colour.pad = 0;

        map->_format = CROC_MAP_FMT_V12_OLD_NOAMBIENT;
    }

    /*
     * Checksum is literally a sum of all the bytes in the file -.-.
     * Not every build writes one, so a missing checksum is tolerated.
     */
    map->_checksum = 0;
    if(map->_format == CROC_MAP_FMT_NORMAL || map->_format == CROC_MAP_FMT_V12) {
        if(!feof(f)) {
            map->_checksum = vsc_fread_leu32(f);

            if(ferror(f)) {
                errno = EIO;
                goto fail;
            }
        }
    }

    /* NB: Nothing checks the checksum's value. */

    return 0;

fail:
    err = errno;
    croc_map_free(map);
    errno = err;
    return -1;
}
