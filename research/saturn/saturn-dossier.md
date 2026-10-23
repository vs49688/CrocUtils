# Sega Saturn Croc 1 — archive, container, map and `.BIN` specifications

Evidence dossier for the Saturn bundle extracted from the NTSC-J image
(`saturn/`: `CROCFILE.DIR`, `CROCFILE.1`, `STRAT.DIR`, 548 files in `out/`).

Every claim is tagged:

* **V** — verified from the bytes on disk, with the file and offset given.
* **I** — inferred; the reasoning is stated.
* **N** — not established; what would settle it is stated.

Machine-readable re-verification: `python3 research/saturn/verify_all.py`
writes `$WORK/saturn/verify_all.txt` (`research/work/saturn/` by default) and
reproduces every number quoted below.
Nothing outside this repository was read and the game was never run. The
dossiers and scripts are tracked in `research/saturn/`; the extracted data they
read is the tree `research-saturnj` produces (`research/SOURCES.md`).

---

## 0. Headline results (the two that change the design)

1. **`MP010_00.WAD` is not a map container at all.** The Saturn level
   containers (`MP###_##.WAD`, 310 of them) are the *data-area* container —
   the same family as PSX `CROC.WAD`/`MP###_##.WAD`:
   `u32 size−8`, `u32 size−8`, then a **directory-less** blob area. The map
   containers are a *different* file name family, `MPLOAD##.WAD` (45 of them),
   and those **are** the PSX `MAP##.WAD` structure with one extra leading
   `u32` — **little-endian, not a big-endian variant** (§2). So a `map unwad`
   driven load path exists today for Saturn maps and nothing exists for the
   level payloads.
2. **The Saturn map format is byte-identical to the PSX map format.** All 262
   Saturn map records (252 inside `MPLOAD##.WAD` + 10 standalone `*.MAP`) parse
   with the *unmodified* `croc_map_read()` and land exactly on the last byte;
   192 of the 244 path-matched maps are byte-identical to their PSX
   counterpart. There is **no Saturn version marker**: the version field only
   ever holds 12 or 20 (§3). The endianness change lives in the Saturn-native
   *payload* formats (SCRN/BANK/FONT), not in the map (§4).

---

## 1. Archive layer — `CROCFILE.DIR`, `STRAT.DIR`, `CROCFILE.1`

### 1.1 `CROCFILE.DIR` (13 136 bytes, 547 entries of 24 bytes + 4-byte trailer)

```
0x00  u32 be  entry count                     **V** 00 00 02 23 = 547
0x04  entry[count], 24 bytes each
        +0x00 char name[12]  (upper case, 8.3, zero padded, no NUL terminator
                              when the name is exactly 12 chars)
        +0x0C u32 be  (size & 0x00FFFFFF) | (restart << 24)
        +0x10 u32 be  byte offset into CROCFILE.1
        +0x14 u32 be  usage
0x334C u32    trailer
```

**V** — entry 0 at `0x04`: `41 52 47 4F 4C 4F 47 4F 2E 42 49 4E` = `ARGOLOGO.BIN`,
size `0x10` = `00 00 E7 30` = 59184, offset `0x14` = 0, usage `0x18` = 0.
Entry 1 starts at `0x1C` = `42 53 4B 59 31 2E 42 49 4E 00 00 00` = `BSKY1.BIN`,
size `00 01 DE 90` = 122512, offset `00 00 E7 30` = 59184.

**V** — this is exactly what `libcroc/dir.c` already reads
(`croc_dir_read_entry()`: `name` at +0, `sr` at +12, `offset` at +16, `usage`
at +20; `CROC_DIRENTRY_SIZE` 24, `CROC_DIRENTRY_NAME_SIZE` 12 in
`libcroc/include/libcroc/dirdef.h:23,24`). The header is a **count**, not a byte
size, so `croc_dir_classify()` selects the new-style layout, `big = 1`.
`croctool crocfile dump CROCFILE.DIR` therefore already reproduces the table:
its output (`out/manifest.json`, written by the extract step) agrees with
`saturn.py dir` field for field.

**V** — all 547 entries: `restart == 0` and `usage == 0`. The table is fully
contiguous from offset 0 (`entry[i].offset + entry[i].size == entry[i+1].offset`
for all i), `Σ sizes = 187 773 173` = exact size of `CROCFILE.1`. No padding, no
sector alignment, no `restart`-driven multi-part files in this release.

**V — the trailer is *not* the plain byte sum, and `croc_dir_write()`
disagrees with the disc.** The stored 4 bytes at `0x334C` are `78 63 00 0B`.
The byte sum over `[0, 0x334C)` is `0x000B7863`. The stored value equals that
sum **with its two 16-bit halves exchanged**:

```
stored(be32) = 0x7863000B = ((sum >> 16) | (sum << 16)) & 0xFFFFFFFF
sum          = 0x000B7863
```

