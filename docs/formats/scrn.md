# Saturn `SCRN` bitmaps

A `SCRN` blob is a low-resolution bitmap followed by character cells. All
multi-byte integers are big-endian.

| Offset | Size | Contents |
| ------ | ---- | -------- |
| 0      | 4    | `"SCRN"` |
| 4      | 2    | plane width `A` |
| 6      | 2    | plane height `B` |
| 8      | 2    | cell count `C` |
| 10     | 2    | cell size `D`, always 128 |
| 12     | 2    | observed `1`; not checked |
| 14     | 2    | observed `0`; not checked |
| 16     | 2·A·B | plane: `A × B` 16-bit cells |
| ...    | C·D  | `C` character cells of `D` bytes |

The file size is exactly `16 + 2·A·B + C·D`; there is no checksum.

The plane and the cells are RGB555 with red in the high bits
(`r = (v >> 10) & 0x1f`, `g = (v >> 5) & 0x1f`, `b = v & 0x1f`). A cell is
8×8 pixels at 16 bits (128 bytes). A zero cell pixel is treated as
transparent.

`SCRN` blobs appear as top-level `*.BIN` files (`BSKY*`, `LAND*`, `*PUB*`)
and inside the data-area WADs. `croctool tex scrn <input.bin> [output-dir]`
writes the plane as `<name>.png` and a 16-column sheet of the cells as
`<name>_cells.png`. That PNG path needs a plane of at least one pixel and at
most 8191 pixels wide: the renderer keeps a row stride in 16 bits at 4 bytes
per pixel, so a wider plane cannot be represented. The reader rejects a plane
with zero width or zero height, since it holds no pixels.

Observed example: `BSKY1.BIN` is `64 × 64`, 893 cells, and the plane is a blue
sky gradient.
