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
#include <errno.h>
#include <stdlib.h>
#include <assert.h>
#include <ctype.h>
#include <vsclib.h>
#include <libcroc/mod.h>
#include <libcroc/vec.h>
#include <libcroc/fixed.h>
#include <libcroc/checksum.h>

static void process_face_quad(CrocModelFace *f)
{
    assert(f->flags & CROC_MODEL_FACE_QUAD);

    f->_idx_tri[0] = f->indices[1];
    f->_idx_tri[1] = f->indices[0];
    f->_idx_tri[2] = f->indices[2];

    f->_idx_tri[3] = f->indices[2];
    f->_idx_tri[4] = f->indices[3];
    f->_idx_tri[5] = f->indices[1];

    if(f->flags & CROC_MODEL_FACE_UV_FLIP) {
        /* Check TK05_TRK.MOD, submodel 80 (index 79) */
        f->_uvs[0] = CROC_MODEL_UV_U0_V0;
        f->_uvs[1] = CROC_MODEL_UV_U1_V0;
        f->_uvs[2] = CROC_MODEL_UV_U0_V1;
        f->_uvs[3] = CROC_MODEL_UV_U1_V1;
    } else {
        /* Check CROCC.MOD and CROCROC.MOD */
        f->_uvs[0] = CROC_MODEL_UV_U1_V0;
        f->_uvs[1] = CROC_MODEL_UV_U0_V0;
        f->_uvs[2] = CROC_MODEL_UV_U1_V1;
        f->_uvs[3] = CROC_MODEL_UV_U0_V1;
    }

    f->_uvs_tri[0] = f->_uvs[1];
    f->_uvs_tri[1] = f->_uvs[0];
    f->_uvs_tri[2] = f->_uvs[2];
    f->_uvs_tri[3] = f->_uvs[2];
    f->_uvs_tri[4] = f->_uvs[3];
    f->_uvs_tri[5] = f->_uvs[1];
}

static void process_face_tri(CrocModelFace *f)
{
    assert(!(f->flags & CROC_MODEL_FACE_QUAD));

    f->_idx_tri[0] = f->indices[2];
    f->_idx_tri[1] = f->indices[1];
    f->_idx_tri[2] = f->indices[0];

    /* Check TK05_TRK.MOD, submodel 4 (index 2) */
    f->_uvs[0] = CROC_MODEL_UV_U0_V0;
    f->_uvs[1] = CROC_MODEL_UV_U0_V1;
    f->_uvs[2] = CROC_MODEL_UV_U1_V1;

    f->_uvs_tri[0] = f->_uvs[2];
    f->_uvs_tri[1] = f->_uvs[1];
    f->_uvs_tri[2] = f->_uvs[0];
}

static int read_face(FILE *f, CrocModelFace *face, CrocModelType type)
{
    uint8_t  buf[CROC_MODEL_FACE_SIZE] = {0};
    size_t   size                      = CROC_MODEL_FACE_SIZE;
    uint8_t *start                     = buf;

    if(type == CROC_MODEL_TYPE_PSX) {
        size -= CROC_MODEL_FACE_NAME_LENGTH;
        start += CROC_MODEL_FACE_NAME_LENGTH;
    }

    if(fread(start, size, 1, f) != 1) {
        errno = EIO;
        return -1;
    }

    memcpy(face->material, buf + 0, sizeof(face->material));

    if(type == CROC_MODEL_TYPE_AUTODETECT) {
        /* Handy heuristic that seems to work. Only do this if autodetecting. */
        size_t nlen = strnlen(face->material, CROC_MODEL_FACE_NAME_LENGTH);
        for(size_t i = 0; i < nlen; ++i) {
            if(!isprint((unsigned char)face->material[i])) {
                errno = ERANGE;
                return -1;
            }
        }
    }

    croc_vector_read(buf + 64, &face->normal);

    face->indices[0] = vsc_read_leu16(buf + 72);
    face->indices[1] = vsc_read_leu16(buf + 74);
    face->indices[2] = vsc_read_leu16(buf + 76);
    face->indices[3] = vsc_read_leu16(buf + 78);

    face->flags = vsc_read_uint8(buf + 83);

    if(face->flags & CROC_MODEL_FACE_TEXTURED) {
        face->material_id = vsc_read_leu16(buf + 80);

        if(type == CROC_MODEL_TYPE_PSX)
            snprintf(face->material, CROC_MODEL_FACE_NAME_LENGTH - 1, "PSXMAT%03u", face->material_id);

        face->r = 0;
        face->g = 0;
        face->b = 0;
    } else {
        face->material_id = 0;
        face->r           = vsc_read_uint8(buf + 80);
        face->g           = vsc_read_uint8(buf + 81);
        face->b           = vsc_read_uint8(buf + 82);
    }

    if(face->flags & CROC_MODEL_FACE_QUAD)
        process_face_quad(face);
    else
        process_face_tri(face);

    return 0;
}

