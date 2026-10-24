#include <libcroc.h>
#include <vector>
#include <cstring>
#include <vscpplib.hpp>
#include "catch.hpp"

/*
 * Crafted models, built here rather than checked in. The two layouts differ in
 * endianness, in fixed-point scale (4.16 against 4.12), in how a submodel
 * describes its bounds, and in the size of a vertex and of a face.
 */

static void push_be16(std::vector<uint8_t>& v, uint16_t x)
{
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)x);
}

static void push_be32(std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back((uint8_t)(x >> 24));
    v.push_back((uint8_t)(x >> 16));
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)x);
}

static void push_le16(std::vector<uint8_t>& v, uint16_t x)
{
    v.push_back((uint8_t)x);
    v.push_back((uint8_t)(x >> 8));
}

static void push_le32(std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back((uint8_t)x);
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)(x >> 16));
    v.push_back((uint8_t)(x >> 24));
}

static void append_checksum(std::vector<uint8_t>& v, bool big_endian)
{
    uint32_t ck = 0;

    for(uint8_t b : v)
        ck += b;

    if(big_endian)
        push_be32(v, ck);
    else
        push_le32(v, ck);
}

/* One submodel: a triangle and a quad over four vertices at unit radius. */
static std::vector<uint8_t> build_saturn_model()
{
    std::vector<uint8_t> v;

    push_be16(v, 1);  /* submodels */
    push_be16(v, 0);  /* flags */

    push_be32(v, 0x00010000);  /* radius, 1.0 */
    push_be32(v, 0x00008000);  /* centre x, 0.5 */
    push_be32(v, 0);
    push_be32(v, 0);

    push_be32(v, 4);  /* vertices */

    const int32_t pos[4][3] = {
        {0x00010000, 0, 0},
        {0, 0x00010000, 0},
        {0, 0, 0x00010000},
        {0x00010000, 0x00010000, 0x00010000},
    };

    for(int i = 0; i < 4; ++i)
        for(int c = 0; c < 3; ++c)
            push_be32(v, (uint32_t)pos[i][c]);

    for(int i = 0; i < 4; ++i) {
        push_be32(v, 0);
        push_be32(v, 0);
        push_be32(v, 0x00010000);
    }

    push_be32(v, 2);  /* faces */

    /* An untextured triangle. */
    for(int c = 0; c < 3; ++c)
        push_be32(v, c == 2 ? 0x00010000 : 0);
    push_be32(v, 0);
    push_be16(v, 0);
    push_be16(v, 1);
    push_be16(v, 2);
    push_be16(v, 0);
    push_be16(v, 7);   /* material id */
    v.push_back(0);
    v.push_back(0);    /* flags: neither textured nor quad */

    /* A textured quad. */
    for(int c = 0; c < 3; ++c)
        push_be32(v, c == 1 ? 0x00010000 : 0);
    push_be32(v, 0);
    push_be16(v, 0);
    push_be16(v, 1);
    push_be16(v, 2);
    push_be16(v, 3);
    push_be16(v, 9);   /* material id */
    v.push_back(0);
    v.push_back(CROC_MODEL_FACE_TEXTURED | CROC_MODEL_FACE_QUAD);

    append_checksum(v, true);
    return v;
}

/* The same two faces in the PSX layout, so autodetect has both to choose from. */
static std::vector<uint8_t> build_psx_model()
{
    std::vector<uint8_t> v;

    push_le16(v, 1);
    push_le16(v, 0);

    push_le32(v, 4096);  /* radius, 4.12 */

    for(int i = 0; i < CROC_MODEL_BBOX_DIMS; ++i) {
        push_le16(v, 0);
        push_le16(v, 0);
        push_le16(v, 0);
        push_le16(v, 0);
    }

    push_le32(v, 4);

    const int16_t pos[4][3] = {
        {4096, 0, 0},
        {0, 4096, 0},
        {0, 0, 4096},
        {4096, 4096, 4096},
    };

    for(int i = 0; i < 4; ++i) {
        for(int c = 0; c < 3; ++c)
            push_le16(v, (uint16_t)pos[i][c]);
        push_le16(v, 0);
    }

    for(int i = 0; i < 4; ++i) {
        push_le16(v, 0);
        push_le16(v, 0);
        push_le16(v, 4096);
        push_le16(v, 0);
    }

    push_le32(v, 2);

    for(int f = 0; f < 2; ++f) {
        push_le16(v, 0);
        push_le16(v, 0);
        push_le16(v, (uint16_t)(f == 0 ? 0 : 4096));
        push_le16(v, 0);

        push_le16(v, 0);
        push_le16(v, 1);
        push_le16(v, 2);
        push_le16(v, (uint16_t)(f == 0 ? 0 : 3));
        push_le16(v, (uint16_t)(7 + f));

        v.push_back(0);     /* b */
        v.push_back((uint8_t)(f == 0 ? 0 : (CROC_MODEL_FACE_TEXTURED | CROC_MODEL_FACE_QUAD)));
    }

    append_checksum(v, false);
    return v;
}

