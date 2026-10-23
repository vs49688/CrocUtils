# Croc PSX texture-page format ("TPAGE*.BIN") — byte-level specification

Status: evidence dossier. Every claim is tagged
**V** (verified from the bytes), **I** (inferred; reason given), **N** (not
established; what would settle it is stated).

Data examined (read-only): `techdemo/out/TPAGE*.BIN` (23
files, 17 non-empty) and `beta012/out/TPAGE*.BIN` (32
files). 49 non-empty files in total. Decoder: `./tpage.py` (this directory).
Renders: `out/`.

Tooling note: the repo's own `croctool` binaries in `cmake-build-*/` do not run
in this environment (dynamic loader error), so all parsing below was done with
`python3` reading the files directly.

---

## 0. The one-paragraph answer

A TPAGE file is a little-endian container:

```
[header: type + optional u32 size + flag/extra + counts]
[rect table: num_rects * 0x0E bytes]
[num_pages * 0x20000 bytes of raw texture-page data]
[u32 checksum = sum of every preceding byte]
```

`num_pages * 0x20000` is the *only* payload: there is no palette, no per-page
header, no trailing data besides the 4-byte sum. The 0x20000-byte page is a
256-halfword x 256-row VRAM window; texture rectangles inside it are described
in **halfword/row units**, not texels. The rect table splits the page into
plausible, mostly non-overlapping textures, and at the 8bpp reading gives
64x48-texel tiles for the `TPAGE2*` pages (8 tiles across x 5 bands).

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
49/49 files: checksum_ok = true      (see info.jsonl)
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

Consequence: **there is no room in the file for anything else** — no palette
block, no per-page header, no padding.  This is what rules out an in-file CLUT
(§5).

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
| geometry | 256 halfwords per row x 256 rows, 512 bytes per row, bytes in file order | **V** (see below) |
| byte offset of (u,v) | `v*512 + u*2` | **V** |
| depth | 8 bpp indexed (2 texels per halfword) for the `TPAGE2*` rects | **I**, see §2.2 |
| transparency | index 0 = background/transparent | **I** (index 0 is the dominant value; 24.5k of 131k bytes in TPAGE2A, and the atlas gaps are all 0) |
| palette | **not in the file** | **V** (size identity), §5 |
| trailing data | none (only the 4-byte checksum) | **V** |

### 2.1 Why (u,v) is halfword/row and not texel/row — **V**

* Every rect's `u` stays in 0..255 and every `v` in 0..255 (`min u0 = 0`,
  `max u1 = 255`, `min v0 = 0`, `max v1 = 255` over all rects of TPAGE2A and
  TPAGE200).  A 512-byte row is exactly 256 halfwords, so `u` indexes the row
  directly and `v` indexes the row.
* Rects tile as 32 u-units x 48 v-rows: 8 columns of 32 = 256 units = the full
  row, 5 bands of 48 = 240 of the 256 rows.
* Rendering with `byte = v*512 + u*2` makes the rect borders coincide with
  visible content borders in `out/2A_overlay_8bpp.png` (e.g. rect 12 lands on a
  complete "nut with leaf" sprite).
* **Quantitative phase test** (this one is independent of any visual judgement):
  take the mean horizontal gradient per column of TPAGE2A's page at the
  `v*512 + u*2` stride (512 texels/row) and fold it modulo 64 columns.  The
  maximum is at phase 0 (energy 23.6 vs 6.8 at the worst phase), i.e. vertical
  content edges sit exactly at `x = 64k` = `u = 32k`.  The same fold modulo 48
  rows peaks at phase 0 (44.1 vs 12.5), i.e. horizontal content edges sit at
  `y = 48k = v`.  Both are exactly the tile boundaries the rect table uses, so
  the byte mapping `v*512 + u*2` is confirmed to the byte.  (The 256-texel-row
  alternative, `v*256 + u`, gives a much weaker alignment: ratio 2.20 vs 2.87
  at the 64-texel period.)

### 2.2 Depth: 8bpp — **I (strong)**, alternatives are documented

The 0x20000-byte page is exactly the size of a 16bpp 256x256 page, a 8bpp
512x256 page and a 4bpp 1024x256 page; the container does not record which.
Evidence for 8bpp:

