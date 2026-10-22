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
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <vsclib.h>
#include <cJSON.h>
#include <libcroc/wad.h>
#include <libcroc/util.h>

const char *const CrocWadPaths[] = {
    [CROC_WAD_NONE]              = "",
    [CROC_WAD_ANIMS]             = "anims",
    [CROC_WAD_MAPS]              = "maps",
    [CROC_WAD_OBJECTS]           = "objects",
    [CROC_WAD_SOUND]             = "sound",
    [CROC_WAD_TEXTURES]          = "textures",
    [CROC_WAD_FONTS]             = "fonts",
    [CROC_WAD_MATERIAL]          = "material",
    [CROC_WAD_MATERIAL_ICE]      = "material/ice",
    [CROC_WAD_MATERIAL_DESERT]   = "material/desert",
    [CROC_WAD_MATERIAL_WATER]    = "material/water",
    [CROC_WAD_MATERIAL_CASTLE]   = "material/castle",
    [CROC_WAD_MATERIAL_CAVE]     = "material/cave",
    [CROC_WAD_MATERIAL_FOREST]   = "material/forest",
    [CROC_WAD_MATERIAL_ICECAVE]  = "material/icecave",
    [CROC_WAD_MATERIAL_DUNGEON]  = "material/dungeon",
    [CROC_WAD_MATERIAL_ISLAND1]  = "material/island1",
    [CROC_WAD_MATERIAL_ISLAND2]  = "material/island2",
    [CROC_WAD_MATERIAL_ISLAND3]  = "material/island3",
    [CROC_WAD_MATERIAL_ISLAND4]  = "material/island4",
    [CROC_WAD_MATERIAL_ISLAND5]  = "material/island5",
    [CROC_WAD_MATERIAL_BOSS1]    = "material/boss1",
    [CROC_WAD_MATERIAL_BOSS2]    = "material/boss2",
    [CROC_WAD_MATERIAL_BOSS3]    = "material/boss3",
    [CROC_WAD_MATERIAL_BOSS4]    = "material/boss4",
    [CROC_WAD_MATERIAL_BOSS5]    = "material/boss5",
    [CROC_WAD_MATERIAL_BOSS6]    = "material/boss6",
    [CROC_WAD_MATERIAL_BOSS7]    = "material/boss7",
    [CROC_WAD_MATERIAL_BOSS8]    = "material/boss8",
    [CROC_WAD_MATERIAL_BOSS9]    = "material/boss9",
    [CROC_WAD_MATERIAL_INTRO]    = "material/intro",
    [CROC_WAD_MATERIAL_INTROJIG] = "material/intro",
    [CROC_WAD_MATERIAL_OUTRO]    = "material/outro",
    [CROC_WAD_PALETTES]          = "palettes",
    [CROC_WAD_STRATS]            = "strats",
};

/* Is the file a Saturn MPLOAD%02u.WAD? */
int croc_wad_is_mpload(const char *path, unsigned int *level)
{
    unsigned int _level;
    int          pos;
    char         c;
    const char  *filename = croc_util_get_filename(path);

    if(sscanf(filename, "%*1[mM]%*1[pP]%*1[lL]%*1[oO]%*1[aA]%*1[dD]%2u.%*1[wW]%*1[aA]%c%n", &_level, &c, &pos) != 2)
        return 0;

    /* sscanf doesn't like that last "%1[dD] for some reason. */
    if(c != 'd' && c != 'D')
        return 0;

    if(filename[pos] != '\0')
        return 0;

    if(level != NULL)
        *level = _level;

    return 1;
}

/* Is the file a PSX MAP%02u.WAD? */
int croc_wad_is_mapxx(const char *path, unsigned int *level)
{
    unsigned int _level;
    int          pos;
    char         c;
    const char  *filename = croc_util_get_filename(path);

    if(sscanf(filename, "%*1[mM]%*1[aA]%*1[pP]%2u.%*1[wW]%*1[aA]%c%n", &_level, &c, &pos) != 2)
        return 0;

    /* sscanf doesn't like that last "%1[dD] for some reason. */
    if(c != 'd' && c != 'D')
        return 0;

    if(filename[pos] != '\0')
        return 0;

    if(level != NULL)
        *level = _level;

    return 1;
}

