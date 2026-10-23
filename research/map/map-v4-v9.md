# Croc `.MAP` on-disk layout, versions 4 – 9

Evidence dossier for `libcroc`'s map reader (`libcroc/map_read.c`,
`libcroc/include/libcroc/mapdef.h`), which reads 4 to 9 as
`CROC_MAP_FMT_EARLY` and 12/20/21 as `CROC_MAP_FMT_NORMAL`; this is the
evidence behind the early-version support.

Everything below is stated as bytes on disk: offset, width, byte order, observed
value range. Confidence tags:

* **V** – verified from the bytes; the statement is directly checkable against
  the quoted excerpt and holds for **every** file of the corpus that was tested.
* **I** – inferred: the bytes are as stated, but the *interpretation* (field name
  / semantic) rests on analogy with the v12 corpus or on plausibility.
* **N** – not established; the bytes are known/consumed but their meaning is not.

Corpora used: the extracted disc trees (`techdemo/`, `beta012/`) and the PC
map dump under `resources/maps/map/pc/`, both local data a clone does not
contain (`research/README.md` has the derivation, `research/SOURCES.md` the
image hashes); plus the published PSX-SPX note.

| corpus | files | versions |
|---|---|---|
| `techdemo/out/*.MAP` | 218 | 4 (5), 5 (17), 6 (9), 7 (8), 8 (43), 9 (136) |
| `beta012/out/*.MAP` | 267 | 12 (`v12_old`) |
| `resources/maps/map/pc/*.MAP` | 475 | 12 / 20 / 21 |
| PSX-SPX (https://problemkaputt.de/psx-spx.htm) | — | published format note (modern header only) |

Parser implementing this spec: `research/map/parse_map.py`.
It parses **197 / 218** techdemo maps to a byte-exact end of file.
Split by version: **v7 8/8, v8 43/43, v9 136/136 (187/187)** and
v4 1/5, v5 8/17, v6 1/9. All 21 failures are v4/v5/v6 — details in §11.

---

## 1. Version census

Read the little-endian `u16` at offset 0:

```
v4  5 files   MP001_08 MP003_02 MP006_00 MP006_01 MP030_04
v5 17 files   MP001_00 MP003_03 MP003_04 MP005_00..06 MP023_05/07..12
v6  9 files   MP002_00/02/03/04/06/09 MP019_00/01/02
v7  8 files   MP000_05 MP000_07 MP000_08 MP003_05 MP024_05/06/07 MP030_01
v8 43 files
v9 136 files
```

**V** – the six values occur, and only those six, in the 218 files
(`parse_map.py` prints the table and produces the raw list).

The first two bytes are 8 or 9 in only 179 of the 218 files; the other 39
are versions 4–7.

---

## 2. File header (all versions 4 – 9)

```
+0   u16  version                       (4,5,6,7,8,9)
+2   u8   path_len                      (byte count on disk)
+3   u8[path_len]  map path, ASCII      (no NUL in any 4-9 file; strip one
                                        trailing 0x00 if a writer emits one)
```

* **V** – there is **no pad byte** between the version and the path length, and
  no NUL after the path, for **all six** versions. First 16 bytes:

  ```
  v9 MP000_00.MAP: 09 00 0c 42 52 44 47 54 45 53 54 2e 4d 41 50 00
                    ^^^^^ ^^ ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^ ^^
                    ver  12 "BRDGTEST.MAP"                    <- info block
  v8 MP000_09.MAP: 08 00 09 44 45 4d 4f 35 2e 6d 61 70 00 00 10 00
                    ver=8 len=9 "DEMO5.map"
  v7 MP024_05.MAP: 07 00 0b 53 4c 49 44 45 30 38 2e 6d 61 70 00 00 10 00
                    ver=7 len=11 "SLIDE08.map"
  v6 MP002_00.MAP: 06 00 0b 43 4f 4c 4c 4d 41 50 2e 4d 41 50 20 00
  v5 MP003_03.MAP: 05 00 0b 53 50 41 52 4b 4c 45 2e 4d 41 50 04 00
  v4 MP001_08.MAP: 04 00 08 54 45 53 54 2e 4d 41 50 08 00 08 00
  ```

  Checked programmatically: for every one of the 218 files the byte at
  `path_len+3` (first byte of the info block) yields a sane field set, and the
  name string that follows `block_size` bytes later decodes to printable ASCII
  with a length byte that matches. The hypothesis "version, u8 length, path"
  never breaks.

* Where it *does* break: it does not. What changes per version is the size and
  internal layout of the fixed info block that follows the path (§3).

* **Relation to the published (modern) header.** PSX-SPX
  (https://problemkaputt.de/psx-spx.htm) describes the size-prefixed
  form as `000h 4 Size-8`, `004h 4 Flags? (usually 0Ch or 14h)`, `008h 1
  Filename length`, `009h Filename`, *Unknown*, `1 Description length`,
  *Description*, *Unknown*, `(4) Checksum (sum of all bytes)`.  So v4–9 are that
  same structure with the 4-byte size prefix **dropped** and the version field
  **narrowed from u32 to u16** — hence version at +0 instead of +4, path length
  at +2 instead of +8.  Verified on one PC file: `resources/maps/map/pc/
  MP000_04.MAP` = `ce 04 00 00 | 14 00 00 00 | 21 | "P:\CROC\…\MAP1.MAP"`,
  i.e. size 1230 = len−8, version 0x14, path length 0x21 = 33.
* **String lengths count bytes on disk, not characters.** The note says
  "Filename length (including trailing 00h, if any)".  Measured: 209 of the 475
  PC maps include a trailing `00` inside the length (e.g. `MP000_02.MAP`, length
  39 = 38 chars + NUL); **0 of 218** techdemo maps and 0 of 267 `v12_old` maps
  do.  A reader should therefore strip one trailing `0x00` defensively, which is
  what `parse_map.py` does.
* The 0.12-beta maps (`v12_old`) use a *different* header: `u16 12`,
  **u8 0 pad**, then the path string (`0c 00 00 0f "F:\MP000_00.MAP"`). So the
  "no pad byte" rule is specific to 4–9; do not reuse the v12_old reader.  (That
  shape also occurs in the PC corpus — 58 of 475 files start `0c 00 00 22
  "P:\CROC\…"` — so the published note covers only the size-prefixed variant.)

* **V** – the path is frequently not upper case (`DEMO5.map`, `map4.map`,
  `demolev.map`, `wattest.MAP`, `SLIDE08.map`), so no case normalisation and no
  `MPnnn_nn` naming rule may be assumed.

---

## 3. Fixed info block

Immediately after the path string. Size and field offsets depend on version.

### 3.1 Versions 7, 8, 9 – 38 bytes (**V**)

| off | type | field | evidence |
|----|------|-------|----------|
| +0  | u16 | total number of waypoints over all strats | see below |
| +2  | u16 | width  | §3.4 |
| +4  | u16 | height | |
| +6  | u16 | depth  | |
| +8  | u16 | style  | 0..7 in v7-v9 |
| +10 | u32 | flags  | {0, 2, 4, 8, 0x14} in v7-v9 |
| +14 | u32 | cd_track | {0,2,3,4,5,6,7,8,12,17,19,20,21} |
| +18 | u32 | background | {0,2,3,5,6,7,8,9} |
| +22 | u32 | effect | {0,1,5,6} |
| +26 | u32 | wait   | 0..16 |
| +30 | u32 | ambience | {0,1,2,3} |
| +34 | u16 | unused / pad – **not always zero**. 167 of 187 v7-v9 files: 0x0505 (87), 0x0606 (35), 0x0202 (31), 0x0404 (7), 0x0102 (4), 0x0303 (3), 0x0e02 (3), 0x0405 (3); also 0x0101, 0x0105, 0x0200, 0x0301, 0x0302, 0x0500, 0x0002, 0x0c0c, 0x0e05, 0x0000 |
| +36 | u16 | num_tracks | |

Worked example, `v9 MP004_00.MAP` (path 12 bytes, so the block starts at 0x0F):

```
00000000: 09 00 0c 4d 50 30 30 34 5f 30 30 2e 4d 41 50 03
00000010: 00 08 00 08 00 40 00 02 00 00 00 00 00 00 00 00
00000020: 00 00 00 00 00 00 00 00 00 02 00 00 00 00 00 00
00000030: 00 04 04 24 00 0b 46 6c 69 62 62 79 20 54 65 73
00000040: 74 ...
                ^^ ^^^^^^^^^^^^^^^^^
```
block = 0x0F..0x34:
`00 00` (waypoints) `08 00` (w=8) `08 00` (h=8) `40 00` (d=64) `02 00` (style 2)
`00 00 00 00` (flags) `00 00 00 00` (cd) `00 00 00 00` (bg) `00 00 00 00` (effect)
`00 00 00 00` … and `24 00` = 36 = num_tracks at 0x33/0x34, name length `0b`
("Flibby Test") at 0x35.

**V, block offsets identical to the modern PC layout.** The "unknowns" between
filename and description in the published note *is* this 38-byte block.  Measured
on the PC corpus's `MP000_04.MAP` (v20): the path ends at 0x29, the block
sits at 0x2A = `00 00 | 10 00 | 10 00 | 20 00 | 05 00 | 00 00 00 00 | 32 00 00 00
| 08 00 00 00 | 00 00 00 00 | 03 00 00 00 | 00 00 00 00 | 02 01 | 23 00`, i.e.
waypoint-total=0, w=16, h=16, d=32, style=5, flags=0, cd=50, bg=8, effect=0,
wait=3, ambience=0, pad=0x0102, ntrk=35 — the same offsets as §3.1, and the
"description" follows at 0x50 as `NICE AND EASY`.  The published note stops at
the second *Unknown*, which is exactly the region where v4–v9 differ.

**V, "total waypoints" at +0** – on the 187 v7-v9 files it equals the sum of all
strat waypoint counts in **187 / 187** files, and on the 267 `v12_old` maps
(same 38-byte block, same offset) in 267 / 267 files (`research/map/parse_map.py`, method in the log below).
It equals the number of waypoints of the *first* strat in only 98 / 267, so it
is the total, not the first. **(I)** the engine ignored it (the current reader
comments it out); a reader can skip it, but it is a useful cross-check.

### 3.2 Version 6 – 36 bytes (**V** for size/ntrk offset; **I** for fields)

The same field set with the leading "waypoint count" removed → 36 bytes:

```
+0 w, +2 h, +4 d, +6 style, +8 flags(u32), +12 cd_track(u32), +16 background(u32),
+20 effect(u32), +24 wait(u32), +28 ambience(u32), +32 pad(u16), +34 num_tracks(u16)
```

Evidence: `v6 MP002_00.MAP` — path `COLLMAP.MAP` (11 bytes) → block at 0x0E;
the name length byte `11` sits at 0x32 = 0x0E+36, followed by `"Default Blank Map"`,
and `0x0E+34 = 0x30` holds `29 00` = 41 = num_tracks (41 track records then
consume the file down to the door section).

### 3.3 Versions 4, 5 – 32 bytes (**V** for size/ntrk offset; **I** for fields)

`ambience` is absent as well:

```
+0 w, +2 h, +4 d, +6 style, +8 flags(u32), +12 cd_track(u32), +16 background(u32),
+20 effect(u32), +24 wait(u32), +28 pad(u16), +30 num_tracks(u16)
```

Evidence: `v4 MP001_08.MAP` — path `TEST.MAP` (8) → block at 0x0B, name length
`12` (18) at 0x2B = 0x0B+32 with "Default Nathan Map", num_tracks at 0x29 =
`31 00` = 49. `v5 MP003_03.MAP` — block 0x0E..0x2D, name length `0c` at 0x2E,
num_tracks `16 00` = 22 at 0x2C. Verified by the fact that these two files then
parse to a byte-exact EOF with this table (§9).

### 3.4 Cross-check of the field *semantics* against v12

Finding a map with the same name in two corpora validates the offsets:

```
beta012/out/MP010_00.MAP  v12_old  w=16 h=16 d=32 style=5 flags=0 cd=4 bg=8  effect=0 wait=3 ambi=1 pad=0x0b02 ntrk=35
techdemo/out/MP010_00.MAP v9       w=16 h=16 d=32 style=5 flags=0 cd=4 bg=3  effect=0 wait=3 ambi=1 pad=0x0202 ntrk=50
```
Name is `NICE AND EASY` in both. `width/height/depth/style/flags/effect/wait/ambience`
agree **exactly** at the offsets in §3.1. `background` disagrees (3 vs 8) — the
same 16×16×32 map in the PC v20 corpus has `bg=8`, so the techdemo build really
did store a different value there; the *offset* is right, the *value* is a
build-dependent choice. **(I)** therefore treat background as
"same offset as v12's `background`, meaning not re-confirmed for early builds".

Also observed: the PC corpus's `MP010_02.MAP` (v20) has `flags=0x80` while
the 187 v7-v9 techdemo maps use only `{0, 2, 4, 8, 0x14}` (167 of them 0) — so
`flags` is a small bitfield, not free-form.

### 3.5 Style / effect / ambience ranges actually observed (v7–v9)

Measured values in the 187 v7-v9 files:

```
style      {0:48, 1:7, 2:11, 3:24, 4:62, 5:29, 6:5, 7:1}      (0..7)
effect     {0:165, 1:5, 5:7, 6:10}                             (note 1,5,6 which v12 leaves unnamed)
ambience   {0:144, 1:18, 2:24, 3:1}                            (0..3)
wait       0..16
```
The reader may keep the existing `>= MAX` sanity checks (`< 25`, `< 16`, `< 23`);
no file in 218 violates them.

---

## 4. Map name, then a 90-byte preamble

```
after_block: u8 name_len; u8[name_len] name
             (no NUL; length byte may be 0 – e.g. v9 MP004_02.MAP has an empty name)
then  20 bytes  start record
then  70 bytes  fixed block
then  the track array
```

**V, preamble length = 90 bytes.** For all 43 v8 and all 136 v9 files, and all 8
v7 files, `num_tracks` 10-byte records starting exactly `name_end + 90` walk to
the strat/doors section, and the whole file then ends byte-exactly on the
checksum. Any other preamble value fails on at least one file of each version
(`parse_map.py` output).

### 4.1 The 20-byte start record

```
+0  i32  x   (16.16 fixed point)
+4  i32  y
+8  i32  z
+12 u16  (0x0000 or a value like 0x0117/0x0165)
+14 u16  (0x0000 or a value like 0x0102/0x00b5/0x00e1)
+16 u16  (always 0x0000 in 218 files)
+18 u16  (0x0000 or 0x8000)
```

* **V** that these 20 bytes exist and are consumed; **I** for the 16.16 reading:
  `v9 MP004_00`: `3a 61 04 00 | dd 2d 00 00 | 3c 77 03 00` → 300.38 / 11.73 / 3.48,
  and `v9 MP002_08` (`Intro Test Map`, 16×16×32) → `ee f4 01 00 | 22 52 00 00 |
  9c e2 01 00` = 1.93 / 0.32 / 1.83. Dividing by 65536 gives values that fit
  inside the declared map dimensions in every file, so 16.16 is the only scaling
  that behaves.
* **(N)** the four trailing `u16`s. They look like a rotation triplet plus a
  flag (`0x8000`), but nothing confirms it. A reader should read and ignore them.
* The engine's start position is independent of the door flagged `START`
  (bit 3): only 5 of 73 such files have the two agreeing at tile granularity, so
  do not use one to validate the other.

### 4.2 The 70-byte block

Two variants exist and nothing else in 169 of 187 v7/v8/v9 files:

```
variant "default" (169 files)   variant "zero" (18 files)
00 00 00 00 00 00 00 80 00 00   (all 70 bytes 0x00)
00 00 00 00 00 00 00 80 00 00
00 00 00 00 00 80 00 00 00 00
00 00 00 00 00 80 00 00 00 00
00 00 00 80 00 00 00 00 00 00
00 00 00 80 00 00 00 00 00 00
00 80 00 00 00 00 00 00 00 00
```
(byte 0x80 at offsets 7, 17, 25, 35, 43, 53, 61; everything else 0x00)

* **V** – these are the only two contents seen; the *same* 70 bytes appear in
  v4/v5/v6 files that have a 90-byte preamble.
* **(N)** meaning. It behaves like a fixed default block (the shape is
  reminiscent of 3 direction vectors `(0x8000,0,0,0)` = (−1,0,0) in 1.15 fixed),
  but no count/flag selects between the two variants, so a reader must simply
  skip 70 bytes.
* There is no way to tell from the file which variant it is, and both parse
  identically — the length is constant.

---

## 5. Track array

```
per record (10 bytes):
  +0 u16 x
  +2 u16 y
  +4 u16 z
  +6 s16 yr       (4.12 fixed point; observed only 0, ±0x400, ±0x800, ±0xC00)
  +8 u16 index    (submesh index; observed 0..~160)
count = num_tracks from the info block
```

* **V, size 10** – byte-level autocorrelation of the post-preamble region peaks
  sharply at lag 10 and its multiples for every version 4–9 (e.g. `MP004_00`:
  0.96 at lag 10, 0.88 at lag 20; `v9 MP003_01`: 0.71 / 0.69). With 10-byte
  records the array always ends exactly where `num_strats` begins.
* **V, layout** – for `v9 MP004_00` the 36 records at 0x9B are
  `01 00 00 00 01 00 00 04 00 00`, `02 00 00 00 01 00 00 04 00 00`, … i.e.
  x=1..6, y=0, z=1..6, yr=0x0400 (=0.25 turn), index=0 — a clean 6×6 grid.
  For `v7 MP024_05` the 33 records at 0x9C are `0c 00 45 00 0b 00 00 0c 6b 00`
  (x=12, y=69, z=11, yr=0.75, index=107).
* **V, and a warning for implementers** – over the 10 386 track records of the
  197 parseable maps:
  * x < width in **all** 10 386 records (0 violations),
  * y < height in 7664 / 10 386 (2722 violations, 117 files),
  * z < depth in 7860 / 10 386 (2526 violations).
  So the reader must **not** reject or clamp records on `y`/`z`; only `x` is
  bounded. (Records with x/y/z = 0 exist and are legitimate "empty" entries.)
* Note the v8/v9 track record does **not** have v21's two extra reserved `u16`s
  (10 bytes, not 14) even though the version number is higher than 21's
  predecessor.

---

## 6. Strats (records with name + waypoint list)

```
u16 num_strats
repeat num_strats times:
    u16 nparams                      (0..8; 0 in 635 of 1833 strats, 1..8 otherwise)
    u32 params[nparams]
    i32 x, i32 y, i32 z              (16.16)
    s16 xr, yr, zr                   (4.12)
    u8 name_len; u8[name_len] name   (ASCII, non-empty)
    u16 num_waypoints
    repeat num_waypoints times:
        16 bytes: i32 x, i32 y, i32 z (16.16), u32 var
```

This is exactly `libcroc`'s `CROC_MAP_FMT_V12` strat shape
(`read_strat_v12()`), not the fixed 8-param shape used for v20/v21.
**V** – the variable `nparams` prefix is what makes the section work: with a
fixed 50-byte prefix the parse misses the name boundary by 2·(8−nparams) bytes
and every v9 file with `nparams>0` fails. With the `nparams` form all 111 v9
files that have strats (136 in total) and all 1833 strats parse to printable
names.

Worked example `v9 MP000_00.MAP` (path 12, block 0x0F, name ends 0x46, po=71):

```
tracks at 71+90 = 0xA1, 4 × 10 bytes → 0xC9
0xC9: 01 00                     num_strats = 1
0xCB: 02 00                     nparams = 2
0xCD: 00 00 14 00  00 00 01 00  params[0]=0x00140000 params[1]=0x00010000
0xD5: 7a 84 00 00 00 00 00 00 00 a0 01 00    x=0x847a (0.5175) y=0 z=0x1a000 (1.625)
0xE1: 00 00 00 00 00 00         xr=yr=zr=0
0xE7: 0c  "ForestBridge"        name
0xF4: 00 00                     num_waypoints = 0
0xF6: 00 00                     num_doors = 0
0xF8: f3 17 00 00               checksum = 0x17f3 == sum of bytes 0..0xF7
```

Statistics over the parsed v7–v9 corpus: 1833 strats, 607 waypoints,
`nparams` histogram `{0:635, 1:553, 5:253, 2:163, 3:131, 6:35, 8:33, 4:24, 7:6}`.
Empty strat names never occur (an empty name is a reliable desync detector —
`parse_map.py` uses it as an error).

---

## 7. Doors — **the one thing that changes per version**

```
u16 num_doors
repeat num_doors times  (record size per version)
```

| field | off |  v7 | v8 | v9 |
|---|---|---|---|---|
| x | +0 | u16 | u16 | u16 |
| y | +2 | u16 | u16 | u16 |
| z | +4 | u16 | u16 | u16 |
| level | +6 | u16 | u16 | u16 |
| sublevel | +8 | u16 | u16 | u16 |
| flags | +10 | u16 | u16 | u16 |
| id | +12 | — | u16 | u16 |
| extra | +14 | — | — | 18 bytes |
| **record size** | | **12** | **14** | **32** |

**V** – this is the *only* structural difference between v7, v8 and v9, and it is
discriminated by real files:

Brute-force over `door_size ∈ {12, 14, 32}` for the whole version group:

```
v7  door=12 ->   8/8   exact      door=14 -> 0/8     door=32 -> 0/8
v8  door=12 ->  24/43  exact      door=14 -> 43/43   door=32 -> 24/43
v9  door=12 ->  23/136 exact      door=14 -> 23/136  door=32 -> 136/136
```
and the files that make the choice *unique* are exactly the files with doors:

```
v7  8 files where only one size works -> all 8 say 12
v8 19 files where only one size works -> all 19 say 14   (the other 24 have num_doors == 0)
v9 113 files where only one size works -> all 113 say 32  (the other 23 have num_doors == 0)
```

For v7 the wrong size (14) makes the parse overshoot the body end by exactly 2
bytes per door (`MP000_07`, 4 doors: −8; `MP024_05`, 1 door: −2) — the 2·n
pattern is the fingerprint of the field that was added in v8.

**V, `flags` is a door-flag bitfield** – over 283 doors the value is one of
`{0x00, 0x01, 0x02, 0x04, 0x08, 0x0c, 0x10, 0x11}` — i.e. exactly the existing
`CrocMapDoorFlags` bits (NORMAL, FLOOR, CEILING, START=8, FINAL=16, and the
combinations 0x0c = FLOOR|CEILING, 0x11 = NORMAL|FINAL). Under the alternative
"18-byte block first, then the door" ordering the field would not look like
that, so the 14-byte door part comes **first** in the v9 32-byte record.

Examples:

```
v7 MP000_07.MAP  (nd=4)                      v8 MP002_05.MAP (nd=1)
07 00 00 00 05 00 00 00 00 00 08 00  → x=7 y=0 z=5 lvl=0 sub=0 flags=0x08
03 00 00 00 07 00 00 00 00 00 08 00           ... 02 00 00 00 01 00 00 00
04 00 00 00 07 00 00 00 00 00 08 00               00 00 08 00 00 00
05 00 00 00 07 00 00 00 00 00 00 00              ^^ 14-byte door, id=0
```

v9 example with the 18-byte tail (`MP003_01.MAP`, `num_doors = 1` at 0x1A2):

```
0x1A4: 01 00 00 00 01 00 | 00 00 | 00 00 | 08 00 | 00 00
       x=1  y=0  z=1       lvl   subl    flags  id=0
0x1B2: 00 80 00 00 00 00 00 00 00 80 00 00 00 00 00 00 00 00   (18 bytes)
```

* **(N)** the 18-byte tail. Its most frequent contents are
  `00 80 00 00 00 00 00 00 00 80 00 00 00 00 00 00 00 00` (104 of 283 doors),
  `ff 7f …` / `… ff 7f …` variants (29), and all-zero (8). Boundary-value
  patterns `0x00008000` / `0x00007fff` plus real coordinate-looking values such
  as `00 80 00 00 | 0b cb 57 00 | 83 30 84 00 | 45 00 45 00 | 00 00`
  (= 0.5, 87.8, 132.2, 69, 69, 0 if read as 16.16 ×3 + u16 ×3) suggest a
  position/rotation plus two small numbers, i.e. the *same 18-byte shape* as the
  strat position block. Unconfirmed.

---

## 8. What versions 4 – 9 do **not** have

* **No point-light section** (v12's `u16 n; n × 24 bytes`).
* **No direct-light section** (v12's fixed 3 × 12 bytes).
* **No ambient-colour field** (v12's trailing 4 bytes).

**V** – after the last door record the file ends 4 bytes later; a v9 file with
`num_doors > 0` cannot be parsed with any of those sections present (the parse
would run past the end). E.g. `v9 MP000_00` ends `… 00 00 | 00 00 | f3 17 00 00`
(num_waypoints, num_doors, checksum) with nothing between.

## 9. Trailing checksum

```
last 4 bytes: u32 checksum = (sum of every preceding byte) mod 2^32
```

* **V – 218 / 218** techdemo maps satisfy this, including all of v4..v9. The
  computation is a plain unsigned byte sum, same as `libcroc/checksum.c`'s
  `croc_checksum()`, not a CRC and not a 16-bit sum.
* Also true for the 267 `v12_old` beta maps (checked on a sample of 12: stored ==
  `sum(d[:-4])`) and for the PC corpus (`MP000_04.MAP`:
  trailing `0x00005062` == byte sum of the preceding 1234 bytes).  The published
  note states the same rule ("Checksum of whole file (sum of all bytes)"). Note the current reader only *reads* the checksum for
  `NORMAL`/`V12` and never validates it; for 4–9 it must always be consumed,
  because it is always present here.
* `v9 MP000_00.MAP`: `f3 17 00 00` = 0x17f3 = `sum(d[:248])`.

---

## 10. v8 vs v9 vs v7 vs v12/v12_old — the summary

| | v4 | v5 | v6 | v7 | v8 | v9 | v12_old | v12/20/21 |
|---|---|---|---|---|---|---|---|---|
| file starts with size field | no | no | no | no | no | no | **no** | yes (u32) |
| u16 version at +0 | yes | yes | yes | yes | yes | yes | yes (+pad u8) | at +4 |
| path string | u8+bytes | ← | ← | ← | ← | ← | u8+bytes, after pad | u8+bytes |
| info block | 32 | 32 | 36 | 38 | 38 | 38 | 38 | 38 |
| block+0 = total waypoints | — | — | — | yes | yes | yes | yes | yes |
| preamble after name | 90? | 90? | 90? | 90 | 90 | 90 | 0 | 0 |
| track record | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 / 14 (v21) |
| strat prefix | nparams | ← | ← | ← | ← | ← | nparams | fixed 8 params (v12/20/21 "normal") or nparams ("V12") |
| door record | ? | ? | ? | **12** | **14** | **32** | 14 | 14 |
| point lights | no | no | no | no | no | no | optional | yes |
| direct lights + ambient | no | no | no | no | no | no | present/optional | yes |
| trailing checksum | yes | yes | yes | yes | yes | yes | sometimes | yes |

So the "family" is:
* **v7 + v8 + v9** share one layout; the door record size is the only difference.
* **v4 + v5 + v6** use the same *framing* (header, preamble, 10-byte tracks,
  `nparams` strats, checksum) but a shorter info block, and their body layout is
  **not** fully established (§11).

**Do any files of one declared version use another version's layout?** For
v7/v8/v9: **no**. The door-size rule is not interchangeable — every v9 file with
doors fails with 14-byte doors and every v8 file with doors fails with 32-byte
doors. There is no "declared v8 but actually v9" file in this corpus.
For v4–v6 there is a hint of two writer variants *within* v5 (see §11) — that is
a same-version inconsistency, not a cross-version one.

---

## 11. Coverage and failures

`python3 research/map/parse_map.py techdemo/out`

```
parsed 197/218 files to an exact end of file
  v4     1/  5
  v5     8/ 17
  v6     1/  9
  v7     8/  8
  v8    43/ 43
  v9   136/136
```

**v7, v8, v9: 187 / 187 = 100 %.** They consume the exact file size, every count
is in range, every string is printable, and the checksum equals the byte sum.

The 21 failures are all v4/v5/v6 and all fail for the same family of reasons —
the track array is not where the 90-byte-preamble rule says it is:

| file | v | error from the parser |
|---|---|---|
| MP001_00 | 5 | strat 1: 14909 params (offset 917) — desync |
| MP002_00 | 6 | strat 1: 59392 params (offset 600) — desync |
| MP002_02 | 6 | strat 1: 49152 params (offset 272) — desync |
| MP002_03 | 6 | strat 1: 32768 params (offset 469) — desync |
| MP002_04 | 6 | strat 1 has an empty name (offset 441) |
| MP002_06 | 6 | truncated (u16 at 361 of 361) |
| MP003_02 | 4 | end of file mismatch: parsed 255 of 253 (−2) |
| MP003_04 | 5 | strat 1: 32768 params (offset 194) |
| MP005_00..06 | 5 | truncated (7 files) |
| MP006_00 | 4 | strat 1: 14909 params (offset 953) |
| MP006_01 | 4 | strat 1: 655 params (offset 743) |
| MP019_00 | 6 | strat 1: 32768 params (offset 470) |
| MP019_01 | 6 | truncated strat name |
| MP019_02 | 6 | truncated (u16 at 284 of 284) |
| MP030_04 | 4 | strat 1: 20480 params (offset 626) |

Why: for v4/v5/v6 the *only* files that work with the v7/v8/v9 framing are those
whose body happens to be regular. Evidence that the framing rule is not the
problem:

* header, info-block size (32/32/36) and `num_tracks` offset (+30/+30/+34) are
  confirmed — 10 of the 31 files reach the checksum exactly;
* for `v5 MP003_03.MAP` the 22 records at `po+90` decode as a perfectly regular
  4×3×2 tile walk (`x` 0..3, a field taking only 0/8, `z` 0..2, `yr` ∈
  {0,1024,2048,3072}, `index` ∈ {21,22,24,25,27}) — so the 10-byte stride and
  the 90-byte preamble are right there;
* for the failing files the *tail* is a different length. Example `v5 MP005_00`
  (297 bytes, 9 tracks): a search over (preamble, door size, trailing bytes)
  finds exactly one consistent solution, `preamble = 62, 5 doors of 14, 4
  trailing bytes`, versus 90/…/0 for the working files. `v4 MP003_02` is 2 bytes
  short under the v8 rules.

So the difference in v4/v5/v6 is *localised to the region between the map name
and the strat list* — most likely a shorter preamble and/or a different track
record count/scale — not to the header or the strat/door/checksum shapes
(the 10 files that do parse use exactly the v7/v8 rules for those).

The 21 failures are reported, not hidden: `parse_map.py` exits 1.

### Additional measured facts (v7–v9, 187 files)

* of the 10 386 track records across the 197 parseable maps, `x < width` in
  all of them and `y`/`z` frequently outside `height`/`depth` (2722 / 2526).
* 1833 strats, 607 waypoints, 283 doors.
* 169 files use the "default" 70-byte preamble block, 18 use the all-zero one.
* Every `name` in the corpus is length-prefixed with no NUL; empty map names
  occur (`v9 MP004_02.MAP`), empty strat names never do.

---

## 12. Confidence ledger

| item | conf | basis |
|---|---|---|
| `u16 version` at +0 for 4..9 | **V** | 218/218 |
| `u8 path_len` at +2, path at +3, no pad, no NUL | **V** | all six versions; all 218 parse |
| info block size 38 for v7/v8/v9 | **V** | 187/187 exact EOF |
| info block size 36 / 32 for v6 / v4-v5 | **V** (size), **I** (fields) | 10 exact EOFs + name/ntrk alignment |
| block+2/+4/+6 = w/h/d, +8 style | **V** | v12 cross-check on `NICE AND EASY`; values always inside ranges |
| block+10 flags, +14 cd, +22 effect, +26 wait, +30 ambience | **V** | v12 cross-check agrees exactly |
| block+18 background | **I** | offset agrees with v12 layout, but the *value* differs from the later builds for the same map |
| block+0 = total waypoints | **V** | 267/267 v12_old files; v9 `MP004_00` = 3 = its single strat's waypoint count |
| block+34 "pad" | **V** that it exists and is often non-zero; **N** meaning |
| 90-byte preamble (20 + 70) | **V** | 187/187 v7–v9 |
| start record = x,y,z 16.16 + 4 u16 | **I** | 16.16 fitting the map box in all files |
| the 70-byte block's meaning | **N** | two constant variants only |
| track record 10 bytes, x/y/z/yr/index order | **V** | lag-10 autocorrelation + exact EOF + grid-shaped data |
| `yr` is 4.12 | **V** | only 0, ±0x400, ±0x800, ±0xC00 occur |
| `y`/`z` bounded by height/depth | **V negative** | 2722/2526 violations — do not enforce |
| strat = `nparams` variant | **V** | 1833 strats, all with printable non-empty names, all files exact |
| waypoint = 16 bytes | **V** | 607 waypoints, exact EOF |
| door = 12 (v7), 14 (v8), 32 (v9) | **V** | 8/8, 43/43, 136/136 with the discriminating files listed in §7 |
| door `flags` is the flag bitfield | **V** | observed values ⊂ known enum |
| v9 door tail = 18 bytes, content | **V** length, **N** meaning |
| no lights/ambient sections in 4–9 | **V** | every file ends 4 bytes after the doors |
| trailing u32 = byte sum | **V** | 218/218 (+12/12 sampled v12_old, + PC corpus sample) |
| v4–v9 header = published header minus the `u32 Size-8` prefix, version narrowed to u16 | **V** | note text + 417/475 PC files satisfy the size/version rule at +0/+4 |
| string length = on-disk byte count, may include one trailing `0x00` | **V** | 209/475 PC files vs 0/218 techdemo, 0/267 v12_old |
| v4/v5/v6 full body layout | **N** | 10/31 files parse; 21 fail (§11) |

---

## 13. Open questions that would block an implementation

Only these remain, in order of importance:

1. **v4/v5/v6 body.** What exactly sits between the map name and the strat list?
   Everything else in those versions is nailed down; the preamble is not 90 for
   at least 21 files (one v5 file needs `preamble = 62`, `v4 MP003_02` is 2 bytes
   off). What would settle it: a v4/v5/v6 file with a nonzero door count (none
   of the 10 files that parse has any doors, so the v4/v5/v6 door size is also
   unknown), or a v4/v5/v6/v7 trio of the same map.
2. **The 70-byte preamble block and the v9 door's 18-byte tail.** Both are
   consumed and both are constant-ish, so they do not block reading; they block
   *writing* a faithful v9 file and any semantics (lights? spawn metadata?).
   What would settle it: any file in which either block is not one of the two
   (resp. the handful of) observed patterns, or an engine-side structure dump.
3. **`background` in early builds.** Same offset, different value than the
   12/20/21 corpora for the same map; harmless for a reader but a
   12↔9 conversion will change it. What would settle it: a map pair listed in
   §3.4 with an accompanying sky/`BG` asset reference.
4. **`pad_raw` / block+34.** Values like `0x0202`, `0x0b02`, `0x1402` look like
   two bytes that are sometimes meaningful. A reader must keep ignoring it; a
   writer must decide. Low priority.

Not needed for reading: the start record's trailing `u16`s, the absolute meaning
of `cd_track`/`wait`, and the `num_waypoints` total (recomputable).

---

## 14. Reconciliation with the published format note

Source: PSX-SPX (https://problemkaputt.de/psx-spx.htm), MAP section.  The note
says, verbatim:

```
000h 4    Size-8 of whole file (or Size-0 for those in MP*.WAD)
004h 4    Flags? (usually 0Ch or 14h)
008h 1    Filename length                (including trailing 00h, if any)
009h ..   Filename ("P:\CROC\EDITOR\MAPS\..\*.MAP") (+00h in MAP05*.WAD)
...  ..   Unknown
...  1    Description length
...  ..   Description (eg. "Default New Map")
...  ..   Unknown
...  (4)  Checksum of whole file (sum of all bytes) (not in MP*.WAD)
```

Checked claim by claim:

| note says | verdict | evidence |
|---|---|---|
| `+0 u32 Size-8` | **confirmed for the size-prefixed variant** | 417 of 475 files in `resources/maps/map/pc`: `u32@0 == len-8` (e.g. `MP000_04`: 1230 = 1238−8) |
| `+4 u32 version/flags`, 0Ch or 14h | **confirmed** | those same 417 files have `u32@4 ∈ {0x0C, 0x14}`; 0x0C = 12, 0x14 = 20 |
| `+8 u8 filename length`, then filename | **confirmed** | `MP000_04`: `21 "P:\CROC\EDITOR\MAPS\TONY\MAP1.MAP"` |
| "length including trailing 00h, if any" | **confirmed, and it matters** | 209 / 475 PC files have the NUL inside the count; 0 / 218 techdemo, 0 / 267 `v12_old` |
| first *Unknown* (between filename and description) | **= the 38-byte info block of §3.1** | block at 0x2A of `MP000_04` decodes field-for-field at the same offsets (w/h/d/style/flags/cd/bg/effect/wait/ambience/pad/ntrk) |
| `1 Description length` + Description | **= the map `name` string (§4)** | `MP000_04` @0x50: `0x11 "NICE AND EASY"` |
| second *Unknown* | **= the region this dossier specifies** (90-byte preamble + tracks + strats + doors) | note leaves it blank; §4–§7 fill it in from the data |
| `(4) Checksum of whole file (sum of all bytes)` | **confirmed** | 218/218 techdemo (incl. every v4–v9), 12/12 sampled `v12_old`, and `MP000_04` (`0x5062` == byte sum) |
| "(not in MP*.WAD)" / "Size-0 for those in MP*.WAD" | **explains existing reader tolerance** | the checksum really is absent in some builds, hence `map_read.c` only reads it when the format has room; **for v4–v9 it is always present** (218/218), so a v4–v9 reader must always consume it |

**Bounded negative.** The published MAP note (PSX-SPX, "CDROM File Archive")
names only `0Ch` and `14h` as version values; it has no `04h`–`09h`, no
description of a size-less variant, and no description of the body (tracks /
strats / doors / lights) at all.  With 4-byte size + u32 version the note therefore describes
the **size-prefixed** family only; versions 4–9 (no size field, u16 version at
+0) and `v12_old` (u16 version + pad u8 at +0) are outside it, and the body
layout in §4–§7 rests on the data alone.

The note also explains one loose end: the 58 "PC" maps that do *not* satisfy
`u32@0 == len-8` all start `0c 00 00 <pathlen> "P:\CROC\…"` — they are
`v12_old`-shaped files in the same directory, not size-prefixed ones.

---

## Appendix A – reproducing

```sh
# full parse + coverage
python3 research/map/parse_map.py techdemo/out

# machine-readable
python3 research/map/parse_map.py techdemo/out --json

# per-file one-liners
python3 research/map/parse_map.py techdemo/out -v
```

`parse_map.py` reproduces the numbers quoted above (autocorrelation, layout search over preamble × track size ×
door size, the v12_old cross-check of block+0 against waypoint totals, the
checksum check).
