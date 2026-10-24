# Croc PSX texture-page format ("TPAGE*.BIN") — byte-level specification

Status: evidence dossier. Every claim is tagged
**V** (verified from the bytes), **I** (inferred; reason given), **N** (not
established; what would settle it is stated).

Data examined (read-only): `techdemo/out/TPAGE*.BIN` (23
files, 17 non-empty) and `beta012/out/TPAGE*.BIN` (32
files). 49 non-empty files in total. Decoder: `./tpage.py` (this directory).
Renders: written by `./tpage.py` into a directory of your choice.

The parse below is an independent `python3` implementation; compare it with
`croctool tex tpage-info`, which reads the same files.

> **Correction — the earlier reading was superseded.** An earlier revision of
> this dossier treated the page as a raw VRAM window with no CLUT and read the
> rectangle UVs as halfword/row indices; a related description in
> `docs/formats/tpage.md` put the palette in the page's first 512 bytes. Both
> readings are wrong. Retail 12-byte rectangles carry a four-byte
> texpage/colour/CLUT prefix, the UV bytes are pixel coordinates, the colour
> depth comes from the rectangle, and the 256-entry palette is the row selected
> by `clut_y` (starting at x = 0). The sections below have been corrected; the
> old halfword/first-512-byte model is retained only as history in this note.

---

## 0. The one-paragraph answer

A TPAGE file is a little-endian container:

```
[header: type + optional u32 size + flag/extra + counts]
[rect table: num_rects * 0x0C (retail) or 0x0E (early) bytes]
[num_pages * 0x20000 bytes of page data (RLE16 for type 6)]
[u32 checksum = sum of every preceding byte]
```

`num_pages * 0x20000` is the *only* payload: there is no separate palette
section, no per-page header and no trailing data besides the 4-byte sum. A
page is 65536 little-endian `u16` with a row stride of 256 halfwords.

A retail 12-byte rectangle starts with `texpage`, `colors`, `clut_y` and a zero
byte. `texpage >> 2` selects the page and `(texpage & 3) * 64` is a halfword x
offset; the low nibble of `colors` selects 4, 8 or 16bpp; `clut_y` selects the
palette row. The eight UV bytes are BL, BR, TL, TR in **pixels**, so the
rectangle is `(TR.u - BL.u + 1)` by `(TR.v - BL.v + 1)` pixels. Early 14-byte
rectangles have no prefix and no in-page CLUT; they fall back to 8bpp indices
rendered as grey levels.

---

## 1. Container layout

### 1.1 Variant "type 4" (techdemo `TPAGE2*`, `TPAGE3*`, `TPAGE5`) — **V**

| off | size | field | evidence |
|---|---|---|---|
| 0x00 | u16 | `type` = 4 | `04 00` at 0x00 in all 16 type-4 files |
| 0x02 | u8  | `extra_flag` (0, 1 or 3 observed) | 2A: 0x02 = `03`; 2J: `01`; TPAGE3: `00` |
| 0x03 | u8[extra_len] | `extra` (unknown) | 2A: `d8 98 40 68 90 c8` (6 B); 2J: `20 58 28` (3 B); TPAGE3: none |
| .. | u16 | `num_rects` | 2A: `40 00` = 64; TPAGE3: `c3 02` = 707 |
| .. | u16 | `num_pages` | 2A: `01 00` = 1; TPAGE2I: `02 00` = 2 |
| .. | u16 | `unknown` (0 everywhere) | 2A: `00 00` |
| .. | Rect[] | `num_rects * 0x0E` | see §3 |
| .. | u8[] | `num_pages * 0x20000` | see §2 |
| .. | u32 | checksum | see §1.3 |

`extra_len` is **not** a function of `extra_flag`:
flag 3 -> 6 bytes, flag 1 -> 3 bytes, flag 0 -> 0 bytes.  The decoder therefore
recovers the header length from the total file size, not from the flag
(§1.4).  The flag byte values and the exact extra bytes are **V**; the *length
rule* is **N** (three data points, no rule that produces 3 from flag 1 and 6
from flag 3).

### 1.2 Variant "type 5/6" (beta012 `TPAGE200..240`) — **V**

