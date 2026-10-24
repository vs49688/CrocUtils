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
#include <brender.h>
#include <libcroc/scrn.h>
#include <libcroc/util.h>

static int save_plane(const CrocScrn *s, const char *path)
{
    br_pixelmap *pm;
    int          ret = -1;

    /*
     * Brender keeps a pixelmap's row stride in a br_int_16, so an RGBA8888
     * pixelmap tops out at 32767 / 4 = 8191 pixels of width.  A wider one
     * wraps and the fill loop below writes past the allocation.
     */
    if(s->width > 8191) {
        errno = ERANGE;
        return -1;
    }

    if((pm = BrPixelmapAllocate(BR_PMT_RGBA_8888, s->width, s->height, NULL, 0)) == NULL) {
        errno = ENOMEM;
        return -1;
    }

    for(size_t y = 0; y < s->height; ++y) {
        br_colour *row = (br_colour *)((uint8_t *)pm->pixels + y * pm->row_bytes);

        for(size_t x = 0; x < s->width; ++x) {
            CrocColour c = croc_scrn_plane_pixel(s, x, y);
            row[x]       = BR_COLOUR_RGBA(c.r, c.g, c.b, c.pad);
        }
    }

    errno = 0;
    if(BrFmtImageSave(path, pm, BR_FMT_IMAGE_PNG))
        ret = 0;

    BrPixelmapFree(pm);
    return ret;
}

static int save_cells(const CrocScrn *s, const char *path)
{
    const size_t cols = 16;
    size_t       rows = (s->num_cells + cols - 1) / cols;
    br_pixelmap *pm;
    int          ret = -1;

    if(rows == 0)
        rows = 1;

    if((pm = BrPixelmapAllocate(BR_PMT_RGBA_8888, (br_int_32)(cols * 8), (br_int_32)(rows * 8), NULL, 0)) == NULL)
        return -1;

    /* Transparent background. */
    memset(pm->pixels, 0, pm->row_bytes * rows * 8);

    for(size_t i = 0; i < s->num_cells; ++i) {
        size_t ox = (i % cols) * 8;
        size_t oy = (i / cols) * 8;

        for(size_t y = 0; y < 8; ++y) {
            br_colour *row = (br_colour *)((uint8_t *)pm->pixels + (oy + y) * pm->row_bytes);

            for(size_t x = 0; x < 8; ++x) {
                CrocColour c = croc_scrn_cell_pixel(s, i, x, y);
                row[ox + x]  = BR_COLOUR_RGBA(c.r, c.g, c.b, c.pad);
            }
        }
    }

    errno = 0;
    if(BrFmtImageSave(path, pm, BR_FMT_IMAGE_PNG))
        ret = 0;

    BrPixelmapFree(pm);
    return ret;
}

int tex_scrn(int argc, char **argv)
{
    FILE       *fp   = NULL;
    CrocScrn   *s    = NULL;
    char       *base = NULL, *plane = NULL, *cells = NULL;
    const char *filename, *dot;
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

    if((r = croc_scrn_read(fp, &s)) < 0) {
        vsc_fperror(stderr, r, "Unable to read SCRN");
        goto done;
    }

    filename = croc_util_get_filename(argv[1]);
    dot      = strrchr(filename, '.');
    if(dot == NULL)
        dot = filename + strlen(filename);

    if((base = vsc_asprintf("%.*s", (int)(dot - filename), filename)) == NULL) {
        fprintf(stderr, "%s\n", strerror(ENOMEM));
        goto done;
    }

    printf("%s: %ux%u plane, %u cells\n", argv[1], s->width, s->height, s->num_cells);

    BrBegin();

    if((plane = vsc_asprintf("%s/%s.png", outdir, base)) == NULL) {
        fprintf(stderr, "%s\n", strerror(ENOMEM));
        goto brdone;
    }

    if(save_plane(s, plane) < 0) {
        fprintf(stderr, "Unable to write '%s': %s\n", plane, strerror(errno));
        goto brdone;
    }

    if((cells = vsc_asprintf("%s/%s_cells.png", outdir, base)) == NULL) {
        fprintf(stderr, "%s\n", strerror(ENOMEM));
        goto brdone;
    }

    if(save_cells(s, cells) < 0) {
        fprintf(stderr, "Unable to write '%s': %s\n", cells, strerror(errno));
        goto brdone;
    }

    ret = 0;

brdone:
    BrEnd();

done:
    croc_scrn_free(s);

    if(base != NULL)
        vsc_free(base);
    if(plane != NULL)
        vsc_free(plane);
    if(cells != NULL)
        vsc_free(cells);
    if(fp != NULL)
        fclose(fp);

    return ret;
}
