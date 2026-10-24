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
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <vsclib.h>
#include <cJSON.h>
#include <libcroc/music.h>
#include <libcroc/util.h>

int music_dump(int argc, char **argv)
{
    FILE        *fp  = NULL;
    FILE        *out = NULL;
    CrocMusicMap map;
    cJSON       *j   = NULL;
    char        *s   = NULL;
    int          ret = 1, r;

    if(argc != 2 && argc != 3)
        return 2;

    if((r = vsc_fopen(argv[1], "rb", &fp)) < 0) {
        vsc_fperror(stderr, r, "Unable to open '%s'", argv[1]);
        return 1;
    }

    if((r = croc_music_read(fp, &map)) < 0) {
        vsc_fperror(stderr, r, "Unable to read music map");
        goto done;
    }

    if((j = croc_music_write_json(&map)) == NULL) {
        fprintf(stderr, "JSON conversion failed: %s\n", strerror(errno));
        goto done;
    }

    if((s = cJSON_Print(j)) == NULL) {
        fprintf(stderr, "String conversion failed: %s\n", strerror(errno));
        goto done;
    }

    if(argc == 3 && strcmp(argv[2], "-") != 0) {
        out = fopen(argv[2], "wb");
    } else {
        out = stdout;
        croc_util_set_json_output(out);
    }

    if(out == NULL) {
        fprintf(stderr, "Unable to open output file '%s': %s\n", argv[2], strerror(errno));
        goto done;
    }

    if(fputs(s, out) == EOF) {
        fprintf(stderr, "Unable to write output file.\n");
        goto done;
    }

    ret = 0;

done:
    if(s != NULL)
        cJSON_free(s);

    if(j != NULL)
        cJSON_Delete(j);

    if(out != NULL && out != stdout)
        fclose(out);

    if(fp != NULL)
        fclose(fp);

    return ret;
}
