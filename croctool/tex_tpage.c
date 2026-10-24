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
#include <stdlib.h>
#include <vsclib.h>
#include <cJSON.h>
#include <brender.h>
#include <libcroc/tpage.h>
#include <libcroc/util.h>

static int write_json(const CrocTPage *t, const char *path)
{
    cJSON *j   = NULL;
    char  *s   = NULL;
    FILE  *f   = NULL;
    int    ret = -1, err;

    if((j = croc_tpage_write_json(t)) == NULL) {
        errno = ENOMEM;
        goto done;
    }

    if((s = cJSON_Print(j)) == NULL) {
        errno = ENOMEM;
        goto done;
    }

    if(path == NULL || strcmp(path, "-") == 0) {
        f = stdout;
        croc_util_set_json_output(f);
    } else if((f = fopen(path, "wb")) == NULL) {
        goto done;
    }

    if(fputs(s, f) == EOF) {
        errno = EIO;
        goto done;
    }

    ret = 0;

done:
    err = errno;

    if(s != NULL)
        cJSON_free(s);
    if(j != NULL)
        cJSON_Delete(j);
    if(f != NULL && f != stdout)
        fclose(f);

    errno = err;
    return ret;
}

static int save_rects(const CrocTPage *t, const char *input, const char *outdir)
{
    const char  *filename;
    const char  *end;
    char        *namebuf = NULL;
    br_pixelmap *pm      = NULL;
    int          ret = -1, err = 0;

    filename = croc_util_get_filename(input);
    end      = strrchr(filename, '.');
    if(end == NULL)
        end = filename + strlen(filename);

    BrBegin();

    for(uint16_t i = 0; i < t->num_rects; ++i) {
        const CrocTPageRect *r = t->rects + i;
        size_t               w = croc_tpage_rect_width(t, r);
        size_t               h = croc_tpage_rect_height(t, r);

        if(w == 0 || h == 0)
            continue;

        if((pm = BrPixelmapAllocate(BR_PMT_RGBA_8888, (br_int_32)w, (br_int_32)h, NULL, 0)) == NULL) {
            err = ENOMEM;
            goto done;
        }

        for(size_t y = 0; y < h; ++y) {
            uint8_t *row = (uint8_t *)pm->pixels + y * pm->row_bytes;

            for(size_t x = 0; x < w; ++x) {
                CrocColour c = croc_tpage_rect_pixel(t, r, x, y);

                /* BR_PMT_RGBA_8888 is ARGB in memory: B, G, R, A. */
                ((br_colour *)row)[x] = BR_COLOUR_RGBA(c.r, c.g, c.b, c.pad);
            }
        }

        if((namebuf = vsc_asprintf("%s/%.*s_%03u.png", outdir, (int)(end - filename), filename, i)) == NULL) {
            err = ENOMEM;
            goto done;
        }

        errno = 0;
        if(!BrFmtImageSave(namebuf, pm, BR_FMT_IMAGE_PNG)) {
            err = errno != 0 ? errno : EIO;
            goto done;
        }

        vsc_free(namebuf);
        namebuf = NULL;

        BrPixelmapFree(pm);
        pm = NULL;
    }

    ret = 0;

done:
    if(namebuf != NULL)
        vsc_free(namebuf);
    if(pm != NULL)
        BrPixelmapFree(pm);

    BrEnd();

    errno = err;
    return ret;
}

int tex_tpage(int argc, char **argv)
{
    FILE       *fp     = NULL;
    CrocTPage  *t      = NULL;
    const char *outdir = ".";
    int         ret    = 1, r;

    if(argc != 2 && argc != 3)
        return 2;

    if(argc == 3)
        outdir = argv[2];

    if((r = vsc_fopen(argv[1], "rb", &fp)) < 0) {
        vsc_fperror(stderr, r, "Unable to open '%s'", argv[1]);
        return 1;
    }

    if((r = croc_tpage_read(fp, &t)) < 0) {
        vsc_fperror(stderr, r, "Unable to read texture page");
        goto done;
    }

    printf("%s: type %u, %u rects, %u page(s), %zu-byte rects, %s\n", argv[1], t->type, t->num_rects, t->num_pages,
           t->rect_size, t->early ? "early layout" : "retail layout");

    if(save_rects(t, argv[1], outdir) < 0) {
        fprintf(stderr, "Unable to write textures: %s\n", strerror(errno));
        goto done;
    }

    ret = 0;

done:
    croc_tpage_free(t);

    if(fp != NULL)
        fclose(fp);

    return ret;
}

int tex_tpage_dump(int argc, char **argv)
{
    FILE      *fp  = NULL;
    CrocTPage *t   = NULL;
    int        ret = 1, r;

    if(argc != 2 && argc != 3)
        return 2;

    if((r = vsc_fopen(argv[1], "rb", &fp)) < 0) {
        vsc_fperror(stderr, r, "Unable to open '%s'", argv[1]);
        return 1;
    }

    if((r = croc_tpage_read(fp, &t)) < 0) {
        vsc_fperror(stderr, r, "Unable to read texture page");
        goto done;
    }

    if(write_json(t, argc == 3 ? argv[2] : "-") < 0) {
        fprintf(stderr, "Unable to write JSON: %s\n", strerror(errno));
        goto done;
    }

    ret = 0;

done:
    croc_tpage_free(t);

    if(fp != NULL)
        fclose(fp);

    return ret;
}