Same for `STRAT.DIR`: stored `A0 C2 00 19`, byte sum `0x0019A0C2`. Equivalently
the writer emitted `put_be16(sum)` then `put_be16(sum >> 16)`. **V** for these
two files (2/2, and the two sums differ — `0x000B7863` and `0x0019A0C2` — so it
is a genuine swap and not a coincidence of a zero high half). **I** for the
general rule: both sums are `< 0x10000`, so the "add carries from the high half
back into the low half" case is untested.
`libcroc/dir.c:croc_dir_write()` writes the plain big-endian sum, so a
`crocfile build` of a Saturn DIR differs from the disc in exactly these 4 bytes
and in nothing else. Nothing in the reader validates the trailer, so this is
cosmetic until something round-trips byte-exactly.

### 1.2 `STRAT.DIR` (43 400 bytes, 1808 entries)

Same 4-byte big-endian count + 24-byte entries + 4-byte half-swapped trailer.
**V** — count `00 00 07 10` = 1808 at `0x00`; entry 0 `1WAYDOOR.BIN` at `0x04`,
size `00 00 03 37` = 823 at `0x10`.

**V** — for all 1808 entries `offset == 0` and `usage == 0`: `STRAT.DIR` is a
*name + size* list only, with no data location. It is not a parallel index to
`CROCFILE.1`; only **1** name appears in both directories. It looks like the
list of object names (`*.MOD`, `*.ACF`, `*.BIN`) that the level WAD data areas
refer to by name (§2.2), which is exactly what the psx-spx doc claims for
`STRAT.DIR`.

---

## 2. The three container families

The Saturn bundle mixes three containers. Confusing two of them is, I believe,
the source of the "`MP010_00.WAD` is a map container" premise in the brief.

| family | examples | count | map container? |
|---|---|---|---|
| A. map container | `MPLOAD10.WAD` … `MPLOAD54.WAD` | 45 | **yes** |
| B. data-area container | `MP###_##.WAD` (310), `CROC.WAD`, `TEXT##.WAD` (24), `EXCLUDE1..3.WAD`, `OPTIONS.WAD`, `SWIMCROC.WAD`, `CREDITS.WAD`, `CROCSLID.WAD`, `SNDRST.WAD`, `ZDUMMY.WAD` | 389 | no |
| C. standalone map file | `MP090_00.MAP`, `MP091_00.MAP`, `MP092_00.MAP`, `MP093_00.MAP`, `MP094_00.MAP`, `MP100_01.MAP` … `MP100_05.MAP` | 10 | 1 map each |

### 2.1 A + C. Map containers are the PSX format plus 4 bytes, in **little-endian**

```
Saturn MPLOAD##.WAD                     PSX MAP##.WAD
0x00 u32 le payload size N              0x00 u32 le payload size N
0x04 u32 le payload size N      <-- extra
0x08 record[N bytes]                    0x04 record[N bytes]
       record = u32 le size S
                u8   data[S]
                u32 le checksum = byte sum of the 4 size bytes + data
   (end of records == end of file)            then u32 le file checksum
                                              = byte sum of everything before it
```

**V** — `MPLOAD10.WAD` (38 782 bytes): `0x00` = `76 97 00 00` = 38 774,
`0x04` = `76 97 00 00` = 38 774, `8 + 38 774 = 38 782` = file size exactly, so
there is **no** trailing file checksum. Record 0 at `0x08`: size `02 09 00 00` =
2306, body `0x0C…0x90E`, checksum at `0x90E` = `F6 C8 00 00`… i.e. `0x0000C8F6`,
and `byte sum(size bytes) + byte sum(body) = 0x0000C8F6` ✓. All 297 records in
all 45 files verify (0 failures).

**V** — PSX `MAP10.WAD` (14 028 bytes): `0x00` = `C4 36 00 00` = 14 020, records
start at `0x04`, 7 records, the last record ends at `0x36C8` (its own checksum
`94 75 00 00` sits at `0x36C4`), then the 4-byte file checksum `DF 08 05 00`
= 329 951 = byte sum of `[0, 0x36C8)` ✓. All 252 records in all
50 files and all 50 trailing checksums verify.

**V** — so the difference is exactly: Saturn keeps a duplicated payload dword
and drops the trailing whole-file checksum; every field is **little-endian**,
the per-record size/checksum rule is unchanged, and the record payloads are the
same map format (§3).

**V** — `croctool/map_unwad.c` already handles this: it sees the `MPLOAD%02u`
name, skips 4 bytes, reads the payload size and walks the records. Running it on
`MPLOAD10.WAD` yields 7 map files whose checksums it validates without
complaint; the eighth record is skipped (`$WORK/saturn/unwad_test/M1000.MAP …
M1006.MAP`).

**N (known gap, not a blocker)** — record 7 of every `MPLOAD##.WAD` is *not a
map*: a 25 380-byte blob that begins with the ASCII string `ActualTorch3`
(`MPLOAD10.WAD @0x3452`). `map unwad` skips it. What consumes it is
unestablished.

### 2.2 C. Standalone `*.MAP` — a whole one-map container, still little-endian