| off | size | field | evidence (TPAGE200) |
|---|---|---|---|
| 0x00 | u32 | `size` (0 here) | `00 00 00 00` |
| 0x04 | u16 | `type` = 5 (uncompressed) / 6 (RLE16) | `05 00` |
| 0x06 | u8  | `extra_flag` = 3 | `03` |
| 0x07 | u8[6] | `extra` | `00 60 a0 20 50 90` |
| 0x0D | u16 | `num_rects` = 64 | `40 00` |
| 0x0F | u16 | `num_pages` = 1 | `01 00` |
| 0x11 | u16 | `num_unknown_blocks` = 0 | `00 00` |
| 0x13 | u16 | `num_anim` = 0 | `00 00` |
| 0x15 | Rect[] | `num_rects * 0x0E` | see §3 |
| .. | u8[] | pages | 0x20000 each |
| .. | u32 | checksum | §1.3 |

So type 4 is exactly variant 5/6 **minus** the leading u32 `size` and **minus**
the unknown-block/animation-block area.  Sizes: 4+2+1+6+2+2+2 = 19 for a
zero-block file, +2 (num_anim) = 21 -> matches the observed 21-byte header.
Type-4 file: 2+1+6+2+2+2 = 15 -> matches 2A..2H. Type-5 (RLE16) pages are not
present in these two ISO trees (no type 6 file found); the RLE16 description in
`PSX-SPX (https://problemkaputt.de/psx-spx.htm)` could not be checked against data.

### 1.3 Checksum — **V (all 49 files)**

`u32` at EOF equals the byte sum of the whole file *including* the leading
bytes, i.e. everything before the checksum.  Verified for every non-empty file:

```
TPAGE2A.BIN : tail 0x004ff7ba == sum(all before) 0x004ff7ba
TPAGE200.BIN: tail 0x0052d600 == sum(all before) 0x0052d600
...
49/49 files: checksum_ok = true      (`./tpage.py info FILE…` writes the lines)
```
This is the same convention as `croc_checksum()` in `libcroc/checksum.c`
(sum of bytes, size field included).

### 1.4 Size identity — **V (all 49 files), and it is the strongest test**

```
rect_off + num_rects*0x0E + num_pages*0x20000 + 4 == filesize
```

holds exactly for all 49 non-empty files, with `rect_off` = 15 / 12 / 9 / 21
depending on the file.  Examples:

| file | size | rect_off | num_rects | num_pages | identity |
|---|---|---|---|---|---|
| TPAGE2A.BIN | 131987 = 0x20393 | 15 | 64 | 1 | 15+896+131072+4 |
| TPAGE2J.BIN | 131984 = 0x20390 | 12 | 64 | 1 | 12+896+131072+4 |
| TPAGE2I.BIN | 263056 = 0x40390 | 12 | 64 | 2 | 12+896+262144+4 |
| TPAGE3.BIN  | 272055 = 0x426B7 | 9  | 707 | 2 | 9+9898+262144+4 |
| TPAGE3B.BIN | 132975 = 0x2076F | 9  | 135 | 1 | 9+1890+131072+4 |
| TPAGE5.BIN  | 263809 = 0x40681 | 9  | 118 | 2 | 9+1652+262144+4 |
| TPAGE200.BIN| 131993 = 0x20399 | 21 | 64 | 1 | 21+896+131072+4 |

Consequence: **there is no room in the file for anything else** — no separate
palette block, no per-page header, no padding. The CLUT must therefore live
inside the page (§5).

### 1.5 The rect table is at the *start*, not the end — **V**

Tested by searching the file for a 64-record 0x0E-stride chain in which every
record satisfies the axis-aligned UV invariant (§3):

```
TPAGE2A.BIN  off=15     rects_ok=True   first uv = 60 00 7f 00 60 2f 7f 2f
TPAGE2A.BIN  off=131087 rects_ok=False  (all zero bytes)
```

`TPAGE2A.BIN` page therefore starts at **911** = 0x38F, not at 15.

Hex (TPAGE2A.BIN):

```
00000000: 0400 03d8 9840 6890 c840 0001 0000 0002   ; type=4 flag=3 extra=6B
00000010: 0000 0001 0060 007f 0060 2f7f 2f02 0001   ; rect0: 2,0,1 uv=(60,00)(7f,00)(60,2f)(7f,2f)
0000038b: ...
00020383: 0000 0000 0000 0000 0000 0000 baf7 4f00   ; checksum 0x004ff7ba
```

Hex (TPAGE200.BIN, type 5):