1. Horizontally adjacent **bytes** inside a rect differ by ~1 grey level on
   average (mean |dB| 0.9..9 for the 64 rects of TPAGE2A) — the natural pixel
   unit is one byte.
2. Per-rect index histograms are dense, contiguous ranges starting at 0 (rect 3
   of TPAGE2A: exactly 0..85; rect 13: 0..161).  That is the signature of
   paletted art with a per-texture CLUT and index 0 as background.  A 4bpp
   texture can only ever use 16 index values.
3. With 8bpp the `TPAGE2*` tiles are 64x48 texels (4:3-ish), 8 columns x 5
   bands, and the 320x240 PSX framebuffer is tiled by 5x5 such tiles.
4. Rendering the same page as 16bpp RGB555 gives rainbow speckle everywhere
   except one region (below), i.e. the page is *not* 16bpp art.

Counter-evidence / caveat that keeps this at **I**: bit-7/bit-8 statistics
cannot separate 8bpp from 4bpp, and `TPAGE2A`'s page *does* contain one region
which is genuinely 16bpp:

* Region `u 0..95, v 0..47` of TPAGE2A's page: **all 4608 high bytes are
  < 0x80** (0 occurrences >= 0x80, versus 3.3% over the whole page).  Rendered
  as RGB555 it is a coherent sky/beach picture (`_topleft_16bpp.png`).
* That region is **not covered by any rect** (coverage map: `u 0..95` at
  `v 0..47` is the largest uncovered block), so it is not one of this file's
  textures — it is other VRAM content that happened to be in the captured
  window.  This is also the reason the page should be treated as a *raw VRAM
  window* rather than "an atlas image".
* What would settle the depth per texture: a build of the game, or a CLUT we
  can pair with the indices.  Until then the decoder must be told
  (`--depth 8|16|4`), and the header's `type` (4 vs 5) is *not* a depth field
  (**V**: both variants carry 8bpp-looking data).

### 2.3 Page coverage / tiling — **V (measured)**

For TPAGE2A (64 rects), in (u,v) units:

* `unk_0 == 2` group: 35 entries, 53760 cells, **no overlap within the group**
* `unk_0 == 0` group: 29 entries, 44544 cells, **no overlap within the group**
* union = 58162 of 65536 cells (88.7%), maximum overlap over both groups = 2
* largest uncovered block = `u 0..95, v 0..47` (the 16bpp picture of §2.2)

So each `unk_0` group is an independent, self-consistent tiling of the same
page, and the two groups share the page.  The same holds for every `TPAGE2*`
file (max overlap 2).  The level pages `TPAGE3/3B/5` are *not* clean tilings:
max overlap 9 / 4 / 8, and duplicate UV rects with overlapping extents do occur
(no two rects are byte-identical, but e.g. TPAGE3B has 135 rects over 4
`unk_0` layers of ~32-38 entries each).

Rect-size histogram over all 49 files (u-units x v-rows):
`(32,48)` x2953, `(32,32)` x221, `(32,16)` x105, `(24,24)` x94, `(16,16)` x67,
`(8,8)` x30, ... — `(32,48)` dominates because every `TPAGE2*` entry is exactly
that size; the level pages have the varied sizes.

---

## 3. The rect table

| property | value | confidence |
|---|---|---|
| entry size | **0x0E (14) bytes in every file**, type 4 *and* type 5 | **V** |
| count | `num_rects` in the header (64 / 118 / 135 / 707 observed) | **V** |
| endianness | little-endian u16 | **V** |
| field 0 (+0) | `unk_0` u16, 0..7 observed | values **V**, meaning **N** |
| field 1 (+2) | `unk_2` u16, "texture id" | values **V**, meaning **I** |
| field 2 (+4) | `unk_4` u16, flags/unknown | values **V**, meaning **N** |
| UV (+6) | 8 bytes = 4 (u,v) pairs: `(u0,v0) (u1,v0) (u0,v1) (u1,v1)` | **V** |
| ordering | file order == entry order; `unk_2` == entry index in most techdemo files | **V** |
| naming | **none**. No string table, no names in the container | **V** (bounded: see §4) |

