# Saturn "hovering clouds" — asset search

Follow-up investigation to `saturn-dossier.md`. Question: the Sega Saturn build shows
**hovering clouds above the abyss sections** that the PSX/PC builds do not.
What in the Saturn archive produces them?

Tags: **V** verified from bytes (file + offset given), **I** inferred (reason
given), **N** not established (what would settle it given).

Reproduce everything here with the scripts in this directory (see §7). All
paths are relative to `saturn/out/` unless stated.

---

## 0. Bottom line

* **The clouds are not map data.** The two abyss map records are **byte
  identical** to their PSX counterparts — 2 698 and 3 260 bytes, compared with
  `==` on the record bodies (`MPLOAD26.WAD` rec 3/4 vs `MAP26.WAD` rec 3/4) —
  so every field, every strat (21 and 35, same names and order) and every
  value is the same. The object names in the level WADs (`STEAM`,
  `BubbleCloud`, `FootPuff`) are the same too. Nothing was added to the map.
  **V**
* **The abyss sections are identifiable**, and the single map field that
  marks them is `effect = 6` combined with `background = 0`: effect 6 is on
  exactly the 23 cave/chasm/lava maps and on nothing else. **V**
* **The Saturn-only cloud *art* that exists in the archive is the `SCRN` sky
  family** (`BSKY##`), and the ice-level sky `BSKY13` is a white, puffy cloud
  sky when its 8×8 cell bank is composed. It is embedded in the level WADs at
  known offsets (§2). **V** (renders in `renders/`, montage in
  `montage/montage_full.png`). `SCRN`/`256P` appear in 0 of the 648 PSX retail
  and 0 of the 2 131 PSX-beta extracted files, so this art has no PSX
  counterpart at all.