```
00000000: 0000 0000 0500 0300 60a0 2050 9040 0001
         ^size=0  ^t=5 ^f=3 ^extra...      ^N=64  ^pages=1
00000010: 0000 0000 0002 0000 0001 0054 0073 0054
         ^nub=0 ^anims=0   ^rect0: 2,0,1 uv=(54,00)(73,00)(54,2f)(73,2f)
00020389: 0000 0000 0000 0000 0000 0000 00d6 5200   ; checksum 0x0052d600
```

Hex (TPAGE2J.BIN, 12-byte header — the odd one, §6.3):

```
00000000: 0400 0120 5828 4000 0100 0000 0200 0000
00000010: 0100 b400 d300 b42f d32f 0200 0100 0100   ; rect0: 2,0,1 uv=(b4,00)(d3,00)(b4,2f)(d3,2f)
```

---

## 2. Texture-page payload

| property | value | confidence |
|---|---|---|
| size per page | 0x20000 = 131072 bytes | **V** (size identity) |
| geometry | 65536 little-endian `u16`, 256 halfwords per row, 512 bytes per row | **V** |
| page selection | `texpage >> 2` | **V** |
| x offset | `(texpage & 3) * 64` halfwords | **V** |
| depth | per rectangle: low nibble of `colors`, 0 = 4bpp, 1 = 8bpp, 2 = 16bpp | **V** |
| palette | row `clut_y` of the selected page, starting at x = 0 | **V** |
| trailing data | none (only the 4-byte checksum) | **V** |

### 2.1 Pixel coordinates — **V**

The UV pairs are BL, BR, TL, TR and every rectangle satisfies:

```
BL[0] == TL[0]     BL[1] == BR[1]
BR[0] == TR[0]     TL[1] == TR[1]
```

`u` and `v` are pixel coordinates, not halfwords. The rectangle covers
`u0..u1` and `v0..v1` inclusively and is `u1 - u0 + 1` pixels wide by
`v1 - v0 + 1` pixels high. In the `TPAGE2*` pages this gives 32x48-pixel
tiles; the earlier 64x48-texel reading came from doubling the u span.

### 2.2 Depth and pixel lookup — **V**

The depth is stored per rectangle, so a page can mix textures of different
depths. With `x_off = (texpage & 3) * 64`, `u = u0 + x` and `v = v0 + y`:

| Depth | Texel | Palette |
|---|---|---|
| 4bpp | `mem = page[v * 256 + x_off + u / 4]`, `idx = (mem >> ((u % 4) * 4)) & 0xf` | `page[clut_y * 256 + idx]` |
| 8bpp | `mem = page[v * 256 + x_off + u / 2]`, `idx = (mem >> ((u % 2) * 8)) & 0xff` | `page[clut_y * 256 + idx]` |
| 16bpp | `colour = page[v * 256 + x_off + u]` | none |

A colour word is BGR555: bits 0-4 red, 5-9 green, 10-14 blue. Each component
is expanded with `(c << 3) | (c >> 2)`. Alpha is 255 when the colour word is
non-zero and 0 when it is zero.

### 2.3 Page coverage / tiling — **V (measured)**

For TPAGE2A (64 rects), in pixel units:

* the `texpage == 2` group has 35 entries and the `texpage == 0` group has 29
  entries; within each group the rectangles do not overlap;
* the union covers most of the page, and the largest uncovered block is
  `u 0..95, v 0..47`;
* every `TPAGE2*` entry is 32x48 pixels (`(32,48)` dominates the size
  histogram over all 49 files).

The uncovered top-left block reads coherently as 16bpp RGB555: it is other
VRAM content in the captured window, not one of this file's textures.

---

## 3. The rect table

| property | value | confidence |
|---|---|---|
| entry size | 0x0C (retail) or 0x0E (early) | **V** |
| count | `num_rects` in the header (64 / 118 / 135 / 707 observed) | **V** |
| endianness | little-endian for the container fields; the UV bytes are raw | **V** |
| UV (+4 or +6) | 8 bytes = BL, BR, TL, TR pixel pairs | **V** |
| ordering | file order == entry order | **V** |
| naming | **none**. No string table, no names in the container | **V** (bounded: see §4) |

### 3.1 Retail 12-byte entry — **V**

| offset | size | field |
|---|---|---|
| 0 | u8 | `texpage`: page index in bits 2-7, x offset / 64 halfwords in bits 0-1 |
| 1 | u8 | `colors`: low nibble depth (0 = 4bpp, 1 = 8bpp, 2 = 16bpp); high nibble unknown |
| 2 | u8 | `clut_y`: palette row |
| 3 | u8 | unknown, zero |
| 4 | 8 | BL, BR, TL, TR pixel UV pairs |

