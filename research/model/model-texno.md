# Is the PSX face `tex_no` an index into the current texture page's rect table?

Evidence dossier for the CrocUtils tree. The scripts beside this file
reproduce the measurements; `report.py` rewrites its `scan_*.json` there.

Scope: the two shipped model corpora
(`slus/out/*.MOD`, 126 files; `techdemo/out/*.MOD`,
410 files), the retail texture page `slus/out/TPAGE213.BIN`, the
23 techdemo `TPAGE*.BIN` files, and the container indexes that ship next to them
(`manifest.json`, `CROCFILE.DIR`, `MAP.IDX`). No tracked file was modified; nothing was
executed from the game.

Label key: **V** = verified from bytes/instruction-level arithmetic; **I** = inferred, reason
given; **N** = not established, plus what would settle it.

---

## 0. Verdict (lead)

1. **V — the claim is false as stated.** `tex_no` is not an index into a 64-entry rect
   table. Retail `tex_no` reaches **578** (435 distinct values), techdemo **705**
   (659 distinct). **69.1 %** of retail textured faces and **63.7 %** of techdemo textured
   faces carry a value ≥ 64, i.e. beyond the last rect of every page in both corpora.
2. **V — the retail page really does have exactly 64 rects**, so this is not a matter of a
   bigger table: `TPAGE213.BIN` declares `num_rects = 0x0040` at offset 13 and the file size
   pins the count arithmetically (21 + 64×12 + 0x20000 + 4 = 131865 = file size).
3. **I — what it is instead:** a dense, sequentially allocated **texture-slot id** for the
   model's material set, spanning several pages. The data is consistent with
   `page = tex_no / 64, rect = tex_no % 64` (every page in both corpora holds exactly 64
   crops), but the bytes in this repository do **not** prove that decomposition.
4. **V — the model carries no tpage reference at all.** The MOD container is a 4-byte header
   (`u16 num_submodels`, `u16 flags` ∈ {0,1}) plus a 4-byte trailing byte-sum checksum;
   verified for all 126 + 405 parseable files. There is no name, no page id, no palette
   field, and no `"TPAGE"` string anywhere in any retail `.MOD`.
5. Design consequence: a renderer cannot resolve `tex_no` from a model alone, and cannot
   resolve it from `TPAGE213.BIN` alone either (that page covers at most ids 0..63, 31 % of
   faces). It needs the per-material-set page list, which is **not** in the shipped root
   archive.

---

## 1. Method / parser

`research/model/modparse.py` is an independent Python parser written against the
bytes (it seeks, it does not decompile). `libcroc/mod.c` was read first and agrees with the
bytes; the only disagreement found with the *documentation* is the field semantics of the pad
byte discussed in §5.2.

On-disk MOD layout actually observed (all little-endian):

| offset | size | field |
|---|---|---|
| 0 | 2 | `u16 num_submodels` (1..236 retail, 1..125 techdemo) |
| 2 | 2 | `u16 flags` — only 0x0000 and 0x0001 occur in either corpus |
| 4 | 4 | `u32 radius` |
| 8 | 72 | 9 × (u16 x,y,z,pad) bounding box |
| 80 | 4 | `u32 num_vertices` |
| 84 | 8·nv | vertices (x,y,z,pad as x0412) |
| … | 8·nv | normals |
| … | 4 | `u32 num_faces` |
| … | 20·nf | PSX faces |
| … | 44·(x+y) | collision block if file flags bit 0 |
| end−4 | 4 | `u32` = sum of all preceding bytes (verified 126/126, 405/405) |

PSX face = 20 bytes: 8-byte normal (x,y,z,pad), 4 × `u16` indices (offsets 8..15),
`u16` at 16..17 (texture id when flags bit 0 set; r,g otherwise), `u8` at 18 (b),
`u8` at 19 (flags). Flag bits observed in both corpora: 0x00/0x01/0x03/0x08/0x10/0x20/0x40/0x80
combinations; `libcroc/include/libcroc/moddef.h` documents only bits 0, 3, 4 — bit 7 (0x80) is used by real
data (0x80 set on 53 343 of 97 773 retail faces = 55 %; 35 077 of them are 0x89)
and is undocumented.