```
0x00 u32 le total size  (== filesize − 8)
0x04 u8     map body    (total bytes; begins with the u16 version)
...  u32 le checksum = byte sum of [0, filesize−4)
```

**V** — `MP090_00.MAP` (908 bytes): `0x00` = `84 03 00 00` = 900 = 908 − 8;
`0x04` = `14 00` = version 20; `0x06` = `00 00` pad; `0x08` = `2D` = 45 = path
length; `0x09` = `P:\CROC\EDITOR\MAPS\GAME\FRONTEND\TITLE2.MAP\0…`; last 4 bytes
`9C 4F 00 00` = 20 380 = byte sum of the preceding 904 bytes ✓. All 10 files
satisfy both relations.

**V — the body is byte-identical to the PSX copy.** For all **10/10** standalone
files, the 900/2 092/1 072/1 330/2 144/1 112/1 794/1 240/1 036/1 214-byte body
occurs verbatim inside the same-named PSX data-area WAD at `0x0C`
(`MP090_00.MAP[4:-4] == MP090_00.WAD[0x0C:0x0C+900]`, and so on for all ten,
found by `find()` over all 317 PSX `*.WAD`). That is the cleanest single proof
that the map payload itself did not change endianness or layout.

**I** — this is the PSX "map inside a data-area WAD" blob (`u32 size` + body)
with the 4-byte size field *not* counted, i.e. `total = body size`, and a
container checksum appended. Compare PSX `MP090_00.WAD @0x08`:
`88 03 00 00 | 14 00 00 00 | 2D 50 3A…` → the same map with `0x388` = 904 =
4 + 900. The Saturn file is 4 bytes shorter for exactly that reason.

**V (fragility, bounded)** — `croc_map_read()` reads the first `u16` and, if it
is 4–9 or 12, switches to the "early"/"old v12" formats. For a standalone Saturn
`*.MAP` that first `u16` is the low half of the container size; none of the 10
files is small enough to trip it (min total = 900), so all 10 read as
`format=normal`. A hypothetical ≤ 21-byte map file would be misdetected.

### 2.3 B. Data-area container — `MP###_##.WAD` etc. (this is what `MP010_00.WAD` is)

```
0x00 u32 le filesize − 8
0x04 u32 le filesize − 8      (see below)
0x08 ...    data area: a bare concatenation of payloads, NO directory,
            NO per-file size prefix for every payload, NO index.
```

**V** — all 389 files: `u32@0x00 == filesize − 8` (389/389) and
`u32@0x04 == u32@0x00` (389/389). Examples:
`MP010_00.WAD` (516 259) → `9B E0 07 00 | 9B E0 07 00`;
`CROC.WAD` (659 565) → `65 10 0A 00 | 65 10 0A 00`;
`TEXT00.WAD` (297 032) → `40 88 04 00 | 40 88 04 00`.

**N** — on PSX the second dword is the offset of the SPU-ADPCM area
(`MP010_00.WAD` slus: `A = 343 792 = size−8`, `B = 189 728`), and the psx-spx
doc calls it "Offset−8 to SPU-ADPCM data area". On Saturn it is *always* equal
to the first dword, i.e. it either means "audio area starts at EOF" or is simply
a duplicated size. Distinguishing the two needs the Saturn loader, which is not
in this archive.

**V** — the data area is not a record list. Walking `[u32 size][data][u32 ck]`
from `0x08` produces *verified* checksums for only the first 2 payloads of
`MP040_00` (`0x08` size 234, `0xFA` size 1003) and then stops, and it never
starts at all for `MP010_00`, `MP014_00`, `MP041_00`, `CROC.WAD`. So size
prefixes are a property of *some* payload types, not of the container.

**V** — two payload classes *are* identifiable, and both give a usable partial
map of the data area:

* **The tail is one or more SCRN blobs (§4.1), contiguous and ending exactly at
  EOF.** In `MP010_00.WAD` the SCRN blob at `0x4C103` is 130 960 bytes and the
  next at `0x6C093` is 73 744 bytes; `0x6C093 + 73 744 = 516 259` = filesize.
  Across the 389 WADs, **258** end with such a contiguous run; it contains
  **395** blobs and **all 395 are byte-identical** to a top-level `BSKY##.BIN` /
  `LAND##.BIN` / `*PUB*.BIN` (SHA-1 compare). 108 WADs contain no SCRN; 23
  contain SCRN but not at EOF.
* **`TEXT##.WAD` = `ENEMY##.BIN` followed by `STYLE##.BIN`, byte for byte.**
  **V** — `TEXT00.WAD` (297 032) = 8 + 247 922 + 49 102;
  `d[8:247930] == ENEMY0.BIN` and `d[247930:] == STYLE0.BIN`. This holds for
  **24/24** of the present `TEXT##.WAD` files (`TEXT16.WAD` and `ENEMY16.BIN` do
  not exist; levels 17–21 all carry the same 104 112-byte enemy bank, verified
  by SHA-1). The top-level `STYLE##/ENEMY##` BINs are therefore duplicates of
  WAD content, and the `CROCFILE.DIR` sizes can be used as the split manifest.