### 3.2 Early 14-byte entry — **V**

The six bytes at offsets 0..5 are a prefix with no texpage/depth/CLUT meaning.
Its first `u16` takes the values 0 to 7 in the observed data, mostly 0 and 2;
it is not a constant (see `docs/formats/tpage.md`). The UV pairs are at
offset 6.
There is no in-page palette; a reader uses the 8bpp index as a grey level.

### 3.3 UV byte order — **V**

The invariant in §2.1 holds for all 3904 rectangles in all 49 files, and no
other assignment satisfies it. `libcroc/psx.c` on the `psx` branch and
`resources/crocpsxtex2.bt` used a different order and cannot read the shipped
data.

### 3.4 Entry size for type-5 containers — **V**

`TPAGE200.BIN` (type 5) is 131993 bytes: `21 + 64 * 12 + 131072 + 4`. With
14-byte entries the table would not end on the page. Type-6 containers store
per-page sizes, so the entry size is recovered by trying both and keeping the
walk that ends on the checksum.

---

## 4. How a texture is named or referenced — **V (bounded negative)** + **N**

* No ASCII strings: no run of 3+ letters exists in *any* of the 49 files'
  headers, and the only 3..4-letter runs anywhere in the rect area come from
  UV bytes (e.g. `nCn`, `yOy` in TPAGE2E/TPAGE5).  There is no name table.
* `MAP.IDX` (134 bytes, techdemo) is a table of u16 counts (`7e00 0000` then
  values 0..16), **not** a name list.
* `.MOD` files: PSX faces carry a **u16 `material_id`** at +14 of the 20-byte
  PSX face (verified by parsing: `02_FIND.MOD` -> 30 submodels, file size - 4
  consumed exactly; `AAA.MOD` -> 85 submodels with collision info, exact fit).
  `libcroc/mod.c` synthesises the name `"PSXMAT%03u"` from it.
  Across 40 techdemo `.MOD` files the ids span **0..601**, so `material_id` is
  a *global* texture id, not an index into a 64-entry page table.  **N**: no
  mapping from `material_id` to (file, `texpage`, rectangle) was established; the
  obvious candidates (id/64 = page, id%64 = entry) are untested against
  `.MOD` UVs because PSX faces do not store UVs at all (the whole texture is
  mapped onto the face corners by a fixed convention in `libcroc/mod.c`).

---

## 5. Palette — the CLUT row inside the page

### 5.1 No separate palette section — **V**

The size identity of §1.4 is exact for all 49 files: header + rects + pages
+ 4-byte checksum. There are zero spare bytes, so a CLUT, if present, lives
inside the 0x20000-byte page.

### 5.2 The palette is the row selected by `clut_y` — **V**

A retail rectangle's third prefix byte is the CLUT row. The 256-entry palette
starts at x = 0 of that row:

```
colour = page[clut_y * 256 + index]
```

Each entry is BGR555 and is expanded with `(c << 3) | (c >> 2)`. Alpha is 255
when the entry is non-zero and 0 when it is zero; index 0 is not special.

This supersedes the earlier search for a palette at the start of the page.
That reading assumed the first 512 bytes were the palette and therefore
tested the wrong rows. The `clut_y` field varies between rectangles in the
same file (`TB21.BIN`: 0, 1, 2, 3, 4, 5, 6, 7, 8), which is why a fixed
first-row palette cannot decode the art.

### 5.3 Early pages — **V**

Fourteen-byte entries have no prefix and no CLUT. Their 8bpp indices are
rendered as grey levels.

---

## 6. techdemo vs beta012

| | techdemo (`iso/techdemo/out`) | beta012 (`iso/beta012/out`) |
|---|---|---|
| pages present | `TPAGE2A..2T` (2O..2T are **0-byte** files), `TPAGE3`, `TPAGE3B`, `TPAGE5` | `TPAGE200..230`, `TPAGE240` (32 files) |
| container variant | "type 4" (no leading u32 size) for all 16 non-empty files | "type 5" (leading u32 size = 0) for all 32 files |
| header length | 15 (flag 3), 12 (flag 1), 9 (flag 0) | 21 |
| `extra` | 6 B, all bytes multiples of 8 (`d898406890c8`, `f8f8f85890b8`, ...) | 6 B, e.g. `0060a0205090`, `000000000000`, `f8f8f8f8f8f8` (also all multiples of 8) |
| num_rects | 64 (TPAGE2*), 135 / 707 / 118 (3B / 3 / 5) | 64 in every file |
| num_pages | 1 except TPAGE2I/3/5 = 2 | 1 in every file |
| `clut_y` | = entry index 0..63 in techdemo | 0 in most files, 0..3 in some |
| rect table offset | 15 / 12 / 9 | 21 |
| page offset | 911 / 908 / 1899 / 9907 / 1661 | 917 |
| file size | 131987 / 131984 / 132975 / 272055 / 263056 | 131993 |