#define CROC_WAD_IDX_FIELDS 5

typedef struct IdxParseState {
    size_t        entry_index;
    size_t        item_index;
    size_t        num_entries;
    CrocWadEntry *entries;
} IdxParseState;

/* Parse a bounded, unsigned decimal field. */
static int croc_wad_parse_u32(const char *s, const char *e, uint32_t *out)
{
    uint32_t v = 0;

    if(s == e)
        return -1;

    for(const char *p = s; p != e; ++p) {
        uint32_t d;

        if(*p < '0' || *p > '9')
            return -1;

        d = (uint32_t)(*p - '0');
        if(v > (UINT32_MAX - d) / 10)
            return -1;

        v = v * 10 + d;
    }

    *out = v;
    return 0;
}

static int croc_wad_parse_item(const char *s, const char *e, void *user)
{
    IdxParseState *idx = user;
    CrocWadEntry  *ent;

    if(idx->entry_index >= idx->num_entries || idx->item_index >= CROC_WAD_IDX_FIELDS)
        return VSC_ERROR(EINVAL);

    ent = idx->entries + idx->entry_index;

    switch(idx->item_index) {
        case 0: /* Filename */
            if(s == e)
                return VSC_ERROR(EINVAL);

            if(!(ent->filename = vsc_strdupr(s, e)))
                return VSC_ERROR(ENOMEM);
            break;

        case 1: /* File offset. */
            if(croc_wad_parse_u32(s, e, &ent->offset) < 0)
                return VSC_ERROR(EINVAL);
            break;

        case 2: /* Compressed size. */
            if(croc_wad_parse_u32(s, e, &ent->compressed_size) < 0)
                return VSC_ERROR(EINVAL);
            break;

        case 3: /* Uncompressed size. */
            if(croc_wad_parse_u32(s, e, &ent->uncompressed_size) < 0)
                return VSC_ERROR(EINVAL);
            break;

        case 4: /* Compression type. */
            if(e != s + 1)
                return VSC_ERROR(EINVAL);

            switch(*s) {
                case 'b':
                    ent->rle_type = CROC_WAD_RLE_BYTE;
                    break;
                case 'w':
                    ent->rle_type = CROC_WAD_RLE_WORD;
                    break;
                case 'u':
                    ent->rle_type = CROC_WAD_RLE_NONE;
                    break;
                default:
                    return VSC_ERROR(EINVAL);
            }
            break;
    }

    ++idx->item_index;
    return 0;
}

static int croc_wad_parse_line(const char *s, const char *e, void *user)
{
    int            r;
    IdxParseState *idx = user;

    /* Handle trailing CRs */
    if(e > s && *(e - 1) == '\r')
        --e;

    /* Skip empty lines. */
    if(s == e)
        return 0;

    if(idx->entry_index >= idx->num_entries)
        return VSC_ERROR(EINVAL);

    idx->item_index = 0;

    if((r = vsc_for_each_delim(s, e, ',', croc_wad_parse_item, idx)) < 0)
        return r;

    /* Reject short lines as well as those with trailing garbage. */
    if(idx->item_index != CROC_WAD_IDX_FIELDS)
        return VSC_ERROR(EINVAL);

    ++idx->entry_index;
    return 0;
}