**What can be extracted today, exactly** (`carve_datwad.py MP010_00.WAD`):

```
MP010_00: filesize=516259  u32@0=0x7e09b (== size-8: True)  u32@4=0x7e09b (== u32@0: True)
  SCRN tail run: 2 blobs, first at 0x4c103
    [0] off=0x4c103  size=130960  -> == BSKY8.BIN
    [1] off=0x6c093  size=73744   -> == LAND03/LAND06/LAND25.BIN (all three are the same file)
  uncarved: 0x8..0x4c103 (311547 bytes) - no directory in the container
```

(`LAND03.BIN`, `LAND06.BIN` and `LAND25.BIN` are byte-identical — SHA-1
`1a3f429a…` — so the level merely references one of them under three names.)

**N — the main blocker.** Everything before the SCRN tail (level geometry,
object placement, bytecode) in `MP###_##.WAD` is unidentified. Sample:
`MP010_00.WAD @0x08` = `00 00 01 00 | 00 00 00 01 | 04 10 00 00 | 00 24 00 00`
then a long zero region, then from `0x10000` a stream of 16-bit values
(`FF FA FF D4 00 FC FF F6 FF 00 …`). PSX `MP010_00.WAD @0x08` is
`00 01 01 00 | 60 44 22 00 | 00 24 00 00 …`, whose `00224460` is exactly the
"reserved/garbage" word the psx-spx doc documents for in-WAD `.MOD` headers, so
the first PSX payload is a model bank and the Saturn payload is the *same bank
re-serialised without the PSX RAM-address fields*. That is consistent but not
proof. Settling it needs per-payload parsing (MOD/ANI/CVG equivalents), which is
out of scope here.

---

## 3. Map format — identical to PSX, no Saturn marker

### 3.1 What the reader is fed

* inside `MPLOAD##.WAD`: the record payload, i.e. `[u16 version][u16 pad][map…]`
  — exactly the byte stream `croc_map_read()` expects after the size prefix.
* standalone `*.MAP`: the whole file; the reader consumes the container `u32`
  as its "size" field and continues.

### 3.2 Result (unmodified `libcroc` reader, built from this tree)

**V** — `cmake --build … --target croctool` then `croctool map decompile …`:

| source | records | parsed | landed exactly on last byte | versions |
|---|---|---|---|---|
| `MPLOAD##.WAD` payloads | 297 | 252 (45 = the `ActualTorch3` blob) | 252/252 | 12 → 121, 20 → 131 |
| standalone `*.MAP` | 10 | 10 | 10/10 | 12 → 6, 20 → 4 |
| PSX `MAP##.WAD` (control) | 252 | 252 | 252/252 | 12 → 86, 20 → 166 |

"Landed exactly" is the strongest available statement about the layout: the
independent Python re-implementation in `mapparse.py` walks
version/pad → path string → 38-byte info block → name string → `start_rotation`
→ `num_tracks` × track → `num_strats` → strat records (params, xyz, rotations,
name string, waypoint count, 16-byte waypoints) → `num_doors` × 14 → lights →
ambient colour, and its cursor ends on the final byte of every one of the 262
Saturn map bodies. A single wrong element size anywhere (38 vs 36, 90-byte
preamble, 14- vs 10-byte track, 14- vs 12-byte door, an extra trailing u32)
would break that on essentially every map.

**V — where the reader fails, and on which field.** The only 45 failures are the
`ActualTorch3` blobs, and they fail on the *version* field, not on any structural
field: the payload starts `41 63 74 75 61 6C…`, so the first `u16` is `0x6341` =
25409 (not 4…9, not 12 ⇒ the "normal" branch is taken), the next `u16` is `0x6175`
= 24949, which is not 12/20/21, so `croc_map_read()` sets
`CROC_MAP_FMT_INVALID`, fails on the `if(map->_format == CROC_MAP_FMT_INVALID)`
check and returns `EINVAL` — which `croctool` prints as
"Error reading map: Invalid argument" (`map_read.c`, the version validation
right after the header read). No real map fails at any field.

Concretely, therefore, **all of these match the PSX layout byte for byte**:

* the 38-byte info block, with `width/height/depth/style/flags/cd_track/
  background/effect/wait/ambience/num_tracks` at +2/4/6/8/10/14/18/22/26/30/36;
* tracks 10 bytes for v12/v20 (14 only for v21, which does not occur here) —
  every map decodes with the 10-byte stride;
* strat records in the `CROC_MAP_FMT_NORMAL` (8 fixed params) form, with
  8-bit-length-prefixed names and `u16 num_waypoints` + 16-byte waypoints;
