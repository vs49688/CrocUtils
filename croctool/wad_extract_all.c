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

#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <cJSON.h>
#include <vsclib.h>
#include <libcroc/wad.h>
#include <libcroc/util.h>

int wad_extract_all(int argc, char **argv)
{
    const char *basename;
    int         ret = 1, failed = 0, r;
    FILE       *fp    = NULL;
    CrocWadFs  *wadfs = NULL;
    void       *data  = NULL;

    if(argc != 2 && argc != 3)
        return 2;

    basename = argv[1];

    if((r = croc_wadfs_open(&wadfs, basename)) < 0) {
        vsc_fperror(stderr, r, "Failed to open WAD");
        return 1;
    }

    if(argc == 3 && (r = vsc_chdir(argv[2])) < 0) {
        vsc_fperror(stderr, r, "Unable to open directory '%s'", argv[2]);
        goto done;
    }

    for(size_t i = 0; i < wadfs->num_entries; ++i) {
        const CrocWadEntry *e = wadfs->entries + i;

        if(!croc_util_is_safe_filename(e->filename)) {
            fprintf(stderr, "Refusing to write unsafe filename '%s'.\n", e->filename);
            failed = 1;
            continue;
        }

        if((r = croc_wad_load_entry(wadfs->wad, e, &data)) < 0) {
            vsc_fperror(stderr, r, "Extraction of '%s' failed", e->filename);
            failed = 1;
            goto next;
        }

        if((r = vsc_fopen(e->filename, "wb", &fp)) < 0) {
            vsc_fperror(stderr, r, "Unable to open output file '%s'", e->filename);
            failed = 1;
            goto next;
        }

        if(e->uncompressed_size > 0 && fwrite(data, e->uncompressed_size, 1, fp) != 1) {
            vsc_fperror(stderr, VSC_ERROR(EIO), "Unable to write output file '%s'", e->filename);
            failed = 1;
            goto next;
        }

next:
        if(data != NULL)
            vsc_free(data);
        data = NULL;

        if(fp != NULL) {
            (void)fclose(fp);
            fp = NULL;
        }
    }

    ret = failed ? 1 : 0;

done:

    if(wadfs != NULL)
        croc_wadfs_close(wadfs);

    return ret;
}