int croc_wad_read_index(FILE *f, CrocWadEntry **_entries, size_t *num)
{
    void         *data = NULL;
    size_t        size = 0, max_entries = 0;
    const char   *start;
    CrocWadEntry *entries = NULL;
    IdxParseState idx;
    int           r;

    if(_entries == NULL || num == NULL || f == NULL)
        return VSC_ERROR(EINVAL);

    *_entries = NULL;
    *num      = 0;

    /* We need to do two passes, so just load the whole thing. */
    if((r = vsc_freadall(&data, &size, f)) < 0)
        return r;

    /*
     * Count the maximum number of entries. A final line without a trailing
     * newline is still an entry, so account for it as well.
     */
    start = data;
    for(size_t i = 0; i < size; ++i) {
        if(start[i] == '\n')
            ++max_entries;
    }

    if(size > 0 && start[size - 1] != '\n')
        ++max_entries;

    if(max_entries == 0) {
        vsc_free(data);
        *_entries = NULL;
        *num      = 0;
        return 0;
    }

    if((entries = vsc_calloc(max_entries, sizeof(CrocWadEntry))) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    idx.item_index  = 0;
    idx.entry_index = 0;
    idx.num_entries = max_entries;
    idx.entries     = entries;
    if((r = vsc_for_each_delim(start, start + size, '\n', croc_wad_parse_line, &idx)) < 0)
        goto fail;

    vsc_free(data);
    *_entries = entries;
    *num      = idx.entry_index;
    return 0;

fail:
    if(entries) {
        size_t nfree = idx.entry_index;

        /* Include the entry that was being parsed when the error hit. */
        if(nfree < idx.num_entries)
            ++nfree;

        croc_wad_free_index(entries, nfree);
    }

    if(data)
        vsc_free(data);

    return r;
}

void croc_wad_free_index(CrocWadEntry *entries, size_t num)
{
    if(entries == NULL)
        return;

    for(size_t i = 0; i < num; ++i) {
        if(entries[i].filename)
            vsc_free(entries[i].filename);
    }

    vsc_free(entries);
}

cJSON *croc_wad_index_write_json(const CrocWadEntry *entries, size_t count)
{
    cJSON      *jarr, *jent;
    const char *rle = NULL;

    if((jarr = cJSON_CreateArray()) == NULL)
        return NULL;

    for(size_t i = 0; i < count; ++i) {
        const CrocWadEntry *e = entries + i;

        if((jent = cJSON_CreateObject()) == NULL)
            goto fail;

        if(!cJSON_AddItemToArray(jarr, jent))
            goto fail;

        if(cJSON_AddStringToObject(jent, "name", e->filename) == NULL)
            goto fail;

        if(cJSON_AddNumberToObject(jent, "offset", e->offset) == NULL)
            goto fail;

        if(cJSON_AddNumberToObject(jent, "compressed_size", e->compressed_size) == NULL)
            goto fail;

        if(cJSON_AddNumberToObject(jent, "uncompressed_size", e->uncompressed_size) == NULL)
            goto fail;

        switch(e->rle_type) {
            case CROC_WAD_RLE_BYTE:
                rle = "byte";
                break;
            case CROC_WAD_RLE_WORD:
                rle = "word";
                break;
            case CROC_WAD_RLE_NONE:
                rle = "none";
                break;
            default:
                goto fail;
        }
        if(cJSON_AddStringToObject(jent, "rle_type", rle) == NULL)
            goto fail;
    }

    return jarr;

fail:
    cJSON_Delete(jarr);
    return NULL;
}

int croc_wad_load_entry(FILE *wad, const CrocWadEntry *entry, void **buf)
{
    void  *cbuf = NULL, *ubuf = NULL;
    int    r;
    size_t bufsize;

    if(wad == NULL || entry == NULL || buf == NULL)
        return VSC_ERROR(EINVAL);

    /* An uncompressed entry must be read and written with the same size. */
    if(entry->rle_type == CROC_WAD_RLE_NONE && entry->compressed_size != entry->uncompressed_size)
        return VSC_ERROR(EINVAL);

    if((cbuf = vsc_malloc(entry->compressed_size)) == NULL)
        return VSC_ERROR(ENOMEM);

    /*
     * A word-sized run only ever produces whole words, so an odd declared
     * size means the stream carries a padding byte. Byte-sized runs are
     * taken as-is.
     */
    bufsize = entry->uncompressed_size;
    if(entry->rle_type == CROC_WAD_RLE_WORD && (bufsize & 1))
        ++bufsize;

    if(entry->rle_type != CROC_WAD_RLE_NONE && !(ubuf = vsc_malloc(bufsize))) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    if((r = vsc_fseeko(wad, entry->offset, SEEK_SET)) < 0)
        goto fail;

    if(entry->compressed_size > 0 && fread(cbuf, entry->compressed_size, 1, wad) != 1) {
        r = VSC_ERROR(EIO);
        goto fail;
    }

    if(entry->rle_type == CROC_WAD_RLE_NONE) {
        vsc_free(ubuf);
        ubuf = cbuf;
        cbuf = NULL;
        r    = 0;
    } else if(entry->rle_type == CROC_WAD_RLE_BYTE) {
        r = croc_wad_decompressb(ubuf, cbuf, entry->compressed_size, bufsize);
    } else if(entry->rle_type == CROC_WAD_RLE_WORD) {
        r = croc_wad_decompressw(ubuf, cbuf, entry->compressed_size, bufsize);
    } else {
        r = VSC_ERROR(EOVERFLOW);
    }

    if(r < 0)
        goto fail;

    if(cbuf)
        vsc_free(cbuf);

    *buf = ubuf;
    return 0;

fail:
    if(ubuf)
        vsc_free(ubuf);

    if(cbuf)
        vsc_free(cbuf);

    return r;
}

/* FIXME: This should be in vsclib */
#if defined(_MSC_VER)
#define strcasecmp stricmp
#endif

static int index_sort(const void *a, const void *b)
{
    const CrocWadEntry *ia = a;
    const CrocWadEntry *ib = b;
    return strcasecmp(ia->filename, ib->filename);
}

static int index_compare(const void *key, const void *elem)
{
    const char         *name  = key;
    const CrocWadEntry *entry = elem;
    return strcasecmp(name, entry->filename);
}

int croc_wadfs_open(CrocWadFs **fs, const char *base)
{
    CrocWadFs *wadfs = NULL;
    FILE      *fp    = NULL;
    int        r     = VSC_ERROR(EINVAL);

    if(fs == NULL || base == NULL)
        return VSC_ERROR(EINVAL);

    if((wadfs = vsc_calloc(1, sizeof(CrocWadFs))) == NULL)
        return VSC_ERROR(ENOMEM);

    if((wadfs->idx_path = vsc_asprintf("%s.idx", base)) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    if((wadfs->wad_path = vsc_asprintf("%s.wad", base)) == NULL) {
        r = VSC_ERROR(ENOMEM);
        goto fail;
    }

    if((r = vsc_fopen(wadfs->idx_path, "rb", &fp)) < 0)
        goto fail;

    if((r = croc_wad_read_index(fp, &wadfs->entries, &wadfs->num_entries)) < 0)
        goto fail;

    /* Sort them for quick bsearch()'ing. */
    if(wadfs->num_entries > 0)
        qsort(wadfs->entries, wadfs->num_entries, sizeof(CrocWadEntry), index_sort);

    fclose(fp);
    fp = NULL;

    if((r = vsc_fopen(wadfs->wad_path, "rb", &wadfs->wad)) < 0)
        goto fail;

    *fs = wadfs;
    return 0;

fail:
    if(fp != NULL)
        fclose(fp);

    croc_wadfs_close(wadfs);
    return r;
}

int croc_wadfs_load(CrocWadFs *fs, const char *name, void **data, const CrocWadEntry **const _entry)
{
    CrocWadEntry *entry;
    int           r;

    if(fs == NULL || name == NULL || data == NULL)
        return VSC_ERROR(EINVAL);

    if(fs->num_entries == 0)
        return VSC_ERROR(ENOENT);

    if((entry = bsearch(name, fs->entries, fs->num_entries, sizeof(CrocWadEntry), index_compare)) == NULL) {
        return VSC_ERROR(ENOENT);
    }

    if((r = croc_wad_load_entry(fs->wad, entry, data)) < 0)
        return r;

    if(_entry != NULL)
        *_entry = entry;

    return 0;
}

void croc_wadfs_close(CrocWadFs *fs)
{
    if(fs == NULL)
        return;

    if(fs->wad != NULL)
        fclose(fs->wad);

    croc_wad_free_index(fs->entries, fs->num_entries);

    if(fs->wad_path != NULL)
        vsc_free(fs->wad_path);

    if(fs->idx_path != NULL)
        vsc_free(fs->idx_path);

    vsc_free(fs);
}