* doors 14 bytes (`x,y,z,level,sublevel,flags,id`);
* point lights 24 bytes, 3 direct lights 12 bytes, 4-byte ambient colour;
* **no trailing checksum inside the map body** — the cursor ends on the ambient
  colour, so the `u32` that `croc_map_read()` reads afterwards is the *record*
  checksum (`MPLOAD`) or the *container* checksum (standalone), never a map
  checksum. Evidence: `croctool map decompile … MPLOAD10_00.rec` reports `_meta.checksum = 0`
  (EOF), while `MP090_00.MAP` reports 20 380 = the container sum.
  Contrast: for the record wrapper, `sum(size field + body) == record checksum`
  holds for all 297 records, so the record really is checksummed.
* the 90-byte preamble / `CROC_MAP_FMT_EARLY` path is **never exercised**: no
  Saturn map has a version in 4…9. A raw v12 record payload does start with
  `0c 00`, and fed without its size prefix it selects `CROC_MAP_FMT_V12_OLD`
  and fails; the size-prefixed form (what `map unwad` writes) selects
  `CROC_MAP_FMT_NORMAL`. All 262 parse in the prefixed form.

### 3.3 "Saturn version marker" — bounded negative

**V** — across all 262 Saturn map bodies the version field takes only two
values, 12 (127) and 20 (135). There is no version 21, no 4…9, no unused code
point, and no byte that differs systematically from PSX. The mapping between the
same map on the two builds is:

```
(saturn, psx) = (20,20): 129   (12,12): 83   (12,20): 30   (20,12): 2
```

**I** — the 30/2 cases are a re-export artefact, not a format change:
`mapdef.h` states v12 and v20 are identical for `CROC_MAP_FMT_NORMAL`, and the
only version-dependent element (track size) switches at v21, so v12 and v20
bodies are structurally interchangeable. Nothing in `libcroc` needs to know that
a map came from Saturn.

### 3.4 Saturn vs PSX content differences (same map, path-matched; 244 pairs from the 252 in-WAD maps)

**V** — after normalising the embedded source path, **192 of 244** map bodies
are byte-identical. Field-level comparison of all 244 (via `map decompile`):

| field | differs in |
|---|---|
| `strats[].` count | 25 / 244 |
| `tracks[]` count | 20 / 244 |
| `strats[].` values | 13 / 244 |
| `doors[].` values | 10 / 244 |
| `tracks[].` values | 6 / 244 |
| `doors[]` count | 4 / 244 |
| `background` | 2 / 244 |
| `start_rotation` | 2 / 244 |
| `point_lights`, `ambience`, `flags`, `depth` | 1 / 244 each |
| `width`, `height`, `style`, `cd_track`, `effect`, `wait` | 0 / 244 |

So the Saturn build re-authored a minority of levels; the *format* is untouched.

**V** — provenance leaks through the embedded source path: 210 of the 252
in-WAD Saturn maps say `P:\CROC\EDITOR\MAPS\GAME\…` and **42** say
`P:\CROC\EDITOR\SATURN\GAME\…` (8 chars longer, hence the 2-byte path-length
differences that look like content differences until normalised). A few maps
exist only on one side, e.g. Saturn `…\BOSSSUB\SATMAP3.MAP`,
`…\BOSSMAIN\SATMAP4.MAP`, `…\ICE\BOSSMAIN\SAVMAP.MAP`, `…\ICE\BOSSSUB\satmap3.bap`
(and one map path occurs twice inside `MPLOAD17.WAD` with different content).

---

## 4. The 145 standalone `.BIN` files

All 145 classified with a self-check by `classify_bins.py`
(`$WORK/saturn/bins.csv`, one row per file with SHA-1).

| family | count | magic / header | size rule (verified) |
|---|---|---|---|
| `SCRN` | 87 | ASCII `SCRN` + 6 × `u16 be` | `size == 16 + 2·A·B + C·D` (87/87) |
| `BANK` | 55 | `u32 be count`, `u32 be field2`, big-endian 16-bit data | n/a — no size field |
| `FONT` | 2 | ASCII `256P` + `u32 be` | n/a |
| `RECORD` | 1 | `u32 le size` + payload + `u32 le checksum` | `size + 8 == filesize` |

### 4.1 `SCRN` — Saturn screen/bitmap blobs (87 top-level, 370 files contain one)

```
0x00  char magic[4] = "SCRN"                       **V** BSKY1.BIN @0x00 53 43 52 4E
0x04  u16 be A    e.g. 64, 44, 40
0x06  u16 be B    e.g. 64, 28, 30
0x08  u16 be C    number of D-byte blocks
0x0A  u16 be D    always 0x0080 = 128
0x0C  u16 be E    always 1
0x0E  u16 be F    always 0
0x10  u8     plane[2·A·B]      a 16-bit-per-cell A×B image
      u8     blocks[C·D]       C × 128-byte blocks
```

**V** — `BSKY1.BIN @0x04` = `00 40 | 00 40 | 03 7D | 00 80 | 00 01 | 00 00`
(A=64, B=64, C=893, D=128, E=1, F=0) and `16 + 2·64·64 + 893·128 = 122 512` =
filesize. `ARGOLOGO.BIN` = 44/28/443 → 59 184 ✓. `LAND00.BIN` = 64/64/1/128/1/0
→ 8 336 ✓. **87/87 files satisfy the formula.** `D` is 0x0080 in all 87, `E` is
1 and `F` is 0 in all 87.