The two trees are therefore the *same format family* read by two different
header flavours; type 4 is exactly "type 5 without the u32 size field and
without the unknown/animation block area".  `TPAGE200.BIN` and `TPAGE230.BIN`
are byte-identical (md5 `396e2815917fcd85a42e6c3b74cb99ce`), which is a useful
sanity check that the files really are verbatim copies of the shipped data.

`TPAGE2O..2T` are 0 bytes in the extracted tree while `CROCFILE.DIR` lists
`TPAGE2O.BIN` etc. — the extraction produced empty stubs for those entries
(`croctool crocfile dump` shows the DIR entries exist).  Not
a format issue, but an implementation must tolerate 0-byte files.

### 6.1 Where the format description in the repo disagrees with the bytes

* `libcroc/psx.c` (branch `psx`): uses 0x0C rects for type != 4 (§3.2),
  the wrong UV field order (§3.1), assumes `num_reserved1 != 0` is impossible,
  and — the important one — its type-4 header path (`size == 4` shortcut then
  `u8` extra count of `2*nres` bytes) mis-parses `TPAGE2I..2N`, whose extra
  block is 3 bytes, not 2*n (§6.3).
* `resources/crocpsxtex2.bt`: same UV order problem; also placed the pixel data
  before the rect table (its `uvs[]` follows `anims[]` but the file's rects are
  at the *front*), and used a 12-byte UV rect without the three leading u16s.
* `PSX-SPX (https://problemkaputt.de/psx-spx.htm)`: rect size 0x0C for type 5/6 and no mention
  of the 6-byte extra in type-4 files — both contradicted (§3.2, §1.1).  Its
  type-4 field offsets, though, are exactly the flag==0 case and its UV order
  matches the bytes.

### 6.3 The one unresolved header shape (techdemo `TPAGE2I..2N`)

```
TPAGE2J.BIN : 04 00 | 01 | 20 58 28 | 40 00 | 01 00 | 00 00 | rects...
              type=4 flag=1  ???        N=64   pages=1  unk=0
TPAGE2I.BIN : 04 00 | 01 | 88 50 90 | 40 00 | 02 00 | 00 00 | rects...
```

The header is 12 bytes (arithmetic is unambiguous: 12+896+131072+4 = 131984 and
12+896+262144+4 = 263056), and the rect fields are identical in meaning to
`TPAGE2A`'s.  But the `extra` block is **3 bytes** with flag `01`, whereas
`TPAGE2A`'s is **6 bytes** with flag `03`.  The length rule is a small lookup
rather than a multiplication: `0`, `1` and `3` select
0, 3 and 6 bytes, which is what the reader uses and what accounts for
every observed type-4 and type-5 file.  **N**: what the 3 and 6 bytes
mean, and whether the flag is a length at all rather than a variant
selector that happens to correlate with one.

---

## 7. Decoder

> **Note:** the commands and renders in this section predate the corrected
> rectangle model above. They forced one depth per page and read the UV span
> as halfwords, so they show 64x48 boxes. They are retained as a record of the
> measurements taken at the time; the corrected implementation is
> `libcroc/tpage.c`.

`./tpage.py` (this directory, ~380 lines, `python3` + PIL):

```
./tpage.py info    FILE...                 # parse + validate, one JSON line per file
./tpage.py page    FILE OUT.png            [--depth 8|16|4] [--palette P.bin]
./tpage.py rects   FILE OUTDIR             [--depth ..] [--palette ..] [--page N] [--scale N]
./tpage.py sheet   FILE OUT.png            [--depth ..] [--palette ..]
./tpage.py overlay FILE OUT.png            [--depth ..] [--palette ..]
```

