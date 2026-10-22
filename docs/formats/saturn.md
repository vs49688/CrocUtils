# Sega Saturn data

The Saturn build stores its data in `CROCFILE.DIR` / `CROCFILE.1`, plus a
`STRAT.DIR`. The directory is big-endian and the existing CROC directory
reader handles it; `croctool crocfile extract` yields 548 files (389 `WAD`,
145 `BIN`, 10 `MAP`, 3 `LOG`, 1 `JSON`).

## Directory

`CROCFILE.DIR` uses the 24-byte entries described in the directory format.
The leading field is the big-endian entry count. The trailing checksum is a
16-bit half-swapped sum, not the plain byte sum the PC files use; the reader
does not verify it. `croc_dir_write` produces the PC form, so rebuilding a
Saturn directory needs a Saturn-specific checksum.

## Maps

The Saturn map bodies are the PSX layout, versions 12 and 20 only, with no
Saturn marker and no checksum inside the body. All 262 maps found in the
archive parse with the unmodified map reader.

There are two containers:

* `MPLOAD##.WAD` (45 files) is the PSX `MAP##.WAD` record stream with one
  duplicated leading `u32`: `[u32 payload][u32 payload][records]`, then
  `[u32 size][data][u32 checksum]` per record. All integers are little-endian;
  the record checksum is the byte sum of the size field and the data.
  `croctool map unwad` handles this. Each `MPLOAD` also carries one trailing
  record that is not a map (the 25,380-byte `ActualTorch3` blob); `map unwad`
  skips it instead of writing a broken `.MAP`.
* The 10 standalone `MP*.MAP` files are one-map containers:
  `[u32 filesize−8][map body][u32 byte sum]`. The bodies also occur verbatim
  in the PSX data WADs.

## Data-area WADs

`MP010_00.WAD` and its siblings (389 files) are **not** map containers. They
are directory-less data areas:

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | filesize − 8 |
| 4      | 4    | the same value on Saturn (on PSX this is the SPU-ADPCM offset) |
| 8      | ...  | data blob |

There is no file table; the `SCRN` and `BANK` payloads inside are found by
parsing their headers.

## `BIN` families

* `SCRN` (87 files): `"SCRN"`, then six big-endian `u16` (`A`..`F`), with
  `size == 16 + 2·A·B + C·D` and `D = 128`, `E = 1`, `F = 0`. The payload is a
  `2·A·B`-byte 16-bit image followed by `C` 128-byte 8×8 16bpp cells. The same
  format appears inside the data WADs.
* `BANK` (55 files): `STYLE0..24`, `ENEMY0..24`, `TEMP`, `FRONTEND`, `JAPFEND`,
  `INTRO`, `INTROJIG`, `OUTRO`. Big-endian, RGB555 palettes and pattern data;
  the record layout is not fully established. They duplicate the `TEXT##.WAD`
  payloads.
* `FONT` (2 files): `"256P"` magic (`FONT4.BIN`, `JAPFONT4.BIN`).
* `RECORD` (1 file): `STRUN.BIN` = `[u32 25380]["ActualTorch3"][u32 checksum]`,
  the same blob that ends the `MPLOAD` files.

There is no `MUSIC.BIN`/`MAGMUS.BIN` table in the Saturn archive.

## Open questions

* The `BANK` record layout and the palette/pattern split.
* The data-area blob boundary rules (they carve cleanly for most WADs).
* The Saturn directory checksum's exact definition for a writer.
* Saturn sound/music storage (not in this archive).