### 3.1 The UV byte order is (TL, TR, BL, BR) — **V**, and two existing sources say otherwise

The invariant that holds for **all 3904 rects in all 49 files**:

```
u[0] == u[4]   u[2] == u[6]      (same u for top-left/bottom-left, and for top-right/bottom-right)
u[1] == u[3]   u[5] == u[7]      (same v for the top pair and for the bottom pair)
```

i.e. the four pairs are `(u0,v0) (u1,v0) (u0,v1) (u1,v1)` = TL, TR, BL, BR.
Concretely, `TPAGE2A` rect 0 is `60 00 7f 00 60 2f 7f 2f` -> u 0x60..0x7f,
v 0x00..0x2f.  Any other assignment breaks the equality pattern.

* `git show psx:libcroc/psx.c:read_rect()` reads the pairs as
  `uv_bl, uv_br, uv_tl, uv_tr` (TL, BL, TR, BR) and then checks
  `uv_bl[0]==uv_tl[0]`, `uv_bl[1]==uv_br[1]`, ... — with the real byte order
  those checks *fail*, so that function cannot read any of the shipped files.
  **The data contradicts the branch code here.**
* `resources/crocpsxtex2.bt` uses the same (bl, br, tl, tr) order and its
  `Assert()`s would fail in 010 Editor for the same reason.
* `PSX-SPX (https://problemkaputt.de/psx-spx.htm)` states the order as
  `x1,y1, x2,y1, x1,y2, x2,y2` — i.e. TL, TR, BL, BR — which **agrees** with
  the bytes.

### 3.2 Rect size 0x0E for type 5 as well — **V**, contradicts both references

`TPAGE200.BIN` (type 5): with 0x0C-byte rects the table would end at 21+768=789
and the file would have to be 131865 bytes; it is 131993. With 0x0E:
21+896+131072+4 = 131993 exactly.  Independently, the 0x0E-stride UV chain
starts at offset 27 (=21+6) and has 64 members; a 0x0C-stride chain (27, 39, 51,
...) does not satisfy the UV invariant at offset 39.

`libcroc/psx.c:read_rect()` uses 0x0C for `type != UNCOMPRESSED4`, and
`PSX-SPX (https://problemkaputt.de/psx-spx.htm)` says `N*0Ch` for type 5/6.  Both disagree with
the beta012 bytes.  (Both may describe other type-5 files, e.g. `FRONTEND.BIN`;
that is untested here.)

### 3.3 `unk_0` — values **V**, meaning **N**

Observed values 0..7.  Distribution per file:

| file | `unk_0` |
|---|---|
| TPAGE2A (techdemo) | {0:29, 2:35} |
| TPAGE2J (techdemo) | {0:32, 2:32} |
| TPAGE200 (beta012) | {0:32, 2:32} |
| TPAGE213 (beta012) | {0:31, 2:32, 3:1} |
| TPAGE3B (techdemo) | {0:38, 1:34, 2:32, 3:31} |

In `TPAGE2*` files it takes exactly two values and the two value-groups tile the
page independently (§2.3) — consistent with "which texture set/bank the page
currently holds" (two alternative uploads of the same VRAM area).  In the level
pages it takes 4..8 values and each value again covers most of the page.
Alternative readings that were tested and are *not* supported: "bit depth"
(TPAGE2A has 16bpp-looking and 8bpp-looking rects with the same `unk_0`),
"page index" (all `TPAGE2A` rects have `unk_0` 0 or 2 while there is only 1
page).

### 3.4 `unk_2` — "texture id" — **I**

* `TPAGE2A/2B/.../2N`: `unk_2` == entry index, 0..63, strictly increasing.
* `TPAGE200`: constant 0 for all 64 entries.
* `TPAGE213`: {0:55, 1:6, 2:2, 3:1}.
* `TPAGE3B`: 0..53 with repeats.

So it is "an id assigned by whatever built the file", and it is *not* unique in
the beta012 files.  No table anywhere in the repository maps it to a name.

### 3.5 `unk_4` — flags/unknown — **N**

