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
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>

#if defined(_WIN32)
#include <io.h>
#include <fcntl.h>
#endif

#include <libcroc/util.h>
#include <libcroc/mapdef.h>

const char *croc_util_get_filename(const char *path)
{
    const char *start = strrchr(path, '/');
    if(start == NULL)
        start = strrchr(path, '\\');

    if(start == NULL)
        return path;
    else
        return start + 1;
}

int croc_util_is_safe_filename(const char *name)
{
    if(name == NULL || *name == '\0')
        return 0;

    if(!strcmp(name, ".") || !strcmp(name, ".."))
        return 0;

    for(const char *p = name; *p != '\0'; ++p) {
        unsigned char c = (unsigned char)*p;

        if(c < 0x20 || c == 0x7F)
            return 0;

        if(c == '/' || c == '\\' || c == ':')
            return 0;
    }

    return 1;
}

void croc_util_set_binary(FILE *f)
{
#if defined(_WIN32)
    (void)_setmode(_fileno(f), _O_BINARY);
#else
    (void)f;
#endif
}

void croc_util_set_json_output(FILE *f)
{
#if defined(_WIN32)
    int fd;

    if(f == NULL)
        return;

    fd = _fileno(f);

    /* A terminal gets the platform's line endings; anything else is a pipe or
     * a redirected file and must match what the same command writes elsewhere.
     * A failed _isatty() reads as "not a terminal", which is the safe side. */
    if(fd < 0 || !_isatty(fd))
        (void)_setmode(fd, _O_BINARY);
#else
    (void)f;
#endif
}

int croc_extract_level_info(const char *path, uint16_t *level, uint16_t *sublevel)
{
    unsigned long _level, _sublevel = 0;
    const char   *start = croc_util_get_filename(path);
    char         *endptr;

    if(strlen(start) != 12)
        return -1;

    // clang-format off
    if((start[ 0] != 'm' && start[ 0] != 'M') ||
       (start[ 1] != 'p' && start[ 1] != 'P') ||
       (start[ 5] != '_')                     ||
       (start[ 8] != '.')                     ||
       (start[ 9] != 'm' && start[ 9] != 'M') ||
       (start[10] != 'a' && start[10] != 'A') ||
       (start[11] != 'p' && start[11] != 'P')) {
        return -1;
    }
    // clang-format on

    errno  = 0;
    _level = strtoul(start + 2, &endptr, 10);
    if(errno != 0 || *endptr != '_')
        return -1;

    errno     = 0;
    _sublevel = strtoul(start + 6, &endptr, 10);
    if(errno != 0 || *endptr != '.')
        return -1;

    if(_level > CROC_MAP_MAX_LEVEL || _sublevel > CROC_MAP_MAX_SUBLEVEL)
        return -1;

    *level    = (uint16_t)_level;
    *sublevel = (uint16_t)_sublevel;

    return 0;
}
