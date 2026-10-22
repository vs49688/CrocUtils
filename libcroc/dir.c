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
#include <stdlib.h>
#include <vsclib.h>
#include <cJSON.h>
#include <libcroc/checksum.h>
#include <libcroc/dir.h>

static int croc_dir_write_entry(const CrocDirEntry *d, FILE *f, int big, uint32_t *ck)
{
    uint8_t  buf[CROC_DIRENTRY_SIZE];
    uint32_t sr = (d->size & 0xFFFFFF) | ((uint32_t)d->restart << 24);

    memcpy(buf + 0, d->name, CROC_DIRENTRY_NAME_SIZE);
    if(big) {
        vsc_write_beu32(buf + 12, sr);
        vsc_write_beu32(buf + 16, d->offset);
        vsc_write_beu32(buf + 20, d->usage);
    } else {
        vsc_write_leu32(buf + 12, sr);
        vsc_write_leu32(buf + 16, d->offset);
        vsc_write_leu32(buf + 20, d->usage);
    }

    if(fwrite(buf, CROC_DIRENTRY_SIZE, 1, f) != 1)
        return VSC_ERROR(EIO);

    croc_checksum_append(ck, buf, CROC_DIRENTRY_SIZE);
    return 0;
}

static int croc_dir_read_entry(CrocDirEntry *d, FILE *f, int big, int oldstyle)
{
    uint8_t  buf[CROC_DIRENTRY_SIZE];
    uint32_t sr;

    if(fread(buf, CROC_DIRENTRY_SIZE, 1, f) != 1)
        return VSC_ERROR(EIO);

    memcpy(d->name, buf, CROC_DIRENTRY_NAME_SIZE);
    d->name[CROC_DIRENTRY_NAME_SIZE] = '\0';
    if(big) {
        sr        = vsc_read_beu32(buf + 12);
        d->offset = vsc_read_beu32(buf + 16);
        d->usage  = vsc_read_beu32(buf + 20);
    } else {
        sr        = vsc_read_leu32(buf + 12);
        d->offset = vsc_read_leu32(buf + 16);
        d->usage  = vsc_read_leu32(buf + 20);
    }

    d->size    = sr & 0x00FFFFFF;
    d->restart = (uint8_t)((sr >> 24) & 0xFF);

    /*
     * Old-style directories store the sector rather than a byte offset.
     * Convert it to an offset.
     */
    if(oldstyle)
        d->offset *= CROC_DIRENTRY_SECTOR_SIZE;

    return 0;
}

/*
 * Work out which directory layout a header value describes.
 *
 * - Old-style: the header is the byte size of the entry table, and offsets
 *   are in sectors.
 * - New-style: the header is the entry count, and offsets are in bytes.
 *
 * Both may carry a trailing checksum. When the stream size is known, the
 * header value and the size must agree exactly; that is the only reliable
 * way to tell a byte size from a count, since either can exceed 65535.
 */
/*
 * Work out which directory layout a header value describes.
 *
 * - Old-style: the header is the byte size of the entry table, and offsets
 *   are in sectors.
 * - New-style: the header is the entry count, and offsets are in bytes.
 *
 * Either may carry a trailing checksum. An exact size match is preferred;
 * otherwise the layout whose table comes closest to the end of the stream
 * wins, so that sector padding after the table is tolerated.
 */
static int croc_dir_classify(uint32_t raw, uint64_t avail, const int probe_old[2], uint32_t *n, int *big, int *oldstyle,
                             int *tail)
{
    uint32_t cands[2] = {raw, vsc_swap_uint32(raw)};
    uint64_t best     = 0;
    int      found = 0, best_score = -1;

    for(int bi = 0; bi < 2; ++bi) {
        uint32_t c = cands[bi];

        for(int variant = 0; variant < 2; ++variant) {
            uint64_t base;
            uint32_t count;

            if(variant == 0) {
                /* Old-style: the header is the byte size of the entry table. */
                if(c % CROC_DIRENTRY_SIZE != 0)
                    continue;

                base  = 4 + (uint64_t)c;
                count = c / CROC_DIRENTRY_SIZE;
            } else {
                /* New-style: the header is the entry count. */
                base  = 4 + (uint64_t)c * CROC_DIRENTRY_SIZE;
                count = c;
            }

            if(base > avail)
                continue;

            {
                uint64_t surplus = avail - base;
                int      exact   = (surplus == 0 || surplus == 4);
                int      probe   = 1;

                /*
                 * When neither layout matches the file size exactly, the
                 * first two entries say which one it is: sector offsets are
                 * smaller than the preceding byte size, byte offsets are not.
                 */
                if(probe_old[bi] >= 0)
                    probe = ((variant == 0) == (probe_old[bi] != 0));

                {
                    int score = (exact ? 2 : 0) + probe;

                    if(!found || score > best_score || (score == best_score && base > best)) {
                        found      = 1;
                        best_score = score;
                        best       = base;

                        *n        = count;
                        *big      = bi;
                        *oldstyle = (variant == 0);
                        *tail     = (surplus >= 4);
                    }
                }
            }
        }
    }

    return found ? 0 : -1;
}