* All `TPAGE2*` files: `unk_4` == 1 for every entry.
* `TPAGE213`: {1:55, 0:9}.
* `TPAGE3B`: {0:109, 1:11, 256:6, 512:6, 1024:2, 2048:1} -> looks like a
  bitfield with bit 0 plus one of bits 8..11 set; bit-set examples:
  `TPAGE3` rect 0 has `unk_4 == 0x0400`.

Nothing in the container disambiguates "flags", "palette slot" or "byte size".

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
  mapping from `material_id` to (file, `unk_0`, `unk_2`) was established; the
  obvious candidates (id/64 = page, id%64 = entry) are untested against
  `.MOD` UVs because PSX faces do not store UVs at all (the whole texture is
  mapped onto the face corners by a fixed convention in `libcroc/mod.c`).

---

## 5. Palette — re-opened: not a separate section, and not found inside the page

### 5.1 Proved: there is no separate palette section — **V**

1. The size identity of §1.4 is exact for all 49 files: header + rects + pages
   + 4-byte checksum.  There are zero spare bytes.
2. The `extra` block is 0, 3 or 6 bytes — far too small for a CLUT.

So a CLUT, if present at all, has to live *inside* the 0x20000-byte page, which
is a raw VRAM window.  That was re-opened and tested (this is the operator's
point, and it is correct in principle — but it did not survive the data).

### 5.2 Six in-page CLUT hypotheses, tested and ruled out

Bounded by construction: only offsets a PlayStation CLUT can occupy, and no
per-candidate image rendering except for the handful of winners.

| # | hypothesis | test | verdict |
|---|---|---|---|
| H1 | `unk_4` is a PSX CLUT word: `clut_x=(v&0x3F)*16`, `clut_y=(v>>6)&0x1FF` | TPAGE2A has `unk_4 = 1` for all 64 rects -> CLUT (16,0); that 16x16 block is 256 entries of pale blue (entry 0 = RGB `(152,184,224)`), and rendering rects 0/12/13/34/39/55 with it gives flat pale-blue images. TPAGE3B's `unk_4` in {0,1,256,512,1024,2048} decode to (0,0),(16,0),(0,4),(0,8),(0,16),(0,32); rendering its 135 rects with each rect's implied CLUT gives the garish output in `out/_3B_unk4_clut_grid.png`. | **ruled out** as a pointer into the page. It could still be an *absolute VRAM* CLUT word, in which case the page window's origin is not in the file and it cannot be resolved from the page alone — that is an open question (§9). |
| H2 | a full row is a 256-entry linear palette | rows of TPAGE2A / TPAGE213 / TPAGE3B scanned for span>200, mean step<12, monotonicity>0.6, >=48 non-zero entries | **0 rows** in all three |
| H3 | a 256-entry colour ramp anywhere in the page (row-major, all 65536-256 windows, vectorised) | span>300 (of a possible 765), mean step<9, monotonicity>0.85 | **0 windows** in TPAGE2A, TPAGE200 and TPAGE3B. Relaxing to narrow spans turns up only 8bpp *art*: e.g. TPAGE2A row 254 scores best but consists of palindromic halfwords (`7f7f 7f7f 6161 6161 3d3d ...`), i.e. equal neighbouring *bytes* = smooth index data, not a palette. |
| H4 | 16x16 PSX CLUT blocks (256 candidates per page, scored by adjacency-coherence) | `tpage.py cluts`; best blocks land at (u 80/96/112, v 32) — inside the uncovered top-left block | renders pale blue/sand, **not art**. The metric is a hint only; its winner was visually checked and rejected. |
| H5 | the uncovered top-left block (`u 0..95, v 0..47`) is a CLUT bank | cut it both ways: 6x3 = 18 hardware 16x16 CLUTs (`out/_2A_r12_18blk.png`) and 18 linear 256-entry palettes from the block's row-major order (`out/_2A_r12_18pal.png`), applied to rect 12 ("nut with a leaf") | all 36 renders are monotone pale blue->sand slices of one smooth gradient. The block behaves like a **single 16-bit gradient**, not like a palette bank. |
| H6 | an in-page palette exists in another build | `TPAGE213.data` (untracked, 0x20000 bytes, mtime 2022, md5 `11a8ddd212e9`) — **not** the page of beta012's `TPAGE213.BIN` (page md5 `c16d81b596de`); its row 0 starts `7fff 7fdd 7fdc 7bba ...`, which looks exactly like a 256-entry ramp | but the even and odd halfwords form two *different* interleaved ramps — the signature of smooth 8bpp art read as 16-bit. Applying it to our art gives flat two-tone output (`out/_TPAGE2A_with_tp213data_pal.png`). **Does not yield a palette.** |