Field-role check (V, §5.1): faces with flag bit 0 clear hold RGB triples
(white 255,255,255 ×5320; (135,179,0) ×5201; black ×2928 …), 76 distinct colours — so the
`u16` at 16..17 is a colour for those and a texture id for bit-0-set faces. Inverting the bit
would make the “texture ids” become wide, colour-like values (0..65535, 71 distinct), which is
implausible; the `mod.c` reading is confirmed by the data.

---

## 2. Q1 — `tex_no` distribution

Both corpora parsed from scratch (`report.py`, results `scan_retail.json`,
`scan_techdemo.json`).

### 2.1 Retail (`slus/out`, 126 `.MOD`)

* files parsed: **126 / 126** (all PSX face layout), 0 rejected
* faces: **97 773** total — 63 587 textured, 34 186 untextured
* textured faces with a texture id: **63 587**
* distinct `tex_no`: **435**; **min 0, max 578**; coverage 435/579 = **75.1 %** of the range
* faces with `tex_no < 64`: **19 643** (30.9 %) — faces with `tex_no ≥ 64`: **43 944** (69.1 %)
* distinct ids `< 64`: **64** (all of 0..63 used) — ids `≥ 64`: **371** (85.3 % of distinct ids)

Histogram (textured faces):

| tex_no | faces | | tex_no | faces |
|---|---|---|---|---|
| 0–15 | 777 | | 128–191 | 6 816 |
| 16–31 | 1 825 | | 192–255 | 11 352 |
| 32–47 | 6 500 | | 256–383 | 3 868 |
| 48–63 | 10 541 | | 384–511 | 2 776 |
| 64–95 | 13 148 | | 512–639 | **1** |
| 96–127 | 5 983 | | 640–767 | 0 |

Top ids: 47 (5284 faces), 48 (2027), 111 (1601), 57 (1527), 51 (1309), 303 (1212), 68 (971),
67 (958), 205 (948), 70 (805).

Distinct ids per 64-block: `[64,64,64,64,63,64,51,0,0,1]` — blocks 0..5 are saturated,
blocks 7 and 8 are empty, block 9 contains exactly one used id (**578**, used by exactly one
face of `FLAKE1.MOD`).

### 2.2 Techdemo (`techdemo/out`, 410 `.MOD`)

* files parsed: **405 / 410**; **5 rejected** — `BIGMONKI.MOD`, `CROCTEST.MOD`,
  `FUNKIWRM.MOD`, `FUNKY.MOD`, `MORPH.MOD` (16/16/9/16/10 submodels). Their first submodel's
  `num_vertices` (62, 62, …) is followed by a `u32` that is not a plausible face count
  (`0x00040000` for FUNKY) and no combination of vertex-record size ∈ {8..32}, 1–2 vertex
  blocks, face size ∈ {20,84} and bbox size ∈ {68..80} reproduces `filesize − 4`. Layout of
  these 5 files: **N** (would need a disassembly of the loader or a matching sample).
* faces: **54 876** — 27 692 textured, 27 344 untextured
* distinct `tex_no`: **659**; **min 0, max 705**; coverage 659/706 = **93.3 %**
* faces `< 64`: **10 051** (36.3 %) — `≥ 64`: **17 641** (63.7 %)
* distinct ids `< 64`: **64** (all of 0..63) — `≥ 64`: **595**

Distinct ids per 64-block: `[64,64,64,64,57,64,64,63,49,59,46,1]`.

Top ids: 0 (2410), 53 (2215), 52 (1217), 92 (739), 70 (607), 38 (476), 255 (468), 117 (406).

### 2.3 Shape of the distribution (V)