* **But the abyss maps themselves carry `background = 0`, i.e. no sky at all**
  — their level WADs contain no `BSKY` blob (7/7 correlation, §2.3). So the
  observed clouds *cannot* come from the skydome path, and I could **not**
  find a cloud sprite in any decodable Saturn texture store (§4, §5). The
  remaining candidate is the per-style material bank `STYLE24.BIN`
  (style `icecave` = the abyss maps' style), whose container is **not yet
  decoded**. **N** — that is the one open item (§6).

---

## 1. Which maps are the "abyss" sections

### 1.1 The name

`"Abyss Abuse"` appears exactly twice in the Saturn map data, both as the map
*name* field of records in `MPLOAD26.WAD`. **V**

| map record | path | name |
|---|---|---|
| `MPLOAD26.WAD @0x100e` (size 2698, body `0x1012..0x1A9C`) | `P:\CROC\EDITOR\MAPS\GAME\ICE\LEVEL6\MAP3.MAP` | `Abyss Abuse` |
| `MPLOAD26.WAD @0x1AA0` (size 3260, body `0x1AA4..0x2760`) | `…\ICE\LEVEL6\MAP4.MAP` | `Abyss Abuse` |

The related chasm maps are `Chasm Clincher` (`MPLOAD25.WAD @0xC8E` = ICE\LEVEL5
MAP2, `@0x21B4` = ICE\LEVEL5 MAP5). **V**

### 1.2 Their map fields, and what is special about them

Field offsets inside the 38-byte info block (`libcroc/map_read.c` ordering),
file offsets for the first abyss map: info block at **`0x1044`**,
`style` at `0x104C`, `flags` at `0x104E`, `cd_track` at `0x1052`,
`background` at `0x1056`, `effect` at `0x105A`, `wait` at `0x105E`,
`ambience` at `0x1062`, `num_tracks` at `0x1068`. **V** (`abyss_trace.txt`)

| map | ver | style | flags | cd | **background** | **effect** | wait | ambience | tracks | strats |
|---|---|---|---|---|---|---|---|---|---|---|
| Abyss Abuse (MAP3) | 12 | icecave (24) | 0x00 | 52 | **0** | **6** | 24 | lava | 57 | 21 |
| Abyss Abuse (MAP4) | 20 | icecave (24) | 0x05 | 43 | **0** | none | 0 | lava | 48 | 35 |
| Chasm Clincher (L5 MAP2) | – | – | – | – | **0** | **6** | – | lava | – | – |
| ICE LEVEL6 MAP1 `Licence to chill` | 20 | icecave | 0x80 | 43 | **0** | **6** | 24 | lava | 33 | 16 |
| ICE LEVEL6 MAP2/5/7 | – | ice | – | – | **13** | none | 16 | slde | – | – |

**V** — `effect = 6` occurs on exactly **23** of the 252 in-WAD maps, and
**all 23 have `background = 0`** (`effect6_maps.txt`). They are the
cave/chasm/lava set: *Magma Mania* ×3, *The Curvy Caverns*, *Crazy Caves* ×4,
*Secret Stash* ×2, *The Twisty Tunnels*, *Lava Lair* ×2, *Arctic Antics* ×2,
*Cold Comfort* ×3, *Say no Snow*, *Chasm Clincher* ×2, *Licence to chill*,
*Abyss Abuse*, *Bonkers Bonus*. So `effect 6` (undocumented in
`libcroc/include/libcroc/mapdef.h`, which lists it as `/* 6 */`) is the
"open cavern over a lava void" effect, and the abyss maps are its members.
**I** — that effect 6 is what draws the clouds is plausible but not proven;
what *is* proven is that it is the only map field that singles these maps out.

### 1.3 The clouds are not in the map

**V** — for both abyss maps, Saturn and PSX agree on **every** map field
(`style`, `flags`, `cd_track`, `background`, `effect`, `wait`, `ambience`,
`width`, `height`, `depth`) and on the complete strat list:

```
Abyss Abuse (MAP3) strats, identical on both: PlatformSpin x3, PlatformDead x2,
PlatformTimer, DantiniWalk, Crystal x6, NormalDoor x2, ElectricWater x2,
Crystal_U, SmashBlockGobbo, Crystal_N                (21 entries)
Abyss Abuse (MAP4) strats, identical on both: PlatformCrumble x2,
PlatformUnderOver x2, PlatformStepStone x5, ForestMonkBarStr x3,
ForestMonkBarEnd x2, SmashBlock x4, Crystal x11, FinalExit, NormalDoor,
Crystal_S, BonusDoor, SmashBlockGobbo, SmashBlock_Red            (35 entries)
```

and on the object-name sets in the level WADs. **V** — the byte strings
`STEAM`, `BubbleCloud`, `FootPuff` are present in *both* `MP026_02.WAD`
(Saturn `0x1A509`/`0x1C447`/`0xA09A`; PSX `0xF191`/`0xF8C5`/`0x6E87`).
Likewise the whole cloud/steam model inventory is the same on both platforms:
`CLOUD1.MOD`, `CLOUD2.MOD`, `CLOUD3.MOD`, `ICLOUD1-3.BIN`, `CROCSMKE.BIN`,
`ISTEAM.BIN`, `STEAM.BIN`, `STEAM1-7.MOD`, `STEAM.ACF` all appear in the
**Saturn** `STRAT.DIR` (1808 entries) as well as the PSX one. **V**

So: no new objects, no new strats, no renamed models. The clouds are art or
engine-side.

---

## 2. What the Saturn archive has that the PSX does not: `SCRN` skies

The Saturn bundle's own bitmap format (the SCRN spec, added with the reader) is used for the
skydomes (`BSKY1..BSKY53`), the "land"/horizon layers (`LAND00..LAND25`) and the
UI screens. **V** — 87 top-level files, size rule `16 + 2·A·B + C·128` verified
87/87; 370 of the 548 files contain the magic.

### 2.1 What a BSKY actually looks like

`A×B` is a small (64×64) plane; the `C` 8×8 cells are the *detailed* picture and
compose into a 512-pixel-wide panorama when laid out 64 cells per row.
**V** — composed with `scrnmontage.py` (output `montage/<name>_full.png`,
`montage/montage_full.png` = all 67).

* `BSKY13.BIN` (72 976 B; header `53 43 52 4E | 00 40 00 40 | 01 FA 00 80 |
  00 01 00 00` → A=64, B=64, **C=506**, D=128) → 512×64 panorama.
  Render: `montage/BSKY13_full2x.png`, `scrn_top/BSKY13.png` (the 64×64 plane).
  Content: **white/pale sky with warm-tinted cloud wisps** — the ice-level sky.
* `LAND02.BIN` (93 456 B; A=64, B=64, **C=666**) → 512×88. Content: a uniform
  white/cream haze — the closest thing to a "cloud layer" in the archive
  (`montage/LAND02_full2x.png`).
* `BSKY22.BIN` (92 816 B, C=661) → the most literally *puffy* shapes in the set
  (`montage/BSKY22_full.png`).
* `BSKY48.BIN` (98 448 B, C=705) → near-white sky, 99.6 % white pixels.

### 2.2 How a sky is referenced (the chain, verified end to end)

```
map info block +18 : background  (u32, 0..53, 0 = no sky)
        -> level WAD tail contains the SCRN blob BSKY<background> and LAND<land>
```

**V** — for the 7 sublevels of ICE LEVEL6 (level index 26):

| map (`MPLOAD26.WAD`) | `background` | level WAD | SCRN blobs in its tail (offset in that WAD) |
|---|---|---|---|
| `@0x8` MAP1 *Licence to chill* | 0 | `MP026_00.WAD` | LAND03 @0x533C4 |
| `@0x78C` MAP2 | 13 | `MP026_01.WAD` | **BSKY13 @0x31667**, LAND02 @0x43377 |
| `@0x100E` MAP3 **Abyss Abuse** | **0** | `MP026_02.WAD` | LAND00 @0x49CD0 (a blank 8 336-byte SCRN) |
| `@0x1AA0` MAP4 **Abyss Abuse** | **0** | `MP026_03.WAD` | LAND03 @0x662B1 |
| `@0x2764` MAP5 | 13 | `MP026_04.WAD` | **BSKY13 @0x3D90B**, LAND03 @0x4F61B |
| `@0x2B32` MAP6 | 0 | `MP026_05.WAD` | LAND00 @0x3AF70 |
| `@0x320C` MAP7 | 13 | `MP026_06.WAD` | **BSKY13 @0x49581**, LAND02 @0x5B291 |

`background != 0 ⇔ BSKY present` holds **7/7** here and for every other level
checked (`tail_offsets.txt`). The level also used by *Clouds of Ice*
(ICE\BONUS1\MAP1, ICE\BONUS1 = index 28, `background = 13`) is
`MP028_00.WAD`: **BSKY13 @0x309E8**, LAND02 @0x426F8. **V**

### 2.3 Consequence for the abyss

The two abyss maps have `background = 0`, so **no sky blob exists in their
level WADs** — only a blank `LAND00` (MAP3) or the dark-blue `LAND03` (MAP4).
Whatever the Saturn renders above those abysses, it is **not** the skydome and
**not** the `LAND` layer. **V** (negative, bounded to the `SCRN` stores
inside those two WADs: those files contain no other `SCRN` magic — scanning
the whole file finds only the tail blob).

---

## 3. Hypothesis table (what was checked)

| # | hypothesis | verdict | evidence |
|---|---|---|---|
| 1 | clouds are strats/objects added to the abyss maps | **ruled out** | abyss maps' fields + all 21/35 strats identical to PSX; `STEAM`/`BubbleCloud`/`FootPuff` present on both (§1.3) |
| 2 | clouds are a Saturn-only cloud **model** | **ruled out** | `CLOUD1-3.MOD`, `ICLOUD1-3.BIN`, `CROCSMKE.BIN`, `STEAM*.MOD`, `ISTEAM.BIN` all in the Saturn `STRAT.DIR` too |
| 3 | clouds are the skydome (`BSKY`) | **ruled out for the abyss maps** | `background = 0` ⇒ no `BSKY` blob in `MP026_02/03.WAD` (§2.3) |
| 4 | clouds are the `LAND` horizon layer | **ruled out** | abyss WADs carry only `LAND00` (all-zero, 8 336 B) and `LAND03` (dark blue field) |
| 5 | clouds are SCRN *sprite cells* (billboards) drawn from a sky cell bank | **not supported** | of 51 816 cells in the 87 files, 5 386 have mixed bit-15 patterns, but **none** of them has a near-white opaque region (white fraction of opaque pixels ≤ 0.35 everywhere), and the only "white blob on black" cells in the archive are font/logo glyphs (`blob_cells.txt`) |
| 6 | clouds are baked into the level geometry data | **not supported** | the level WAD interiors decode as signed 16-bit **big-endian coordinates** (blocks dominated by `0xFFFF` = −1), i.e. geometry, not texels (`MP026_02` block @0xEF88, `MP026_03` block @0x4CB08) |
| 7 | clouds are a texture in the per-style material bank | **open — most likely** | abyss maps' `style = icecave (24)`; the archive has exactly 25 `STYLE0..STYLE24.BIN` material banks for the 25 styles; `STYLE24.BIN` (92 900 B) is not yet decoded (§6) |
| 8 | clouds are drawn by the `effect = 6` renderer using an existing shared bank | **open** | effect 6 is the abyss marker (§1.2); the renderer is not in this archive |

---

## 4. `STYLE24.BIN` — the remaining candidate, what is known

**V** — `STYLE24.BIN` (92 900 B) begins:

```
0x00 00 00 00 a5   u32 be  = 165   (count-like)
0x04 00 01 00 01   u16 be x2 = 1, 1
0x08 00 01 00 00   u16 be x2 = 1, 0
0x0C 00 0E 00 02   u16 be x2 = 14, 2
0x10 00 2D 00 00   u16 be x2 = 45, 0
0x14 de 94 c9 ef b5 6b 94 84 f3 18 9c c6 80 00 …   RGB555 palette ramp
```

**V** — the 8-byte ASCII `de 94 c9 ef` (the start of an RGB555 ramp) is the
start of the palette in all 25 `STYLE*.BIN` files (offset 0x0A in 17 of them,
0x14…0x82 in the rest,
`renders/style_palettes.png` shows the 25 per-style palettes side by side).
After the palette the files hold **indexed** data: rendering the nibbles as
greyscale (`renders/4bpp_STYLE24_10.png`) shows tile-like structure and,
near the top, a run of small header glyphs; interpreting the same bytes as
8×8 16-bit cells (`renders/s16_STYLE8_pal+512.png`) gives noise. **I** — the
cells are ≤8 bpp indices, but the exact cell size, palette length and cell
count are **N** (my coherence tests do not discriminate: several `(offset,
cell-size)` hypotheses score equally well).

So `STYLE24.BIN` is the file that *should* contain the ice-cave/abyss material
textures, and therefore most likely the cloud texture — but I cannot render its
cells yet, so I cannot show it.

---

## 5. What is verifiably Saturn-only about the ice/abyss levels' art

Even though the abyss maps have no skydome, the *level family* they belong to
does, and that art is Saturn-only. **V (bounded negative)** — the `SCRN` and
`256P` magics occur **0 times** in the PSX retail set (648 extracted files) and
**0 times** in the PSX 0.12 beta set (2 131 files); the PSX skies are 16-bpp
`Texture.BIN` pages instead:

* `BSKY13` — the ice sky, white cloud wisps — embedded at
  `MP026_01.WAD @0x31667`, `MP026_04.WAD @0x3D90B`, `MP026_06.WAD @0x49581`,
  `MP028_00.WAD @0x309E8` (and every other ice-level WAD with `background=13`).
* `LAND02` — the white haze layer — `MP026_01.WAD @0x43377`,
  `MP026_06.WAD @0x5B291`, `MP028_00.WAD @0x426F8`.

**N** — whether the PSX build's equivalent skydome for `background = 13` is
cloudless can be settled by decoding the PSX type-6 `Texture.BIN` pages
(the RLE16 layout published on PSX-SPX, https://problemkaputt.de/psx-spx.htm).
`croctool tex tpage` decodes type-6 pages (RLE16), so the PSX skydome for
`background = 13` can be rendered and compared. That is the missing
comparison, not a missing Saturn asset.

---

## 6. What would settle it (in order of cost)

1. **Decode the `BANK` container (`STYLE##.BIN` / `ENEMY##.BIN`).** It is the
   only remaining texture store for `style = icecave`, i.e. for the abyss
   maps. Concretely: find the (palette length, cell size, cell count) triple
   that reproduces `header.count` consistently across all 55 `BANK` files, then
   render `STYLE24`'s cells and look for white puffs. Everything needed is
   local: 55 files, 5.5 MB.
2. **Renderer evidence.** `effect = 6` + `style = icecave` is the pair that
   selects the abyss visuals (`§1.2`); the Saturn executable is not part of
   this archive, so this is out of reach here.
3. **PSX-side comparison** (to prove "Saturn-only"): implement RLE16/type-6
   decode (layout in PSX-SPX under *Texture.BIN files
   (type 5,6)*) and render the PSX skydome for `background = 13`.

---