Reproduce all of the above with:

```
./tpage.py cluts cmake-build-work/iso/techdemo/out/TPAGE2A.BIN \
                 cmake-build-work/iso/beta012/out/TPAGE213.BIN \
                 cmake-build-work/iso/techdemo/out/TPAGE3B.BIN
```

which prints, per page, the palette-like rows, the number of wide-gamut linear
ramps, and the best 16x16 blocks.

### 5.3 Why "the CLUTs are in the tpages" may still be true of other builds

* The container is identical across the builds we have, but the *page layout* is
  not: `TPAGE213.data` (a 0x20000-byte blob from some other build, kept in the
  repo root since 2022) has 70267 non-zero bytes in rows 0..192 and reads as a
  clean page, while our beta012 `TPAGE213.BIN` page is a dense texture atlas.
  A build whose pages are "one palette plus art" would look like that blob.
* Croc PSX 8bpp assets demonstrably ship without a palette next to the pixels:
  `LOAD.IMG`/`MAP.IMG`/`OVER.IMG`/`WARNING.IMG` are 153608 = 4-byte header
  (`40 01 f0 00` = 320x240) + 2 x 320x240 8bpp frames + 4-byte checksum, with
  no CLUT anywhere in the file.  So "palette lives elsewhere" is a normal
  pattern for this game.
* What would settle it: a type-6 (RLE16) texture file (none in either ISO
  tree), one of the other builds listed in the `psx` branch manifests
  (`slus00530`, `slus01055`, `sles00593`) — `TPAGE213.data` appears to come
  from one of those — or the game binary's palette table.

### 5.4 What an implementation can do today

`./tpage.py` renders indices (P-mode PNG, greyscale ramp by default) and accepts
an external 256-entry RGB555 CLUT with `--palette FILE`.  The greyscale renders
look like coherent artwork, which is itself evidence that **index order is
close to luminance order** — consistent with the operator's "colour ramp"
memory — so a shipped palette is very likely a luminance ramp, but it is not in
these files.  **N**: the palette's location.

## 6. techdemo vs beta012