**V — big-endian, and this is the one decisive endianness proof in the
bundle.** Under a little-endian reading `D` would be 0x8000 and the size formula
would fail for all 87 files; under big-endian `D` is exactly 128 = 8·8·2, the
size of an 8×8 16bpp VDP1 character cell, and the formula holds for all 87.

**I** — the `C·D` area is `C` character cells of 8×8 pixels at 16 bits
(128 bytes), VDP1-style. The `2·A·B` area is a 16-bit-per-cell `A×B` bitmap;
its values are RGB555-like (`0x8017` repeated in `BSKY1`, `0xEE80` in `BSKY8`,
all-zero in `LAND00`) with only 1–50 distinct values per file, which fits a
low-detail sky/land backdrop far better than a CLUT. VDP2 bitmap semantics
(bit15/bit14 use, zoom) are **N**.

**V** — `SCRN` is also the payload format *inside* WADs: 370 of the 548 extracted
files (including 258 WADs) contain the magic, and every such blob found at the
tail of a WAD is byte-identical to a top-level `*.BIN` (§2.3).

### 4.2 `BANK` — Saturn texture/pattern banks (55 top-level: `STYLE0..STYLE24`, `ENEMY0..ENEMY24` (no `ENEMY16`), `TEMP`, `FRONTEND`, `JAPFEND`, `INTRO`, `INTROJIG`, `OUTRO`)

```
0x00  u32 be  count-like value      11 … 554
0x04  u16 be, u16 be                 e.g. ENEMY0: 1, 0x57 ; STYLE8: 0, 0x99
0x08  u16 be × k                     small values, variable count
...   u16 be × n                     RGB555 palette run
...   ...                            pattern data
```

**V** — `ENEMY0.BIN @0x00` = `00 00 02 2A | 00 01 00 57 | 00 02 00 00 00 04 00 03
00 05 00 09 00 03 00 99 | 00 00 | B5 AD B1 8C A9 4A A1 08 9C E7 94 A5 90 84
88 42 84 21 80 00 | C2 10 …`. The `B5AD → 8000` run is monotone as big-endian
u16 and *not* monotone as little-endian, so the 16-bit data is **big-endian** —
**V**. `0xB5AD` = 1011 0101 1010 1101 with bit15 set, i.e. an RGB555 ramp, which
matches the palette role. `STYLE10.BIN @0x00` = `00 00 00 27` = 39 big-endian
(0x27000000 little-endian), so the header is big-endian too — **V**.

**V** — structure: 23+ of these files show a fixed repeating unit
(autocorrelation of the byte stream: `STYLE8` 32-byte period with 49 % byte
agreement at lag 32, `TEMP`/`FRONTEND` 128-byte period, `ENEMY0` 16-byte). That
is consistent with fixed-size pattern records, but the record layout is **N**
(the header's meaning, the palette length and the table that follows are not
established).

**V** — the top-level `STYLE##/ENEMY##` files are copies of `TEXT##.WAD`
payloads (§2.3), so their sizes are known from `CROCFILE.DIR` even without
understanding the format.

### 4.3 `FONT` — `FONT4.BIN`, `JAPFONT4.BIN` (2)

**V** — `FONT4.BIN @0x00` = `32 35 36 50` = ASCII `256P`, then `00 00 14 8C`
= 5260 big-endian; `JAPFONT4.BIN` has `00 00 00 00` there and then a strictly
increasing big-endian u16 table (`0000 0800 1000 1C00 2800 2C00 3000 4400…`),
i.e. glyph offsets. Presumably 256 patterns. The same magic also appears inside
`EXCLUDE1.WAD` and `EXCLUDE3.WAD` (`0x1E424` and `0x14D38`). Layout beyond the
8-byte header is **N**.

### 4.4 `RECORD` — `STRUN.BIN` (1)

**V** — `STRUN.BIN @0x00` = `24 63 00 00` = 25 380 followed by `41 63 74 75 61
6C 54 6F 72 63 68 33` = `ActualTorch3`, filesize 25 388 = 4 + 25 380 + 4. This
is the *same* 25 380-byte payload that ends every `MPLOAD##.WAD` (§2.1) and
appears in `EXCLUDE1.WAD @0x836`. It is the cleanest in-the-wild example of the
`[u32 size][payload][u32 ck]` record layout.

### 4.5 Sound and music — what is *not* there

**V (bounded negatives over the whole 548-file archive):**

* No `MUSIC.BIN`, no `MAGMUS.BIN`; also no `AMBI*`, `TB##`, `TK##_*`, `STILL*`,
  `TPAGE*`, `MAP#`, `REVERB`, `JRHYTHM`, `LOAD`, `MNAME` — the entire PSX sound
  and texture-page BIN set is absent.
