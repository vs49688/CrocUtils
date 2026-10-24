# Texture pages (`TPAGE*.BIN`)

A texture page file bundles a table of texture rectangles, one or more
pages of texels, and a trailing checksum. All integers are
little-endian.

Two rectangle layouts are found in the game data:

| Variant | Container type | Rectangle size | Palette |
| ------- | -------------- | -------------- | ------- |
| retail  | 5 or 6         | 12 bytes       | CLUT row inside the page |
| early   | 4, 5 or 6      | 14 bytes       | none in the file |

Type-6 files store each page as an RLE16 stream instead of raw bytes. The
rectangular layout is told apart by the entry size; the container type alone
does not distinguish them.

## Type-5 container

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | file size minus 8 |
| 4      | 2    | `5` |
| 6      | 1    | extra-block length code: `0` = absent, `1` = 3 bytes, `3` = 6 bytes |
| 7      | 0, 3 or 6 | extra block |
| ...    | 2    | rectangle count |
| ...    | 2    | page count |
| ...    | 2    | unknown-block count |
| ...    | 4 + 6 × items | one unknown block per count; each is a 4-byte header whose second `u16` is the item count, followed by that many 6-byte items |
| ...    | 2    | animation count |
| ...    | 12 + 2 × frames × width × height | one animation per count; the 12-byte header starts with the frame count, width and height, and is followed by the frame data |
| ...    | | rectangle table |
| ...    | | page data |
| size−4 | 4    | checksum |

Observed type-5 headers are 21 bytes long (an extra-block length code of `3`);
a header without an extra block would be 15 bytes.

## Type-4 container

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 2    | `4` |
| 2      | 1    | extra-block length code, as above |
| 3      | 0, 3 or 6 | extra block |
| ...    | 2    | rectangle count |
| ...    | 2    | page count |
| ...    | 2    | unknown |
| ...    | | rectangle table |
| ...    | | page data |
| size−4 | 4    | checksum |

Observed type-4 headers are 15 bytes long. The rectangle table and page data
follow the same rules as the type-5 container.

## Type-6 container

The header is identical to the type-5 header. The rectangle table is followed
by the compressed pages, one after another, and then the checksum:

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | file size minus 8, or zero |
| 4      | 2    | `6` |
| 6      | 1    | extra-block length code, as above |
| 7      | 0, 3 or 6 | extra block |
| ...    | 2    | rectangle count |
| ...    | 2    | page count |
| ...    | 2    | unknown-block count |
| ...    | 4 + 6 × items | unknown blocks |
| ...    | 2    | animation count |
| ...    | 12 + 2 × frames × width × height | animations |
| ...    | | rectangle table |
| ...    | 4    | compressed size of page 0 |
| ...    | compressed size | RLE16 data of page 0 |
| ...    | 4 + compressed size | page 1, when the page count is 2 |
| size−4 | 4    | checksum |

Observed type-6 files use 12-byte rectangle entries. Because the pages carry
their own sizes, the entry size is not implied by the file size: a reader can
try both 12 and 14 and keep the one whose page walk ends exactly on the
checksum.

## RLE16 pages

A type-6 page is a sequence of little-endian `u16` LEN/DATA pairs:

| LEN | Meaning |
| --- | ------- |
| `0x0000..0x7FFF` | fill `LEN + 1` halfwords with the following `u16` |
| `0x8000..0xFFFF` | copy `(LEN & 0x7FFF) + 1` halfwords from the stream |

The decompressed page is nominally 0x20000 bytes, but real streams vary: the
extracted files decode to sizes from 0x1FFDA to 0x20002. A reader should cap
the output at 0x20002 bytes and treat anything past the nominal 0x20000-byte
page as absent. A truncated run, a copy that runs past the end of the stream,
or output beyond the cap is a corrupt page.

For example, in the SLUS data:

| File | Rectangles | Pages | Compressed size | Decompressed size |
| ---- | ---------- | ----- | --------------- | ----------------- |
| `TB21.BIN` | 64 | 1 | 53500 | 0x20000 |
| `TK16_TRK.BIN` | 111 | 1 | 31328 | 0x20000 |
| `STILLOPH.BIN` | 1920 | 1 | 26604 | 0x1FFFA |

## Checksum