Both corpora are **dense**: 75 % / 93 % of every integer in `[0, max]` is referenced, ids are
contiguous inside individual models (`CD.MOD`: 305..376, 72 consecutive; `CROCJAP.MOD`:
403..434, 32 consecutive; `OUTRO01.MOD`: 19..47), and 64-blocks are saturated. That is the
signature of a **sequentially allocated slot list**, not of a 6-bit sub-index into a table.

Also V: **17 of 97** retail models and **8 of 362** techdemo models reference **more than 64
distinct** ids in one file (worst: `TK02_TRK.MOD`, 220 distinct ids over 0..272; `TRACK4.MOD`,
191 over 0..229). A single 64-crop page cannot texture those models, whatever the indexing
rule is.

---

## 3. Q2 — does it index the rect table? (verdict + evidence)

### 3.1 The retail page has 64 rects, provably

`slus/out/TPAGE213.BIN` (131 865 bytes), parsed by
`research/model/tpage.py`:

| offset | bytes | value | field |
|---|---|---|---|
| 0 | 4 | 131857 | `size − 8` (V: `0x20311`, file is 131865) |
| 4 | 2 | 5 | type |
| 6 | 1 | 3 | num_extra |
| 7 | 6 | `f8f8 f8f8 f8f8` | extra[3] |
| **13** | 2 | **0x0040 = 64** | **num_rects** |
| 15 | 2 | 1 | num_pages |
| 17 | 2 | 0 | unknown |
| 19 | 2 | 0 | num_anims |
| 21 | 768 | 64 × 12 | rect table |
| 789 | 131072 | — | texture page |
| 131861 | 4 | 2465564 | checksum = sum of bytes 0..131860 (V) |

The rect stride and count are pinned three ways (V):
(i) the `num_rects` field is 64;
(ii) `21 + 64·12 + 0x20000 + 4 = 131865`, exactly the file size — any other `n` or stride
breaks it (64 rects of 14 bytes would end at 917 and give 131993);
(iii) scanning start ∈ {20,21,22} × stride ∈ {10,12,14} and testing the UV invariants
`bl.u==tl.u, bl.v==br.v, br.u==tr.u, tl.v==tr.v` over 64 records, **only** start 21 / stride
12 satisfies 64/64 (14-byte stride gives 10/64, 10-byte 11/64, everything else 0/64).

### 3.2 The rect table is genuine and its rects are valid (V)

* all 64 rects are 32×48 px: `bl = (u0,v0)`, `v0 = bl.v` … measured as
  `w = br.u − bl.u + 1`, `h = tl.v − bl.v + 1` → every one is 32×48;
* every UV is inside the page (`u ≤ 255` pixels, `v ≤ 192` rows of the 256-row
  page), none degenerate;
* page geometry: 0x20000 bytes = **512 × 256 at 8 bpp**. Each rectangle's 256-entry
  little-endian BGR555 palette is the row its `clut_y` field names, starting at x = 0
  (the texture-page spec, added with the reader); `TPAGE213` uses rows 0 to 4. Confirmed by rendering: rect 0
  (u 192..223, v 0..47) is a coherent ice/water texture; all 64 crops render as
  coherent art.
* the table contains **duplicated geometry**: only **43 distinct (u0,v0)** positions among
  64 entries (24 unique, 17 pairs, 2 triples; e.g. (96,1) is both rect 10 and 23; (96,97) is
  both rect 47 and 55). Several bands appear at v-offsets 0/1/5, 48/49/53, 96/97/101,
  144/145 — i.e. shifted copies, consistent with scroll/animation variants rather than
  “one crop per texture”.

### 3.3 Range test → the claim fails

