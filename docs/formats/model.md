# Models (`*.MOD`)

A model file holds one or more submodels and a trailing checksum. All integers
are little-endian.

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