The last four bytes are the sum of every preceding byte, modulo 2^32.

## Rectangle table

The table directly follows the header and is followed by the page data.

### Retail (12-byte) rectangles

Each entry starts with a four-byte prefix:

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 1    | `texpage`: page index in bits 2-7; the x offset in halfwords is `(texpage & 3) * 64` |
| 1      | 1    | `colors`: low nibble is the colour depth, `0` = 4bpp, `1` = 8bpp, `2` = 16bpp; high nibble unknown |
| 2      | 1    | `clut_y`: CLUT row; the palette starts at x = 0, y = `clut_y` in the page |
| 3      | 1    | unknown, zero in the observed data |

The next eight bytes are four (u, v) byte pairs, in the order BL, BR, TL, TR:

```
BL[0] == TL[0]     BL[1] == BR[1]
BR[0] == TR[0]     TL[1] == TR[1]
```

`u` and `v` are **pixel** coordinates, not halfwords. The rectangle covers
`u0..u1` and `v0..v1` inclusively, where `u0`/`v0` come from BL and `u1`/`v1`
from TR; `width = u1 - u0 + 1` and `height = v1 - v0 + 1`.

### Early (14-byte) rectangles

The entry has a six-byte prefix followed by the same eight UV bytes at offset
6. The first `u16` of the prefix is not always `1`: over the 43,703 early
rectangles in the observed data it takes the values 0 to 7, so a reader must
not treat it as a constant.

This layout has no texpage, depth or CLUT field and no in-page palette. A
reader falls back to 8bpp indices and renders them as grey levels.

For type-4 and type-5 containers the entry size is not stored; it is
`(file size − 4 − table offset − pages × 0x20000) / rectangle count` and is
either 12 or 14. Type-6 containers use the stored page sizes instead, as
described above.

## Pages

A page count above 64 is not representable: a rectangle addresses its page in
`texpage >> 2`, and `texpage` is a single byte, so at most 64 pages exist. The
observed files carry 1 or 2 pages. A reader should reject a container that
claims more.

Except for type-6 containers, each page is 0x20000 bytes: 65536 little-endian
`u16`, with a row stride of 256 halfwords (512 bytes). A type-6 page is
decompressed first and then uses the same layout.

The page is selected by `texpage >> 2`. Within it, `x_off = (texpage & 3) * 64`
is a halfword offset, `u = u0 + x` and `v = v0 + y` are page pixel
coordinates, and `page[]` indexes halfwords:

| Depth | Texel lookup | Palette lookup |
| ----- | ------------ | -------------- |
| 4bpp  | `mem = page[v * 256 + x_off + u / 4]`, `idx = (mem >> ((u % 4) * 4)) & 0xf` | `page[clut_y * 256 + idx]` |
| 8bpp  | `mem = page[v * 256 + x_off + u / 2]`, `idx = (mem >> ((u % 2) * 8)) & 0xff` | `page[clut_y * 256 + idx]` |
| 16bpp | `colour = page[v * 256 + x_off + u]` | none |

No lookup may leave the page. `x_off` is up to 192 halfwords and `u` up to 255
pixels, so at 8bpp and 16bpp the texel index can exceed the page's 65536
halfwords; at 4bpp it reaches exactly 65535 at most, and the largest palette
entry (`clut_y` 255, index 255) ends exactly on the page end. An index outside
the page, and a page index beyond the page count, describe no texel: render
them transparent rather than reading whatever follows the page in the file.

A colour word is BGR555: bits 0-4 red, 5-9 green, 10-14 blue, bit 15 unused.
Each component is expanded with `(c << 3) | (c >> 2)`. Alpha is 255 when the
colour word is non-zero and 0 when it is zero.

For the early layout, with no texpage or CLUT, a texel is the page byte at
`v * 512 + u` and is rendered as a grey level (index 0 is transparent).

## Open questions

* The early 14-byte rectangle's leading `u16` takes the values 0 to 7, but
  what it means is not established. One-page files never carry a value above
  3, while some two-page files carry 4 to 7 and others stay within 0 to 3, so
  it is not a simple page selector.
* The early layout's row stride is taken to be 512 bytes, the same window the
  retail layout uses, but no independent check has confirmed it.
* No observed page uses 16bpp, so that branch is exercised only by crafted
  files.