static int read_model(std::vector<uint8_t>& bytes, CrocModel **models, size_t *num,
                      CrocModelType type)
{
    vsc::stdio_ptr f(fmemopen(bytes.data(), bytes.size(), "rb"));
    REQUIRE(f != nullptr);
    return croc_mod_read_many(f.get(), models, num, type);
}

TEST_CASE("saturn model", "[mod]")
{
    std::vector<uint8_t> bytes = build_saturn_model();
    CrocModel           *models = nullptr;
    size_t               num    = 0;

    REQUIRE(read_model(bytes, &models, &num, CROC_MODEL_TYPE_SATURN) == 0);
    REQUIRE(num == 1);

    const CrocModel& m = models[0];
    CHECK(m.radius.v == CROC_X2012_ONE);
    CHECK(m.bounding_box[0].x.v == CROC_X0412_ONE / 2);
    CHECK(m.bounding_box[0].y.v == 0);
    CHECK(m.num_vertices == 4);
    CHECK(m.num_faces == 2);

    CHECK(m.vertices[0].x.v == CROC_X0412_ONE);
    CHECK(m.vertices[0].y.v == 0);
    CHECK(m.vertices[2].z.v == CROC_X0412_ONE);
    CHECK(m.normals[3].z.v == CROC_X0412_ONE);

    /* An untextured face keeps no material, a textured one names its slot. */
    CHECK(m.faces[0].flags == 0);
    CHECK(m.faces[0].material_id == 0);
    CHECK(m.faces[0].indices[0] == 0);
    CHECK(m.faces[0].indices[2] == 2);

    CHECK(m.faces[1].flags == (CROC_MODEL_FACE_TEXTURED | CROC_MODEL_FACE_QUAD));
    CHECK(m.faces[1].material_id == 9);
    CHECK(m.faces[1].indices[3] == 3);
    CHECK(strcmp(m.faces[1].material, "SATMAT009") == 0);

    /* The face normal is 4.16 in the file and 4.12 in the model. */
    CHECK(m.faces[1].normal.y.v == CROC_X0412_ONE);

    croc_mod_free_many(models, num);
}

TEST_CASE("model autodetect", "[mod]")
{
    CrocModel *models = nullptr;
    size_t     num    = 0;

    std::vector<uint8_t> saturn = build_saturn_model();
    REQUIRE(read_model(saturn, &models, &num, CROC_MODEL_TYPE_AUTODETECT) == 0);
    REQUIRE(num == 1);
    CHECK(models[0].num_vertices == 4);
    CHECK(models[0].faces[1].material_id == 9);
    croc_mod_free_many(models, num);

    models = nullptr;
    num    = 0;

    std::vector<uint8_t> psx = build_psx_model();
    REQUIRE(read_model(psx, &models, &num, CROC_MODEL_TYPE_AUTODETECT) == 0);
    REQUIRE(num == 1);
    CHECK(models[0].num_vertices == 4);
    CHECK(models[0].faces[1].material_id == 8);
    croc_mod_free_many(models, num);
}

TEST_CASE("model layout is not guessed", "[mod]")
{
    CrocModel *models = nullptr;
    size_t     num    = 0;

    /* A Saturn model read as little-endian is rejected, not silently accepted. */
    std::vector<uint8_t> saturn = build_saturn_model();
    CHECK(read_model(saturn, &models, &num, CROC_MODEL_TYPE_PSX) < 0);

    /* So is one whose checksum does not match its contents. */
    std::vector<uint8_t> broken = build_saturn_model();
    broken[broken.size() - 1] ^= 0xFF;
    CHECK(read_model(broken, &models, &num, CROC_MODEL_TYPE_SATURN) < 0);
    CHECK(read_model(broken, &models, &num, CROC_MODEL_TYPE_AUTODETECT) < 0);

    /* And a truncated one. */
    std::vector<uint8_t> truncated = build_saturn_model();
    truncated.resize(truncated.size() / 2);
    CHECK(read_model(truncated, &models, &num, CROC_MODEL_TYPE_SATURN) < 0);
}
