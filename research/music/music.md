# Music maps: evidence dossier

This is the working record behind the music-map spec (added with the reader). The short version
is in that format spec; this file keeps the measurements and the open
questions.

## Files

`MUSIC.BIN` and `MAGMUS.BIN` are 288 bytes and are present in all three retail
PSX releases (SLUS-00530, SLES-00593, SLPS-01055). They are byte-identical
across regions; only the regional audio containers differ.

## Layout

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | size field, `0x118` |
| 4      | 280  | 70 little-endian `u32` entries |
| 284    | 4    | byte sum of the first 284 bytes |

Verified on all three retail files: the size field is `0x118`, the checksum
matches, and the entries are the only payload.

## Entry semantics

The entries are not a monotone offset table. Measured values:

* MUSIC.BIN: entries 0..62 are non-zero and mostly increasing; entry 63 is
  `600`; entries 64..69 are zero.
* MAGMUS.BIN: entries 0..5 are non-zero; entry 6 is `750`; entries 7..69 are
  zero.

The final non-zero entry is therefore an **end marker** (the last track's
length), not a track offset. The valid track offsets are `entry[0 .. n-1]`,
where `n` is the marker's index (63 and 6 respectively).

The values are in the same units as the CD sector numbers used for the audio
area: `MUSIC.BIN` starts at 12900 and ends at 25050; adding the first audio
container's start sector (45718 on SLUS-00530) places the first track inside
`PACK1.STR` and the last inside `PACK2.STR`. The exact base and whether the
values are plain sector numbers or a packed form are not proven from the files
alone.

Two candidate readings were tested against the bytes:

* **BCD MSF** (the PlayStation convention used by the in-game loader): 49 of
  the 70 MUSIC.BIN entries contain a byte that is not valid BCD, so a plain
  BCD-MSF reading of the stored `u32` is wrong.
* **Plain sector offsets**: consistent with the increasing values and the
  difference histogram (multiples of 150, i.e. two-second alignment), and with
  the PACK placement above. This is the working reading.

The lookup the game uses is visible in the `CROC.EXE` shipped in the techdemo
image: a PS-X EXE with its text at `0x80010000` for `0x47000` bytes and entry
`0x8003FD60`, SHA-1
`5278e2f20768556c8dbf41cff941fcacd8be0b55`. It scales `cd_track` by four
(`0x80025394`), builds the table base `0x8006D888` (`0x80025398`,
`0x8002539c`), passes `entry[track]` to `0x8003C910`, and compares against
`entry[track + 1]` (`0x800253a0`, `0x800253b4`); `cd_track` below 2 selects no
music (`0x80012FC8`, `sltiu v0, a0, 2`). `0x8003C910` reads bytes and combines
their nibbles, which is why BCD MSF was the first hypothesis. In that image the
table is zero-filled, and the stored `MUSIC.BIN` entries do not decode as BCD,
so the conversion must be applied to a different field or a different table
copy. Settling it needs a track extracted from `PACK*.STR` and played back.

## `cd_track`

The map's `cd_track` is authored per map and is not a PC-only remap index: 297
of the 300 maps present in both the PC and SLUS corpora carry the same value.
Values 0 and 1 select no music; 11, 21 and 64-66 are reserved.

## Open questions

* The entry base and the exact playback arithmetic (see above).
* What `MAGMUS.BIN` drives in the retail build: the demo archive uses
  `MAGMUS.STR`, and the retail archive has no such file, yet the table ships
  in all three regions.
* The `MUS_*.ogg` files in the PC data are not indexable by these entries; the
  PC music mapping is a separate problem.