/*
 * Saturn models.
 *
 * Big-endian throughout, and every coordinate and normal is 4.16 where the
 * PSX and PC variants use 4.12, so four fractional bits are dropped on the
 * way in.  A submodel carries a radius and a centre rather than the nine
 * corners the other variants store, and its vertices and normals have no
 * padding, so both are 12 bytes instead of 8.
 */

static uint16_t get_be16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

static uint32_t get_be32u(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

/* 4.16 -> 4.12, truncating like the other conversions here. */
static int32_t saturn_x0412(int32_t v)
{
    return v / 16;
}

static croc_x0412_t saturn_vector_component(const uint8_t *p)
{
    croc_x0412_t v;
    v.v = (int16_t)saturn_x0412((int32_t)get_be32u(p));
    return v;
}

static int read_be(FILE *f, uint8_t *buf, size_t size)
{
    if(fread(buf, size, 1, f) != 1) {
        errno = EIO;
        return -1;
    }
    return 0;
}

static int read_face_saturn(FILE *f, CrocModelFace *face)
{
    uint8_t buf[CROC_MODEL_SATURN_FACE_SIZE];

    if(read_be(f, buf, sizeof(buf)) < 0)
        return -1;

    face->normal.x     = saturn_vector_component(buf + 0);
    face->normal.y     = saturn_vector_component(buf + 4);
    face->normal.z     = saturn_vector_component(buf + 8);
    face->normal.pad.v = 0;

    for(int i = 0; i < 4; ++i)
        face->indices[i] = get_be16(buf + 16 + 2 * i);

    face->r     = 0;
    face->g     = 0;
    face->b     = 0;
    face->flags = buf[27];

    /*
     * Every Saturn face seen so far is textured. What the three bytes after
     * the slot mean on an untextured one is unattested, so they are left
     * alone rather than read as the PSX variant's colour.
     */
    if(face->flags & CROC_MODEL_FACE_TEXTURED) {
        face->material_id = get_be16(buf + 24);
        snprintf(face->material, CROC_MODEL_FACE_NAME_LENGTH - 1, "SATMAT%03u", face->material_id);
    } else {
        face->material_id = 0;
    }

    if(face->flags & CROC_MODEL_FACE_QUAD)
        process_face_quad(face);
    else
        process_face_tri(face);

    return 0;
}

static int read_submodel_saturn(FILE *f, CrocModel *m, uint16_t flags)
{
    uint8_t buf[16];

    /* Radius, then the centre; the centre occupies the slot the other
     * variants use for the centre of their nine-corner box. */
    if(read_be(f, buf, sizeof(buf)) < 0)
        return -1;

    m->radius.v          = saturn_x0412((int32_t)get_be32u(buf + 0));
    m->bounding_box[0].x = saturn_vector_component(buf + 4);
    m->bounding_box[0].y = saturn_vector_component(buf + 8);
    m->bounding_box[0].z = saturn_vector_component(buf + 12);

    if(read_be(f, buf, 4) < 0)
        return -1;

    m->num_vertices = get_be32u(buf);
    if(m->num_vertices > UINT16_MAX) {
        errno = ERANGE;
        return -1;
    }

    if(!(m->vertices = vsc_calloc(m->num_vertices, sizeof(CrocVector))))
        return -1;

    if(!(m->normals = vsc_calloc(m->num_vertices, sizeof(CrocVector))))
        return -1;

    for(uint32_t i = 0; i < m->num_vertices; ++i) {
        if(read_be(f, buf, 12) < 0)
            return -1;
        m->vertices[i].x     = saturn_vector_component(buf + 0);
        m->vertices[i].y     = saturn_vector_component(buf + 4);
        m->vertices[i].z     = saturn_vector_component(buf + 8);
        m->vertices[i].pad.v = 0;
    }

    for(uint32_t i = 0; i < m->num_vertices; ++i) {
        if(read_be(f, buf, 12) < 0)
            return -1;
        m->normals[i].x     = saturn_vector_component(buf + 0);
        m->normals[i].y     = saturn_vector_component(buf + 4);
        m->normals[i].z     = saturn_vector_component(buf + 8);
        m->normals[i].pad.v = 0;
    }

    if(read_be(f, buf, 4) < 0)
        return -1;

    m->num_faces = get_be32u(buf);
    if(m->num_faces > UINT16_MAX) {
        errno = ERANGE;
        return -1;
    }

    if(!(m->faces = vsc_calloc(m->num_faces, sizeof(CrocModelFace))))
        return -1;

    for(uint32_t i = 0; i < m->num_faces; ++i) {
        if(read_face_saturn(f, m->faces + i) < 0)
            return -1;
    }

    /*
     * The 44-byte collision block the PSX variant carries is not established
     * for Saturn; no sample has the flag set.
     */
    if(flags & CROC_MODEL_COLLISION) {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

/*
 * The model ends with a byte-sum checksum of everything before it.  A parse
 * that does not land exactly on it, or whose sum does not match, chose the
 * wrong layout: this is what makes autodetection sound.
 */
static int model_verify_checksum(FILE *f, int big_endian)
{
    uint8_t   buf[4096];
    uint32_t  ck = 0, stored;
    vsc_off_t pos, size, left;

    if((pos = vsc_ftello(f)) < 0) {
        errno = EIO;
        return -1;
    }

    if(vsc_fseeko(f, 0, SEEK_END) < 0 || (size = vsc_ftello(f)) < 0) {
        errno = EIO;
        return -1;
    }

    if(size != pos + 4) {
        errno = EINVAL;
        return -1;
    }

    if(vsc_fseeko(f, 0, SEEK_SET) < 0) {
        errno = EIO;
        return -1;
    }

    for(left = size - 4; left > 0;) {
        size_t n = left > (vsc_off_t)sizeof(buf) ? sizeof(buf) : (size_t)left;

        if(fread(buf, n, 1, f) != 1) {
            errno = EIO;
            return -1;
        }

        croc_checksum_append(&ck, buf, n);
        left -= (vsc_off_t)n;
    }

    if(read_be(f, buf, 4) < 0)
        return -1;

    stored = big_endian ? get_be32u(buf) : vsc_read_leu32(buf);
    if(ck != stored) {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

static int croc_mod_read_many_saturn(FILE *f, CrocModel **models, size_t *num)
{
    uint8_t    buf[4];
    uint16_t   _num, flags;
    int        err;
    CrocModel *_models;

    if(read_be(f, buf, sizeof(buf)) < 0)
        return -1;

    _num  = get_be16(buf + 0);
    flags = get_be16(buf + 2);

    if(_num > 300) {
        errno = EINVAL;
        return -1;
    }

    if((_models = vsc_calloc(_num, sizeof(CrocModel))) == NULL)
        return -1;

    for(int i = 0; i < _num; ++i)
        croc_mod_init(_models + i);

    for(int i = 0; i < _num; ++i) {
        if(read_submodel_saturn(f, _models + i, flags) < 0) {
            goto fail;
        }
    }

    if(model_verify_checksum(f, 1) < 0)
        goto fail;

    *models = _models;
    *num    = _num;
    return 0;

fail:
    err = errno;
    croc_mod_free_many(_models, _num);
    errno = err;
    return -1;
}

static int croc_mod_read_submodel(FILE *f, CrocModel *m, uint16_t flags, CrocModelType type)
{
    m->radius.v = vsc_fread_leu32(f);
    for(int i = 0; i < CROC_MODEL_BBOX_DIMS; ++i) {
        m->bounding_box[i].x.v   = vsc_fread_leu16(f);
        m->bounding_box[i].y.v   = vsc_fread_leu16(f);
        m->bounding_box[i].z.v   = vsc_fread_leu16(f);
        m->bounding_box[i].pad.v = vsc_fread_leu16(f);
    }

    m->num_vertices = vsc_fread_leu32(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        return -1;
    }

    if(m->num_vertices > UINT16_MAX) {
        errno = ERANGE;
        return -1;
    }

    if(!(m->vertices = vsc_calloc(m->num_vertices, sizeof(CrocVector))))
        return -1;

    if(!(m->normals = vsc_calloc(m->num_vertices, sizeof(CrocVector))))
        return -1;

    for(uint32_t i = 0; i < m->num_vertices; ++i) {
        if(croc_vector_fread(f, m->vertices + i) == NULL)
            return -1;
    }

    for(uint32_t i = 0; i < m->num_vertices; ++i) {
        if(croc_vector_fread(f, m->normals + i) == NULL)
            return -1;
    }

    m->num_faces = vsc_fread_leu32(f);
    if(feof(f) || ferror(f)) {
        errno = EIO;
        return -1;
    }

    if(m->num_faces > UINT16_MAX) {
        errno = ERANGE;
        return -1;
    }

    if(!(m->faces = vsc_calloc(m->num_faces, sizeof(CrocModelFace))))
        return -1;

    for(uint32_t i = 0; i < m->num_faces; ++i) {
        if(read_face(f, m->faces + i, type) < 0)
            return -1;
    }

    if(flags & CROC_MODEL_COLLISION) {
        /*
         * Not sure what the rest of this is, I think it's something
         * to do with collision. Weird things happened when I changed
         * things. Further investigation is required. Just skip it for now.
         *
         * It's 44 bytes * sum of the first two uint16's.
         */
        uint16_t x = vsc_fread_leu16(f);
        uint16_t y = vsc_fread_leu16(f);

        if(feof(f) || ferror(f)) {
            errno = EIO;
            return -1;
        }

        if(fseek(f, CROC_MODEL_COLL_INFO_SIZE * (x + y), SEEK_CUR) < 0)
            return -1;
    }
    return 0;
}

static int croc_mod_read_many_le(FILE *f, CrocModel **models, size_t *num, CrocModelType type)
{
    uint16_t   _num, flags;
    int        err;
    CrocModel *_models;
    vsc_off_t  off;
    int        tried_psx = 0;

    _num  = vsc_fread_leu16(f);
    flags = vsc_fread_leu16(f);

    if(feof(f) || ferror(f)) {
        errno = EIO;
        return -1;
    }

    /* Sanity check this. */
    if(_num > 300) {
        errno = EINVAL;
        return -1;
    }

    if((_models = vsc_calloc(_num, sizeof(CrocModel))) == NULL) {
        errno = ENOMEM;
        return -1;
    }

    if((off = vsc_ftello(f)) < 0)
        goto fail;

    for(int i = 0; i < _num; ++i)
        croc_mod_init(_models + i);

try_again:
    for(int i = 0; i < _num; ++i) {
        if(croc_mod_read_submodel(f, _models + i, flags, type) < 0) {
            if(type != CROC_MODEL_TYPE_AUTODETECT || tried_psx)
                goto fail;

            tried_psx = 1;
            if(vsc_fseeko(f, off, SEEK_SET) < 0)
                goto fail;

            type = CROC_MODEL_TYPE_PSX;
            for(int j = 0; j <= i; ++j)
                croc_mod_free(_models + j);
            goto try_again;
        }
    }

    /*
     * A PC model read as PSX (or the reverse) can consume every submodel and
     * still land in the wrong place, so the checksum decides between them.
     */
    if(model_verify_checksum(f, 0) < 0) {
        if(type != CROC_MODEL_TYPE_AUTODETECT || tried_psx)
            goto fail;

        tried_psx = 1;
        if(vsc_fseeko(f, off, SEEK_SET) < 0)
            goto fail;

        type = CROC_MODEL_TYPE_PSX;
        for(int j = 0; j < _num; ++j)
            croc_mod_free(_models + j);
        goto try_again;
    }

    *models = _models;
    *num    = _num;
    return 0;

fail:
    err = errno;
    croc_mod_free_many(_models, _num);
    errno = err;
    return -1;
}

int croc_mod_read_many(FILE *f, CrocModel **models, size_t *num, CrocModelType type)
{
    int       err;
    vsc_off_t start;

    if(type == CROC_MODEL_TYPE_SATURN)
        return croc_mod_read_many_saturn(f, models, num);

    if(type != CROC_MODEL_TYPE_AUTODETECT)
        return croc_mod_read_many_le(f, models, num, type);

    if((start = vsc_ftello(f)) < 0) {
        errno = EIO;
        return -1;
    }

    if(croc_mod_read_many_le(f, models, num, type) == 0)
        return 0;

    /*
     * A Saturn model read as little-endian fails the submodel count check or
     * runs off the end, so it gets a second attempt from the start.  The
     * little-endian error is the one reported if both fail.
     */
    err = errno;

    if(vsc_fseeko(f, start, SEEK_SET) < 0) {
        errno = EIO;
        return -1;
    }

    if(croc_mod_read_many_saturn(f, models, num) == 0)
        return 0;

    errno = err;
    return -1;
}

void croc_mod_free(CrocModel *m)
{
    if(m == NULL)
        return;

    if(m->faces != NULL)
        vsc_free(m->faces);

    if(m->normals != NULL)
        vsc_free(m->normals);

    if(m->vertices != NULL)
        vsc_free(m->vertices);

    croc_mod_init(m);
}

void croc_mod_free_many(CrocModel *m, size_t count)
{
    if(m == NULL)
        return;

    for(size_t i = 0; i < count; ++i)
        croc_mod_free(m + i);

    vsc_free(m);
}

CrocModel *croc_mod_init(CrocModel *m)
{
    if(m == NULL)
        return NULL;

    memset(m, 0, sizeof(CrocModel));

    return m;
}

int croc_mod_validate(const CrocModel *m, void (*proc)(void *, const char *, ...), void *user)
{
    int bad = 0;

    if(m == NULL) {
        errno = EINVAL;
        return -1;
    }

    for(uint32_t i = 0; i < m->num_faces; ++i) {
        CrocModelFace *f    = m->faces + i;
        int            nidx = (f->flags & CROC_MODEL_FACE_QUAD) ? 4 : 3;

        for(int v = 0; v < nidx; ++v) {
            if(f->indices[v] < m->num_vertices)
                continue;

            ++bad;

            if(proc == NULL)
                continue;

            proc(user, "face %u, vertex %d out of range (%u >= %u)\n", i, v, f->indices[v], m->num_vertices);
        }
    }

    return bad ? -1 : 0;
}

static int facesort(const void *a, const void *b)
{
    const CrocModelFace *f1 = a;
    const CrocModelFace *f2 = b;
    return strncmp(f1->material, f2->material, sizeof(f1->material));
}

void croc_mod_sort_faces(CrocModel *m)
{
    qsort(m->faces, m->num_faces, sizeof(CrocModelFace), facesort);
}

int croc_mod_write_obj(FILE *f, const CrocModel *m, int usemtl)
{
    const char *lastmat = "";

    for(uint32_t i = 0; i < m->num_vertices; ++i) {
        fprintf(f, "v  %f %f %f\n", croc_x0412_to_float(m->vertices[i].x), croc_x0412_to_float(m->vertices[i].y),
                croc_x0412_to_float(m->vertices[i].z));

        fprintf(f, "vn %f %f %f\n", croc_x0412_to_float(m->normals[i].x), croc_x0412_to_float(m->normals[i].y),
                croc_x0412_to_float(m->normals[i].z));
    }

    /*
     * Make sure these match the order of CrocModelUV.
     * It's nice that OBJ allows this, otherwise I'd have to
     * duplicate vertices.
     */
    fprintf(f, "vt 0 0\n" /* CROC_MODEL_UV_U0_V0 */
               "vt 0 1\n" /* CROC_MODEL_UV_U0_V1 */
               "vt 1 0\n" /* CROC_MODEL_UV_U1_V0 */
               "vt 1 1\n" /* CROC_MODEL_UV_U1_V1 */
    );

    for(uint32_t i = 0; i < m->num_faces; ++i) {
        const CrocModelFace *face = m->faces + i;

        /*
         * From the OBJ/MTL spec:
         *   "If a material name is not specified, a white material is used."
         * Also don't print duplicate usemtl's if we can help it.
         *
         * NB: These are commented out until proper material handling is implemented.
         */
        if(strncmp(lastmat, face->material, sizeof(face->material)) != 0) {

            if(!usemtl)
                fprintf(f, "# ");

            fprintf(f, "usemtl %.*s\n", (int)strnlen(face->material, sizeof(face->material)), face->material);
            lastmat = face->material;
        }

        fprintf(f, "f  %u/%d/%u %u/%d/%u %u/%d/%u\n", face->_idx_tri[0] + 1, (int)face->_uvs_tri[0] + 1,
                face->_idx_tri[0] + 1, face->_idx_tri[1] + 1, (int)face->_uvs_tri[1] + 1, face->_idx_tri[1] + 1,
                face->_idx_tri[2] + 1, (int)face->_uvs_tri[2] + 1, face->_idx_tri[2] + 1);

        if(face->flags & CROC_MODEL_FACE_QUAD) {
            fprintf(f, "f  %u/%d/%u %u/%d/%u %u/%d/%u\n", face->_idx_tri[3] + 1, (int)face->_uvs_tri[3] + 1,
                    face->_idx_tri[3] + 1, face->_idx_tri[4] + 1, (int)face->_uvs_tri[4] + 1, face->_idx_tri[4] + 1,
                    face->_idx_tri[5] + 1, (int)face->_uvs_tri[5] + 1, face->_idx_tri[5] + 1);
        }
    }

    if(ferror(f)) {
        errno = EIO;
        return -1;
    }

    return 0;
}