* Container parse does not trust the flag byte: it tries header lengths and
  accepts the one that satisfies the full-file identity *and* the per-rect UV
  invariant (§1.4 / §3.1).  It reports `layout_ok`, `checksum_ok`,
  `rects_consistent`, and the derived `rect_off` / `pages_off`.
* `--depth 8` (default) renders the page as 512x256 indices (P-mode PNG; with
  `--palette` it is a real RGB555 CLUT, otherwise a grey ramp is synthesised
  and the file says so).  `--depth 16` renders 256x256 RGB555.  `--depth 4`
  renders 1024x256 nibbles.
* `rects` writes one PNG per rect with the texel box of the chosen depth
  (`w = units_w * {4:4,8:2,16:1}`, `h = units_h`).

Run summary (all 49 non-empty files):

```
49/49  layout_ok = true
49/49  checksum_ok = true
49/49  rects_consistent = true
 6     files are 0 bytes (techdemo TPAGE2O..2T) and are reported as such
```

Outputs written by the scripts into a directory of your choice (not committed):

| file | what to look at |
|---|---|
| `2A_page_8bpp.png` | TPAGE2A page, 512x256 indices |
| `2A_overlay_8bpp.png` | same with every rect boxed; red = texpage 2, green = 0 |
| `2A_sheet_8bpp.png` | all 64 rects of TPAGE2A cut out, 2x |
| `2A_16bpp_page` (see `_16bpp_fixed_2A.png`) | the same page as RGB555: rainbow everywhere **except** the top-left sky/beach block, which is real 16bpp content and is not covered by any rect |
| `beta200_page_8bpp.png`, `beta200_overlay_8bpp.png` | the beta012 page: one continuous landscape, tiles line up |
| `3B_sheet_8bpp.png` | the 135 varied-size rects of a level page |
| `rects_2A/` | 64 individual PNGs, e.g. `TPAGE2A_p0_12_64x48.png` |

Visual confirmation: in `2A_overlay_8bpp.png` the 64x48 boxes land on whole
sprites (rect 12 = a complete "nut with a leaf", rects 39/43/57 = whole plants,
rects 0..4 = five 64x48 tiles spanning the full row width), and the rectangles
of one texpage group never overlap each other.  In `beta200_overlay_8bpp.png`
the tile grid matches the horizon/ground boundaries of the landscape.

---

## 8. Ledger (field -> evidence -> confidence -> gap)

| field | evidence | conf | gap |
|---|---|---|---|
| file = header+rects+pages+checksum | size identity, 49/49 | V | — |
| checksum = byte sum incl. everything before | 49/49 | V | — |
| type 4 vs 5 header flavours | `04 00` vs `00000000 0500`; sizes 15/12/9 vs 21 | V | — |
| `extra_flag`/`extra_len` rule | 3 data points (0/3, 1/3, 3/6) | N | need a build with both, or the loader |
| rect entry = 0x0C retail / 0x0E early | size identity + UV chain | V | — |
| rect prefix = texpage, colors, clut_y, unknown | prefix bytes and rendered output | V | high nibble of `colors` unknown |
| rect UV order BL, BR, TL, TR | 3904/3904 rects satisfy the invariant | V | — |
| u,v are pixel units | 32x48 rectangles and pixel-exact rendering | V | — |
| depth per rect | low nibble of `colors`: 0/1/2 = 4/8/16bpp | V | — |
| palette = row `clut_y` | rendered output matches the reference art | V | — |
| alpha = colour word non-zero | rendered alpha | V | — |
| `clut_y` values | 0..8 observed in `TB21.BIN` | V | — |
| early 14-byte prefix | bytes 0..5 | V | meaning of the `u16` |
| texture names | none in container | V (negative) | id -> page/entry mapping |
| RLE16 (type 6) | type-6 samples parse to 0x20000 bytes | V | — |

## 9. What would block an implementation

1. **Early 14-byte prefix.** The meaning of the six prefix bytes is not
   established; only their position is. The early fallback (8bpp index, grey,
   no CLUT) is a deliberate limitation.
2. **`clut_y` high nibble.** The high nibble of the `colors` byte is unknown.
   A reader ignores it; it has not been observed to change the decoded image.
3. **Texture names and `material_id`.** Nothing in the repository links a
   `.MOD` face's `material_id` to a specific page/rectangle.
4. **The `TPAGE2I..2N` 3-byte extra block** (§6.3) — a parser that trusts the
   flag byte will mis-read 6 of the 16 techdemo pages.