int croc_dir_read(FILE *f, CrocDirEntry **entry, size_t *count, int *old)
{
    vsc_off_t     start, end;
    uint64_t      avail = 0;
    uint32_t      raw, n   = 0;
    int           ret, big = 0, oldstyle = 0, tail = 1, seekable = 0;
    CrocDirEntry *entries = NULL;

    if(entry == NULL || f == NULL || count == NULL)
        return VSC_ERROR(EINVAL);

    if((start = vsc_ftello(f)) >= 0 && vsc_fseeko(f, 0, SEEK_END) == 0) {
        if((end = vsc_ftello(f)) >= 0 && end > start) {
            avail    = (uint64_t)(end - start);
            seekable = 1;
        }

        if(vsc_fseeko(f, start, SEEK_SET) < 0)
            return VSC_ERROR(EIO);
    }

    raw = vsc_fread_leu32(f);

    if(feof(f) || ferror(f))
        return VSC_ERROR(EIO);

    if(seekable) {
        int probe_old[2] = {-1, -1};

        if(avail < 4)
            return VSC_ERROR(EIO);

        /*
         * Peek at the first two entries to break a tie between the layouts
         * when the table is followed by padding. Restore the position after.
         */
        if(avail >= 4 + 2 * CROC_DIRENTRY_SIZE) {
            vsc_off_t pos = vsc_ftello(f);
            uint8_t   pb[2 * CROC_DIRENTRY_SIZE];

            if(pos >= 0 && fread(pb, sizeof(pb), 1, f) == 1) {
                for(int bi = 0; bi < 2; ++bi) {
                    uint32_t sr0  = bi ? vsc_read_beu32(pb + 12) : vsc_read_leu32(pb + 12);
                    uint32_t off1 = bi ? vsc_read_beu32(pb + 24 + 16) : vsc_read_leu32(pb + 24 + 16);

                    probe_old[bi] = (off1 < (sr0 & 0xFFFFFF));
                }
            }

            if(pos < 0 || vsc_fseeko(f, pos, SEEK_SET) < 0)
                return VSC_ERROR(EIO);
        }

        if(croc_dir_classify(raw, avail, probe_old, &n, &big, &oldstyle, &tail) < 0)
            return VSC_ERROR(EINVAL);
    } else {
        /* Without a size, prefer a count and fall back to a byte size. */
        uint32_t s = vsc_swap_uint32(raw);

        if(raw <= 0xFFFF) {
            n        = raw;
            big      = 0;
            oldstyle = 0;
        } else if(raw % CROC_DIRENTRY_SIZE == 0) {
            n        = raw / CROC_DIRENTRY_SIZE;
            big      = 0;
            oldstyle = 1;
        } else if(s <= 0xFFFF) {
            n        = s;
            big      = 1;
            oldstyle = 0;
        } else if(s % CROC_DIRENTRY_SIZE == 0) {
            n        = s / CROC_DIRENTRY_SIZE;
            big      = 1;
            oldstyle = 1;
        } else {
            return VSC_ERROR(EINVAL);
        }
    }

    if(n == 0) {
        if(old != NULL)
            *old = oldstyle;

        *count = 0;
        *entry = NULL;
        return 0;
    }

    if((entries = vsc_calloc(n, sizeof(CrocDirEntry))) == NULL)
        return VSC_ERROR(ENOMEM);

    for(uint32_t i = 0; i < n; ++i) {
        if(croc_dir_read_entry(entries + i, f, big, oldstyle) < 0) {
            ret = VSC_ERROR(EIO);
            goto done;
        }
    }

    /* Consume the trailing checksum when there is one. */
    if(tail)
        (void)vsc_fread_leu32(f);

    if(old != NULL)
        *old = oldstyle;

    *count = n;
    *entry = entries;
    return 0;
done:

    if(entries != NULL)
        vsc_free(entries);

    return ret;
}

int croc_dir_write(FILE *f, const CrocDirEntry *entries, size_t count, int big)
{
    uint8_t  hdr[4];
    uint32_t ck = 0;
    int      ret;

    if(f == NULL || (entries == NULL && count != 0))
        return VSC_ERROR(EINVAL);

    if(count > UINT32_MAX)
        return VSC_ERROR(ERANGE);

    /*
     * The trailing checksum is the byte sum of the header and every entry.
     * Both observed directory layouts carry it; files without it are still
     * accepted on read.
     */
    if(big)
        vsc_write_beu32(hdr, (uint32_t)count);
    else
        vsc_write_leu32(hdr, (uint32_t)count);

    if(fwrite(hdr, sizeof(hdr), 1, f) != 1)
        return VSC_ERROR(EIO);

    croc_checksum_append(&ck, hdr, sizeof(hdr));

    for(size_t i = 0; i < count; ++i) {
        if((ret = croc_dir_write_entry(entries + i, f, big, &ck)) < 0)
            return ret;
    }

    if(big)
        vsc_write_beu32(hdr, ck);
    else
        vsc_write_leu32(hdr, ck);

    if(fwrite(hdr, sizeof(hdr), 1, f) != 1)
        return VSC_ERROR(EIO);

    return 0;
}

cJSON *croc_dir_write_json(const CrocDirEntry *entries, size_t count)
{
    cJSON *jarr, *jent;

    if((jarr = cJSON_CreateArray()) == NULL)
        return NULL;

    for(size_t i = 0; i < count; ++i) {
        const CrocDirEntry *e = entries + i;

        if((jent = cJSON_CreateObject()) == NULL)
            goto fail;

        if(!cJSON_AddItemToArray(jarr, jent))
            goto fail;

        if(cJSON_AddStringToObject(jent, "name", e->name) == NULL)
            goto fail;

        if(cJSON_AddNumberToObject(jent, "size", e->size) == NULL)
            goto fail;

        if(cJSON_AddNumberToObject(jent, "restart", e->restart) == NULL)
            goto fail;

        if(cJSON_AddNumberToObject(jent, "offset", e->offset) == NULL)
            goto fail;

        if(cJSON_AddNumberToObject(jent, "usage", e->usage) == NULL)
            goto fail;
    }

    return jarr;

fail:
    cJSON_Delete(jarr);
    return NULL;
}
