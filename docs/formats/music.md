# Music maps (`MUSIC.BIN`, `MAGMUS.BIN`)

The music maps are fixed-size tables that locate the background music tracks
inside the music audio data. The layout is 288 bytes and the file is byte-identical in
every regional build of the game.

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | size field, always `0x118` (288 − 8) |
| 4      | 280  | 70 `u32` sector offsets |
| 284    | 4    | checksum |

All integers are little-endian.

## Entry table

Entry `i` is at offset `4 + 4 × i`. The first entries are sector offsets into
the music audio area, one per track. The table is terminated by its first zero
entry, and the non-zero entry immediately before that terminator is the
end/length marker, not a track offset. The number of tracks is the index of
the end marker, so the valid track offsets are entries `0 .. num_tracks − 1`;
the remaining entries are zero. Entry 69 has no special role: in `MUSIC.BIN`
the marker is entry 63 and in `MAGMUS.BIN` entry 6. A table whose 70 entries
are all non-zero has no terminator, and one with a non-zero entry after the
terminator has no single end marker; both are corrupt.

Observed maps:

| File | Tracks | End marker | End marker entry |
| ---- | ------ | ---------- | ---------------- |
| `MUSIC.BIN`  | 63 | 600 | 63 |
| `MAGMUS.BIN` | 6  | 750 | 6  |

## Checksum

The `u32` at offset 284 is the sum of the first 284 bytes, modulo 2^32.