| | techdemo (`iso/techdemo/out`) | beta012 (`iso/beta012/out`) |
|---|---|---|
| pages present | `TPAGE2A..2T` (2O..2T are **0-byte** files), `TPAGE3`, `TPAGE3B`, `TPAGE5` | `TPAGE200..230`, `TPAGE240` (32 files) |
| container variant | "type 4" (no leading u32 size) for all 16 non-empty files | "type 5" (leading u32 size = 0) for all 32 files |
| header length | 15 (flag 3), 12 (flag 1), 9 (flag 0) | 21 |
| `extra` | 6 B, all bytes multiples of 8 (`d898406890c8`, `f8f8f85890b8`, ...) | 6 B, e.g. `0060a0205090`, `000000000000`, `f8f8f8f8f8f8` (also all multiples of 8) |
| num_rects | 64 (TPAGE2*), 135 / 707 / 118 (3B / 3 / 5) | 64 in every file |
| num_pages | 1 except TPAGE2I/3/5 = 2 | 1 in every file |
| `unk_2` | = entry index 0..63 | 0 in most files, 0..3 in some |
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
(other agents' `dir_techdemo_1_1.dir.json` shows the DIR entries exist).  Not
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
`TPAGE2A`'s is **6 bytes** with flag `03`.  A length rule that produces both
(flag*2 for 3 -> 6, and 3 for 1) does not exist, so the byte at 0x02 is
probably a *variant/version selector* rather than a length.  **N**: what the
3 bytes mean, and what flag 1 selects.  What would settle it: a type-4 file
with flag 1 *and* flag 3 side by side in one build, or a disassembly of the
loader.

---

## 7. Decoder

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

Outputs in `out/`:

| file | what to look at |
|---|---|
| `2A_page_8bpp.png` | TPAGE2A page, 512x256 indices |
| `2A_overlay_8bpp.png` | same with every rect boxed; red = `unk_0` 2, green = 0 |
| `2A_sheet_8bpp.png` | all 64 rects of TPAGE2A cut out, 2x |
| `2A_16bpp_page` (see `_16bpp_fixed_2A.png`) | the same page as RGB555: rainbow everywhere **except** the top-left sky/beach block, which is real 16bpp content and is not covered by any rect |
| `beta200_page_8bpp.png`, `beta200_overlay_8bpp.png` | the beta012 page: one continuous landscape, tiles line up |
| `3B_sheet_8bpp.png` | the 135 varied-size rects of a level page |
| `rects_2A/` | 64 individual PNGs, e.g. `TPAGE2A_p0_12_64x48.png` |

Visual confirmation: in `2A_overlay_8bpp.png` the 64x48 boxes land on whole
sprites (rect 12 = a complete "nut with a leaf", rects 39/43/57 = whole plants,
rects 0..4 = five 64x48 tiles spanning the full row width), and the rectangles
of one `unk_0` group never overlap each other.  In `beta200_overlay_8bpp.png`
the tile grid matches the horizon/ground boundaries of the landscape.

---

## 8. Ledger (field -> evidence -> confidence -> gap)

| field | evidence | conf | gap |
|---|---|---|---|
| file = header+rects+pages+checksum | size identity, 49/49 | V | — |
| checksum = byte sum incl. everything before | 49/49 | V | — |
| type 4 vs 5 header flavours | `04 00` vs `00000000 0500`; sizes 15/12/9 vs 21 | V | — |
| `extra_flag`/`extra_len` rule | 3 data points (0/3, 1/3, 3/6) | N | need a build with both, or the loader |
| rect entry = 0x0E | size identity + 0x0E UV chain, all files | V | — |
| rect UV order TL,TR,BL,BR | 3904/3904 rects satisfy it, no other order does | V | — |
| u,v are halfword/row units | u,v range 0..255 vs 512-byte rows; overlay alignment | V | — |
| depth 8bpp for TPAGE2* | index histograms, adjacent-byte smoothness, aspect | I | a CLUT, or the game |
| index 0 = transparent/background | dominant value, atlas gaps are 0 | I | one textured frame |
| palette location | absent from container (§5.1); six in-page layouts excluded (§5.2) | V / N | **where it is** (other build, EXE, or absolute-VRAM CLUT word) |
| `unk_0` | values 0..7; two groups tile the page independently | N | meaning |
| `unk_2` | = entry index in techdemo; small class id in beta | I | uniqueness rule |
| `unk_4` | 1 in TPAGE2*; 0/1/256/512/1024/2048 in level pages | N | meaning |
| texture names | none in container; MAP.IDX is counts; MOD has global `material_id` | V (negative) | id -> page/entry mapping |
| RLE16 (type 6) | no type-6 file in either tree | N | a type-6 sample |

## 9. What would block an implementation

1. **CLUT source.** Rendering correct colours is impossible from these files
   alone; §5.2 lists the six in-page layouts that were tested and excluded, and
   `tpage.py cluts` reproduces the search.  An implementation can ship the pages as indexed PNGs, but must be
   given the palette from somewhere else.
2. **Per-texture depth.** The container does not record 4/8/16bpp per rect.
   The 8bpp reading is well supported for `TPAGE2*` but the presence of a real
   16bpp region inside `TPAGE2A`'s page shows the page is a VRAM window, not a
   homogeneous image.  An implementation should make depth a parameter.
3. **`unk_0` / `unk_4` semantics.** Needed if a converter is supposed to know
   which of the two overlapping texture sets is "live", or to honour whatever
   `unk_4` encodes (bit 0 plus bits 8..11).
4. **`material_id` -> texture mapping.** Nothing in the repository links a
   `.MOD` face's `material_id` (0..601) to a specific page/rect.
5. **The `TPAGE2I..2N` 3-byte extra block** (§6.3) — a parser that trusts the
   flag byte will mis-read 6 of the 16 techdemo pages.