If a face's `tex_no` indexed *this* page's rect table, the legal range would be 0..63, and
`num_rects` would have to be ≥ 579 to cover observed retail data. Observed instead: max 578
(10 pages' worth at 64/page), 371 distinct ids ≥ 64, 43 944 faces (69.1 %) out of range.
Even restricting to ids < 64 does not save it: under the literal rule the most-used retail id
**47** and id **55** would select the *same* crop (u 96..127, v 97..144), and 21 of the 64
entries alias another entry.

Techdemo: every TECHDEMO page rect table I could decode also has 64 slots, while ids reach
705. Table decodes (V): `TPAGE2A..2H` have their rect run at +17, preceded by `u16 0x0040`
at +9 (num_rects = 64) and `u16 0x0001` at +11 (num_pages = 1); the 64 records are 14 bytes
(x, y, 8 UV bytes, 2 trailing bytes) and are a clean raster of 64×48 tiles
(rect 0 = u 96..127 v 0..47, rect 1 = u 128..159 v 0..47, …). `TPAGE2K/2L` carry the same kind of 14-byte records but with the run at +14 (their
preamble differs: `num_extra = 1` at +2, no 0x40/0x01 pair at +9/+11), so those headers are
only partly decoded (**N** for the field roles). `TPAGE3/3B/5` put the run at +11 and their records are *heterogeneous*
sizes (16×4 … 112×24), so their header layout and record count are **N**.
Techdemo payload rendering: **N** — the bytes after the rect run are not plain 8 bpp at the
presumed offset (horizontal-neighbour delta ≈ 23.5 vs 3.2 for the retail page, flat across
offsets −16..+80), and no palette is present in-file, so the techdemo bit depth/CLUT source is
unestablished.

### 3.4 What the value covers, and what it plausibly indexes (I)

* Range covered: retail **0..578**, techdemo **0..705**, dense and contiguous within models.
* **I (strong):** it is a slot id in the *material set's* texture list, i.e. the concatenation
  of the rect tables of all pages that belong to the model's material set. Reasons: density
  and contiguity (§2.3); every page in both corpora declares exactly 64 rects, so 579 retail
  slots = 10 pages and 706 techdemo slots = 12 pages; retail 10 pages and techdemo 17
  non-empty tpage files are both plausible VRAM loads (≤ 15 usable PSX pages); models cross
  the 64 boundaries freely (`CROCC.MOD` = {190,191,192,193} = last two crops of one block and
  first two of the next), which is normal if ids come from an allocator, not from an artist
  packing per model.
* **N:** the divisor. 64 fits “64 rects per page in every page I can decode”, but nothing in
  the model, the rect table or the map file states the page split. To settle it: find a
  material-set load list (the per-level WAD index that names the tpage files it loads) and
  check that the ids of that level's models stay inside `pages_loaded × 64`.
* Rejected alternatives (V): a packed PSX GPU attribute word (a tpage word or CLUT id) would
  not produce long consecutive runs of ids across files, nor a 75 %/93 % dense interval; a
  plain rect index is refuted by §3.3.

### 3.5 Renders produced (samples; local, not committed)

| file | what it shows |
|---|---|
| `_page213.png` / `_page213_view.png` | full 512×256 page decoded as 8 bpp with the in-page 256-entry palette |
| `_page213_grid.png` | same page with all 64 rects outlined |
| `_sheet64.png` | contact sheet of rects 0..63, each labelled `index w×h` — every crop is coherent ice/water art, all 64×48 |
| `_rect0_A.png` | rect 0 under the verified convention (u in halfwords, v+1 for the palette row) |
| `_rect0_B.png` | same bits under the rejected “u in pixels” convention (mush) |
| `_TPAGE2K_rects.png`, `_TPAGE2L_rects.png` | techdemo rects 8..19 / 0..7 as 8 bpp greyscale — noise; see §3.3 (techdemo payload **N**) |

---

## 4. Q3 — model ↔ tpage association

**V — the model does not reference a page.** Evidence:
1. The container header is 4 bytes (`num_submodels`, `flags`) and the trailer is 4 bytes; for
   all 126 retail and all 405 parseable techdemo models `parsed_bytes == filesize − 4` and the
   trailer equals the byte sum of the file body. There is no spare field.
2. `flags` only ever takes 0x0000 or 0x0001 (76/50 retail, 262/148 techdemo) — bit 0 is
   `CROC_MODEL_COLLISION`; there is no room for a style/page field.
3. PSX faces carry no name (the 64-byte material name only exists in the PC variant), so
   `libcroc/mod.c:123` synthesises `PSXMAT%03u` from the id. No `.MOD` in retail contains the
   substring `TPAGE` (V: `grep -l` over all 126 → 0 files; `strings -n 4` → nothing at all).

**V — the root archive's texture context is unambiguous but insufficient.** The retail
`out/` directory is the extracted root archive: `manifest.json` lists 648 files, exactly one
of which is a texture page (`TPAGE213.BIN`); `CROCFILE.DIR` (at `slus/CROCFILE.DIR`, header = entry count 648,
4 + 648·24 + 4 = 15 560 bytes) lists the same 648 names with exactly one `TPAGE213.BIN`
(also 126 `.MOD`, 317 `.WAD`; every name is present in `out/`, one name `REVERB.BIN` twice). Yet the 126 root models need 0..578 ids → ~10 pages. So the pages must come
from elsewhere at runtime.

**V — the rest of the game's texture pages are inside the per-level WADs, which are opaque
here.** `out/` contains 317 `.WAD` files: `CROC.WAD`, `CROCSLID.WAD`, `EXCLUDE.WAD`,
`OPTIONS.WAD`, `SWIMCROC.WAD`, 50 `MAPnn.WAD` and 262 `MPnnn_ss.WAD` (per-level/sub-level);
317 `.WAD` in total.
The WAD container needs a side-car `.idx` CSV (`libcroc/wad.c`), and **no `.idx` ships in the
retail corpus** (V: `ls | grep -i idx` → 0 files; only the techdemo has `MAP.IDX`, which is a
binary blob, not the CSV). A signature scan of the `MP*.WAD` files for a raw tpage header
(type 5 at +4, 64 rects at +13) found nothing credible → the level content is compressed.
Therefore the level→page mapping is **N** from the shipped bytes; it would need the `.idx`
files (or an on-console trace).

**I — association is by level/style.** This repository's own data structures say so:
`libcroc/include/libcroc/mapdef.h` defines `CrocMapStyle` (24 styles: ICE, WATER, CASTLE,
DESERT, CAVE, WOOD, DUNGEON, BOSS1..9, ISLAND1..5, ICECAVE, …) as a field of `CrocMap`, and
`libcroc/wad.c` maps those to per-style material directories (`material/ice`,
`material/desert`, … `material/boss9`, `material/intro`, `material/outro`). Mechanism that
fits all the bytes: the map selects a material set; the set loads its own page files; the
model's `tex_no` is resolved inside that set's page list. The techdemo's 23 tpage slots
(`TPAGE2A..2T`, six of them zero-length placeholders, plus `TPAGE3`, `TPAGE3B`, `TPAGE5` =>
17 real pages) look like exactly such a per-set group.

**N — the load list itself.** Which pages a given level/style loads is not recoverable from
this corpus. `MAP.IDX` (techdemo) is binary; the retail WAD indexes are absent.

---

## 5. Q4 — sample mapping table and loose ends

### 5.1 Sample: retail (ids from the parser; `page = id/64`, `rect = id%64` under §3.4's hypothesis)

| model | textured faces | distinct ids | ids | id/64 (blocks) | id%64 | fits TPAGE213's 64 rects? |
|---|---|---|---|---|---|---|
| `CROCC.MOD` | 101 | 4 | 190,191,192,193 | 2,3 | 62,63,0,1 | **no** |
| `CROCROC.MOD` | 242 | 6 | 190..195 | 2,3 | 62,63,0..3 | **no** |
| `CD.MOD` | 72 | 72 | 305..376 | 4,5 | 0..63 | **no** |
| `DOLBY.MOD` | 444 | 4 | 393..396 | 6 | 9..12 | **no** |
| `STEREO.MOD` | 300 | 16 | 377..392 | 5,6 | 57..63,0..8 | **no** |
| `MONO.MOD` | 150 | 13 | 377..392 | 5,6 | 3..63 | **no** |
| `VOLUME.MOD` | 344 | 2 | 392,394 | 6 | 8,10 | **no** |
| `EXIT.MOD` | 211 | 6 | 397..402 | 6 | 13..18 | **no** |
| `CROCJAP.MOD` | 597 | 32 | 403..434 | 6 | 19..50 | **no** |
| `JIG04.MOD` | 355 | 124 | 287..422 | 4,5,6 | 0..63 | **no** |
| `FLAKE1.MOD` | 1 | 1 | 578 | 9 | 2 | **no** |
| `BSFLAKE1.MOD` | 1 | 1 | 91 | 1 | 27 | **no** |
| `OUTRO01.MOD` | 279 | 19 | 19..47 | 0 | 19..47 | range yes, page unknown |
| `TB01_DOM.MOD`, `TB02_DOM.MOD`, `TEMP.MOD` | 64 each | 64 | **0..63** | 0 | 0..63 | range yes, page unknown |
| `TK02_TRK.MOD` | 6536 | 220 | 0..272 | 0..4 | 0..63 | **no** |
| `TK18_CAM.MOD` | 5 | 1 | 0 | 0 | 0 | range yes, page unknown |

### 5.2 Sample: techdemo

| model | textured faces | distinct ids | ids | id/64 | id%64 |
|---|---|---|---|---|---|
| `FLOWER01.MOD` | 10 | 9 | 650..658 | 10 | 10..18 |
| `FLOWER02.MOD` | 10 | 9 | 659..667 | 10 | 19..27 |
| `SNOWMAN.MOD` | 27 | 11 | 655..665 | 10,11 | 15..25,1 |
| `ICICLE.MOD` | 12 | 3 | 700,702,705 | 10,11 | 60,62,41 |
| `STALGTTE.MOD` | 12 | 3 | 0,700,701 | 0,10 | 0,60,61 |
| `FRSTTREE.MOD` | 14 | 1 | 649 | 10 | 9 |
| `TRACK4.MOD` | 3067 | 191 | 0..229 | 0..3 | 0..63 |
| `DOMEA.MOD` | 96 | 73 | 0..72 | 0,1 | 0..63 |
| `BCKGRD01.MOD` | 64 | 64 | 0..63 | 0 | 0..63 |
| `TRACK0.MOD` | 5130 | 100 | 0..154 | 0..2 | 0..63 |

Note the two “all 0..63” models (`TB01_DOM`/`TB02_DOM`/`TEMP` in retail, `BCKGRD01` in
techdemo): 64 faces, one distinct id per face, ids exactly 0..63. Consistent with either
reading — they are exactly the case where the two interpretations coincide.

### 5.3 Correction to the module documentation (small, V)

`libcroc/include/libcroc/moddef.h:92` calls the field `material_id` and `mod.c:120` reads it
as a `u16`; both are correct as *width* and *presence*. What the data shows is that it is not a
material/rect index in the sense the name suggests, and that the 8 bytes at the head of a face
(`CrocVector normal`) are not reliably a normal + zero pad: the 4th `u16` is 0 for 91 358 of
97 773 retail faces but takes small values otherwise (1 ×759, 5 ×516, 10 ×508, 492 inside
`ANALOG.MOD`), and for the first face of `FLAKE1.MOD` it is 1 while `num_faces` is 1,
`BSFLAKE1.MOD` likewise, `CROCC.MOD`'s first face has 101 = `num_faces`. 149 distinct values
in total. Treating it as a pad is safe for rendering; calling it meaningless is not
established (**N** — a candidate meaning would need the loader disassembled).

---

## 6. Ledger

| # | claim | status | evidence |
|---|---|---|---|
| 1 | retail `tex_no` ∈ [0,578], 435 distinct | V | §2.1, `scan_retail.json` |
| 2 | techdemo `tex_no` ∈ [0,705], 659 distinct | V | §2.2, `scan_techdemo.json` |
| 3 | 69.1 % retail / 63.7 % techdemo faces have `tex_no ≥ 64` | V | §2.1, §2.2 |
| 4 | `TPAGE213.BIN` has exactly 64 rects of 12 bytes at offset 21 | V | num_rects field @13, file-size arithmetic, invariant scan (§3.1) |
| 5 | those 64 rects are valid, in-range, non-degenerate 32×48 crops | V | §3.2 |
| 6 | the page is 512×256 8bpp; each rect's palette is the row `clut_y` names | V | §3.2, `docs/formats/tpage.md` |
| 7 | therefore `tex_no` is **not** an index into that table | V | §3.3 |
| 8 | every decodable techdemo page also has 64 rect slots | V | §3.3 (2A..2H: `0x0040` @+9, `0x0001` @+11, 64 records @+17; 2I..2N @+14; 3/3B/5 @+11) |
| 9 | techdemo page payload/bit depth unestablished | N | §3.3 offset scan flat |
| 10 | `tex_no` is a dense sequential slot id over a multi-page list | I | density, contiguity, 64-slot pages, >64-id models (17 retail / 8 techdemo) |
| 11 | the split is `page = id/64`, `rect = id%64` | I (not proven) | 64 rects per page in every decodable page; max ids map to 10/12 pages; 17 techdemo pages exist |
| 12 | the model container carries no page/style reference | V | 4-byte header, `flags` ∈ {0,1}, 4-byte byte-sum trailer, no `TPAGE` string (§4) |
| 13 | the root archive ships exactly one page but ids need ~10 | V | `manifest.json`, `CROCFILE.DIR`, §2.1 |
| 14 | the level WADs are opaque without `.idx` (none shipped) | V(bounded) | `ls`/scan in §4; `libcroc/wad.c` index-CSV design |
| 15 | association by map style / material set | I | `CrocMapStyle` in `mapdef.h`, `CrocWadPaths` in `wad.c`, 17 techdemo pages |
| 16 | 5 techdemo `.MOD`s use an unknown layout | N | §2.2 |
| 17 | the face's 4th normal `u16` is not reliably zero | V (values), N (meaning) | §5.3 |

---

## 7. Open questions (what would settle each)

1. **Page split for `tex_no`.** Needs a material-set/level load list: the `.idx` CSVs for
   `MAPnn.WAD`/`MPnnn_ss.WAD`, or a runtime trace of which page is bound when a face is
   submitted. With one level's model set + its page list, `id/64` can be confirmed or refuted
   in one shot.
2. **What `TPAGE213.BIN` is for.** It holds ice/water art in 64 crops; if it is page *k* of the
   ice material set, then the ice models' ids should fall in `[64k, 64k+63]`. Candidate models:
   `TK01..TK24_TRK` (ids 0..291), `JIG*` (287..422).
3. **Why the retail rect table is scrambled and aliased** (43 distinct positions, 21 aliases,
   band shifts of 0/1/5) while techdemo tables are clean 64×48 rasters. Looks like frame
   variants for animated surfaces; needs a per-face UV witness.
4. **Techdemo tpage layout**: header size 11/14/17, 14-byte rects, no in-file palette; the
   bit depth / CLUT source is unknown, so techdemo crops cannot be rendered yet.
5. **The 5 unparseable techdemo models** (`FUNKY`, `FUNKIWRM`, `BIGMONKI`, `MORPH`,
   `CROCTEST`).
6. **Face flags bit 7 (0x80)** — set on 55 % of retail faces, undocumented in `moddef.h`.

---

## 8. Reproduction

```
python3 research/model/report.py        # §2 tables, writes scan_{retail,techdemo}.json
python3 research/model/tpage.py slus/out/TPAGE213.BIN
python3 research/model/modparse.py <any .MOD>
```
`modparse.py` / `tpage.py` are self-contained (struct + PIL for the PNGs); they never write to
the corpora.