* **No 288-byte file at all** in `CROCFILE.DIR` (`size == 288`: 0 entries).
* No PSX-style music table anywhere: the layout is `u32 0x118` + 70 × `u32` +
  `u32` byte-sum-checksum at `0x11C`; searching all 548 files for a `dword ==
  0x118` in either byte order gives 731 candidates, and **0** of them have a
  matching byte-sum checksum 0x11C bytes later. Since the PSX `MUSIC.BIN` is
  exactly 288 bytes with that checksum, there is no equivalent table here —
  **V**.
* No PSX SEQ/VH pairs: the strings `pQES` and `pBAV` occur 0 times in all 548
  files.

**I** — the Saturn soundtrack is not in `CROCFILE.1`. It is most likely CD-DA
tracks (separate CD sessions) or in `SNDRST.WAD` (285 487 bytes; header
`27 5B 04 00 | 27 5B 04 00 | 00 00 2B 8E | 60 00 04 CE …` — the first data-area
dword reads `00 00 2B 8E`, i.e. 0x8E2B0000 little-endian (implausible) but
0x00002B8E = 11 150 big-endian (plausible), so the payload area begins with a
size-prefixed blob, but the format is **N**). The map's `cd_track` field is authored and non-zero (e.g. `MP094_00`
has `cd_track = 1`, `MP100_02` has 9), so a per-platform track table must exist
somewhere in the executable or a file outside this archive.

---

## 5. PSX vs Saturn — one-page difference table

| layer | PSX | Saturn | endianness |
|---|---|---|---|
| `CROCFILE.DIR` | `u32` count + 24-byte entries + 4-byte sum | same, **big-endian**, trailer = half-swapped byte sum | LE → **BE** |
| `STRAT.DIR` | (not present in the extracted PSX set) | BE count + 24-byte entries, `offset`/`usage` always 0 | BE |
| map container | `MAP##.WAD` = `u32` payload + records + `u32` file sum | `MPLOAD##.WAD` = `u32` payload ×2 + records, no file sum | **LE both** |
| map body | `[version][pad][path][info38][tracks][strats][doors][lights][ambient]` | **identical** | **LE both** |
| map version | 12 / 20 | 12 / 20; 32 of 244 path-matched maps carry a different value than their PSX copy (30 re-exported at 12, 2 at 20) | — |
| map checksum | record checksum (byte sum incl. size) | same; *no* checksum inside the body | LE |
| level/data container | `MP###_##.WAD`, `CROC.WAD`: `u32 size−8`, `u32 SPU-offset−8`, blob area | same first two dwords, second always == first (no SPU area) | LE header |
| payload inside the above | `.MOD`/`.ANI`/`.CVG`/bytecode with PSX RAM "garbage" dwords (`00224460h` etc.) | re-serialised without those dwords; Saturn-native formats | **BE** |
| textures | `Texture.BIN` type 4/5/6: `u32 0`, `u16 type`, polygon list, 256×256 `20000h`-byte pages, RLE16 | `SCRN` bitmaps + `BANK` (VDP1 128-byte cells) + `256P` fonts; **no** RLE16 page format | BE |
| sound | `AMBI*/TB*/TK*` = `SEQ`+`VH`+`VB` (SPU-ADPCM), `MUSIC.BIN`/`MAGMUS.BIN` = 288-byte table | none of it; no 288-byte table; no `pQES`/`pBAV` | — |

---

## 6. What it would take to support Saturn in `libcroc` / `croctool`

Ordered by effort, smallest first.

1. **Zero code: `croctool crocfile dump/extract` and `croctool map unwad`
   already work on the Saturn archive.** **V** — built from this tree and run
   against `saturn/`: `crocfile dump` reproduces the 547
   entries, `map unwad MPLOAD10.WAD` writes 8 checksum-clean files. Only
   cosmetic gap: `croc_dir_write()` writes the plain byte sum, not the
   half-swapped one (§1.1) — 4 bytes, nothing validates them.
2. **Map loading: no work.** All 262 Saturn maps parse with the existing
   reader (§3.2). One ergonomic fix is worth doing: derive `level/sublevel`
   from `MPLOAD##` + record index, since the current filename heuristic yields
   0/0.
   Also add the standalone `*.MAP` path: feed the file as-is (already works) and
   note the container checksum lands in `_meta.checksum`.
3. **`SCRN` decoder (~100 lines, fully specified above).** Header is 16 bytes,
   size rule verified on 87/87 files; the `C·D` tail is 128-byte 8×8 16bpp
   cells. Only the *semantics* of the `2·A·B` plane (VDP2 bitmap vs tile table)
   needs one experiment: dump it as `A×B` RGB555 and look at it.
4. **`BANK`/`FONT` decoders (1–3 days of RE each).** Blocked on the header
   meaning; the 32/128/16-byte periodicities give a starting point. Sizes can be
   side-stepped for `STYLE##/ENEMY##` because they appear both top-level (size
   from `CROCFILE.DIR`) and inside `TEXT##.WAD` (split proven for 24/24).
