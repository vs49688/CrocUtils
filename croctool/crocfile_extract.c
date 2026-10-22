/*
 * CrocUtils - Copyright (C) 2021 Zane van Iperen.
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
#include <stdlib.h>
#include <errno.h>
#include <cJSON.h>
#include <vsclib.h>
#include <libcroc/dir.h>
#include <libcroc/util.h>

static int write_manifest(const char *path, const CrocDirEntry *entries, size_t count)
{
    FILE  *f   = NULL;
    cJSON *j   = NULL;
    char  *s   = NULL;
    int    ret = -1, errno_;

    if((j = croc_dir_write_json(entries, count)) == NULL) {
        errno = ENOMEM;
        goto done;
    }

    if((s = cJSON_Print(j)) == NULL) {
        errno = ENOMEM;
        goto done;
    }

    if((f = fopen(path, "wb")) == NULL)
        goto done;

    if(fwrite(s, strlen(s), 1, f) != 1) {
        errno = EIO;
        goto done;
    }

    ret = 0;

done:
    errno_ = errno;

    if(f != NULL)
        fclose(f);

    if(s != NULL)
        cJSON_free(s);

    if(j != NULL)
        cJSON_Delete(j);

    errno = errno_;
    return ret;
}

static int write_entry(const char *out, const CrocDirEntry *d, const uint8_t *data, size_t datasize)
{
    FILE *f    = NULL;
    char *path = NULL;
    int   ret  = -1;

    if(!croc_util_is_safe_filename(d->name)) {
        fprintf(stderr, "Refusing to write unsafe filename '%s'.\n", d->name);
        return -1;
    }

    if(d->offset > datasize || d->size > datasize - d->offset) {
        fprintf(stderr, "Extents for file %s out of range, skipping...\n", d->name);
        return -1;
    }

    if((path = vsc_asprintf("%s/%s", out, d->name)) == NULL) {
        fprintf(stderr, "%s\n", strerror(ENOMEM));
        return -1;
    }

    if((f = fopen(path, "wb")) == NULL) {
        fprintf(stderr, "Unable to open output file %s: %s\n", path, strerror(errno));
        goto done;
    }

    if(d->size > 0 && fwrite(data + d->offset, d->size, 1, f) != 1) {
        errno = EIO;
        fprintf(stderr, "Unable to write output file %s: %s\n", path, strerror(errno));
        goto done;
    }

    ret = 0;

done:
    if(f != NULL)
        fclose(f);

    if(path != NULL)
        vsc_free(path);

    return ret;
}

int crocfile_extract(int argc, char **argv)
{
    int           ret = 1, r;
    size_t        dcount, datasize = 0;
    CrocDirEntry *entries  = NULL;
    FILE         *f        = NULL;
    void         *data     = NULL;
    char         *manifest = NULL;
    int           failed   = 0;

    const char *dirpath  = argv[1];
    const char *datapath = argv[2];
    const char *out      = ".";

    if(argc == 4)
        out = argv[3];
    else if(argc != 3)
        return 2;

    if((f = fopen(dirpath, "rb")) == NULL) {
        fprintf(stderr, "Unable to open file '%s': %s\n", dirpath, strerror(errno));
        goto done;
    }

    if((r = croc_dir_read(f, &entries, &dcount, NULL)) < 0) {
        vsc_fperror(stderr, r, "Unable to read directory");
        goto done;
    }

    (void)fclose(f);

    if((f = fopen(datapath, "rb")) == NULL) {
        fprintf(stderr, "Unable to open data file: %s\n", strerror(errno));
        goto done;
    }

    if((r = vsc_freadall(&data, &datasize, f)) < 0) {
        vsc_fperror(stderr, r, "Unable to read data file");
        goto done;
    }

    (void)fclose(f);
    f = NULL;

    if((manifest = vsc_asprintf("%s/manifest.json", out)) == NULL) {
        fprintf(stderr, "%s\n", strerror(ENOMEM));
        goto done;
    }

    if(write_manifest(manifest, entries, dcount) < 0) {
        fprintf(stderr, "Unable to write manifest: %s\n", strerror(errno));
        goto done;
    }

    for(size_t i = 0; i < dcount; ++i) {
        if(write_entry(out, entries + i, data, datasize) < 0)
            failed = 1;
    }

    ret = failed ? 1 : 0;

done:

    if(manifest != NULL)
        vsc_free(manifest);

    if(data != NULL)
        vsc_free(data);

    if(entries != NULL)
        vsc_free(entries);

    if(f != NULL)
        fclose(f);

    return ret;
}
