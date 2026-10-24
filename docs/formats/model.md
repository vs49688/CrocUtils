# Models (`*.MOD`)

A model file holds one or more submodels and a trailing checksum.

The PSX and PC variants below are little-endian and use 4.12 fixed point. The
Saturn variant is big-endian, uses 4.16, and is laid out in its own section
after them; `croctool` tries the little-endian layouts first and falls back to
it, or takes `--type`. Everything ends with the same byte-sum checksum, and a
parse that does not land exactly on it is the wrong layout.

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 2    | submodel count |
| 2      | 2    | flags (`0` or `1`; bit 0 marks collision data) |
| 4      | ...  | submodels |
| size−4 | 4    | sum of every preceding byte, modulo 2^32 |

## Submodel

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | radius (x2012) |
| 4      | 72   | nine bounding-box corners, each four `u16` (x, y, z, pad) |
| 76     | 4    | vertex count |
| 80     | 8 × count | vertices (x0412 x, y, z, pad) |
| ...    | 8 × count | normals |
| ...    | 4    | face count |
| ...    | faces | |
| ...    | 2 + 2 + 44 × (a + b) | collision data, only when the file flags bit 0 is set |

## Face

There are two face layouts. The PC form starts with a 64-byte material name.
The PSX form has no name; the face is 20 bytes:

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 8    | normal (four `i16`) |
| 8      | 8    | four vertex indices (`u16`) |
| 16     | 2    | texture slot (textured) / r, g (untextured) |
| 18     | 1    | b, for untextured faces |
| 19     | 1    | flags: bit 0 textured, bit 3 quad, bit 4 flip UVs |

## Saturn

Big-endian, and every coordinate and normal is 4.16 where the variants above are
4.12. A submodel stores a radius and a centre instead of the nine-corner box.

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 2    | submodel count |
| 2      | 2    | flags |
| 4      | ...  | submodels |
| size−4 | 4    | byte sum of everything before it, modulo 2^32, big-endian |

Submodel:

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | radius (4.16) |
| 4      | 12   | centre (three `i32`, 4.16) |
| 16     | 4    | vertex count |
| 20     | 12 × count | vertices (4.16 x, y, z; no padding) |
| ...    | 12 × count | normals (4.16 x, y, z; no padding) |
| ...    | 4    | face count |
| ...    | 28 × faces | |

Face, 28 bytes:

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 12   | normal (three `i32`, 4.16) |
| 12     | 4    | zero |
| 16     | 8    | four vertex indices (`u16`) |
| 24     | 2    | texture slot, when textured |
| 26     | 1    | unread |
| 27     | 1    | flags: bit 0 textured, bit 3 quad |

The counts and the vertex and face lists match the PSX variant of the same
asset, at 16× the precision; where the PSX stores a triangle as a quad with a
zero fourth index, the Saturn files repeat the third index.

Not established: the meaning of the three `i32` after the radius beyond their
being the submodel's centre, the 44-byte collision block (no sample has the
flag set, so a model that sets it is rejected), what bytes 24–26 mean on an
untextured face (no sample is untextured), and the texture slot's encoding,
which is a different scheme from the PSX variant's.

## Texture slots

The `u16` at face offset 16 is a **texture slot id**, not an index into one
page's rectangle table. Measured over the retail and techdemo corpora:

| Corpus | Textured faces | Distinct ids | Range |
| ------ | -------------- | ------------ | ----- |
| retail PSX | 63,587 | 435 | 0 .. 578 |
| techdemo PSX | 27,692 | 659 | 0 .. 705 |

A texture page has 64 rectangle slots, and most models use ids above 63, so
the id must span pages. The working hypothesis is `page = id / 64`,
`rect = id % 64`, which is consistent with the data but not proven: nothing
in the model, the page or the map names the page, and the retail archive
ships a single page (`TPAGE213.BIN`, ice/water art) while its models need
roughly ten.

The page set is probably chosen per level and material style
(`CrocMapStyle` and the `material/*` directories), but the actual load list is
not in the files that are currently decoded.

## Open questions

* The per-level page load list. A rectangle names its page in `texpage >> 2`
  and `texpage` is a single byte, so at most 64 pages can be addressed.
* How the material styles map to pages, and which page `TPAGE213.BIN` is.
* The techdemo pages carry no in-page palette: their texels decode as 8bpp
  indices and render as grey levels, and the palette those indices refer to
  is still unknown.
* Five techdemo models do not parse: `FUNKY`, `FUNKIWRM`, `BIGMONKI`,
  `MORPH`, `CROCTEST`.
* Face flag bit 7 is undocumented and set on about half the retail faces.
* The face's fourth `u16` at offset 14 is documented as a pad, but is non-zero
  in 6,415 of 97,773 retail faces.