5. **Data-area container navigation (~1 day).** The header and the SCRN tail are
   solved (258/389 WADs have an exact SCRN tail run). What is missing is a
   *directory* for everything before that tail. Options: (a) find the Saturn
   loader's index (not in this archive), (b) carve payloads by type (start of
   each payload looks like `u32 be count` + `u16 be` fields — testable across
   the 389 files), (c) hard-code offsets from the PSX counterpart as a stop-gap.
   **This is the blocker for level geometry/objects.**
6. **Sound/music: blocked on evidence outside this archive.** No Saturn sound
   container was identified; the `cd_track` field implies a table elsewhere.

---

## 7. Coverage report

| item | coverage | how |
|---|---|---|
| `CROCFILE.DIR` entries | 547/547 parsed, contiguity + size sum + trailer formula checked | `verify_all.py` |
| `STRAT.DIR` entries | 1808/1808 parsed, trailer formula checked | `verify_all.py` |
| `MPLOAD##.WAD` | 45/45 files, 297/297 records, 297/297 checksums | `verify_all.py` |
| PSX `MAP##.WAD` (control) | 50/50 files, 252/252 records + 50/50 file checksums | `verify_all.py` |
| Saturn map bodies | 262/262 parse to the exact last byte, 262/262 version ∈ {12,20} | `verify_all.py`, `mapparse.py` |
| map content vs PSX | 244 path-matched pairs (in-WAD maps only), 192 byte-identical after path normalisation | `$WORK/saturn/map_body_diff.txt`, `$WORK/saturn/version_crosstab.txt` |
| standalone `*.MAP` | 10/10 header + checksum relations; 10/10 bodies byte-identical to the PSX copy | `verify_all.py`, §2.2 |
| `.BIN` families | 145/145 classified, 87/87 SCRN size rule | `classify_bins.py` |
| SCRN inside WADs | 258/389 WADs tail-carved, 395/395 blobs hash-matched to a top-level BIN | `verify_all.py` |
| `TEXT##.WAD` split | 24/24 | `verify_all.py` |
| music table | 0 hits over 731 candidate sites; 0 files of size 288 | `verify_all.py` |
| `MP###_##.WAD` interior | **not covered** — only the SCRN tail | §2.3 |

---

## 8. Open questions that block implementation

1. **What is the payload list of a `MP###_##.WAD` data area?** Nothing in the
   archive indexes it (no directory, no per-file size for every payload). What
   would settle it: the Saturn loader code, or a systematic carve that
   type-detects each payload (the `u32 be count` + `u16 be` prefix that starts
   `MP010_00`/`TEXT00`/`ENEMY0` is the best lead).
2. **What do the two header dwords of the data-area container mean on Saturn**
   (duplicated size vs "audio area at EOF")? Needs the loader.
3. **What is the `BANK` header?** (`u32 be count`, `u16 be`, `u16 be`, …) and
   the palette length. Would settle with a VDP1 sprite-list parser or a
   character-pattern dump comparison.
4. **What consumes the 25 380-byte `ActualTorch3` blob**, and why is it
   duplicated into `STRUN.BIN`, every `MPLOAD##.WAD` and `EXCLUDE1.WAD`?
5. **Where is the Saturn music/sound?** Not in `CROCFILE.1`; the `cd_track`
   values imply a table that is not here.
6. **Does the Saturn runtime read the DIR trailer at all?** If it does, the
   half-swapped-sum rule must be implemented before any DIR can be rebuilt; if
   not, `croc_dir_write()` is fine as-is.
7. **Is the `2·A·B` SCRN plane a bitmap or an index table?** One decode attempt
   as `A×B` RGB555 answers it.

---

## 9. Scripts and outputs in this directory

| file | purpose |
|---|---|
| `saturn.py` | `dir` / `mapwad` parsers for the archive and both map containers |
| `mapparse.py` | independent Python model of `croc_map_read()`; prints the section trace and the end offset |
| `extract_maps.py` | carves every map record into `$WORK/saturn/maps_sat/` and `maps_psx/`, and (with `--run`) drives `croctool map decompile` over all of them |
| `classify_bins.py` | writes `$WORK/saturn/bins.csv` (family, self-check, header detail, SHA-1 per `.BIN`) |
| `wadprobe.py` | ad-hoc `header` / `walk` probe used while establishing §2 |
| `carve_datwad.py` | carves the identifiable payloads of a data-area container (SCRN tail run, `TEXT##.WAD` split); `--all-tails <dir>` carves the tails of all 389 WADs |
| `verify_all.py` | re-derives every number in this document into `$WORK/saturn/verify_all.txt` |
| `croctool` | run from `PATH`; `nix develop .#research` provides this tree's build |
| `$WORK/saturn/` | the scripts' own artefacts (CSV/TXT/JSON, carved map records); `research/work/saturn/` by default, git-ignored |

Reproduce:

```
nix develop .#research
python3 research/saturn/verify_all.py
python3 research/saturn/extract_maps.py --run
```
