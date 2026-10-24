# The Saturn model format: evidence dossier

The Saturn build stores models in the same file-per-object shape as the PSX
one, but big-endian, at higher precision, and with a submodel header that
differs enough that the PSX reader rejects it outright.

`satmodel.py` in this directory reproduces every number below:

    nix develop .#research
    python3 research/model/satmodel.py

## Reading the confidence markers

* **V** — verified from the bytes on disk, with the file and offset given.
* **I** — inferred; the reasoning is stated.
* **N** — not established; what would settle it is stated.

## Where the blobs are

The Saturn WADs are directory-less containers, so a model is found by
*assuming it ends at the end of its file* and walking backwards to a start
whose parse lands exactly on the trailing checksum. That found seven blobs in
the NTSC-J tree:

| WAD | offset | length | submodels | vertices | faces |
| --- | ------ | ------ | --------- | -------- | ----- |
| `SWIMCROC.WAD` | 362929 | 13320 | 11 | 238 | 262 |
| `ZDUMMY.WAD`   | 362929 | 13320 | 11 | 238 | 262 |
| `MP090_00.WAD` | 203732 | 22960 | 1 | 498 | 392 |
| `MP091_00.WAD` | 90873  | 22960 | 1 | 498 | 392 |
| `MP092_00.WAD` | 164210 | 22960 | 1 | 498 | 392 |
| `MP093_00.WAD` | 138184 | 22960 | 1 | 498 | 392 |
| `MP094_00.WAD` | 61530  | 22960 | 1 | 498 | 392 |

**V** — seven blobs, two distinct assets, every parse landing exactly on the
checksum with the sum matching. The blob in `SWIMCROC.WAD` is the same bytes
the retail PSX object dump carries as `ext_obj/SWIMCROC.MOD`, which is why the
PSX reader failed on it: it is not a corrupt PSX model, it is a Saturn one.

## The layout

Big-endian; coordinates and normals are 4.16 where the PSX variant is 4.12.

| field | type | |
| ----- | ---- | - |
| submodel count | `u16` | same sanity bound as the PSX reader (≤ 300) |
| flags | `u16` | bit 0 presumed collision, as PSX — **N** |
| radius | `i32` | 4.16; **V** the PSX radius × 16 within 0.3 % |
| centre | 3 × `i32` | 4.16; replaces the PSX nine-corner box |
| vertex count | `u32` | |
| vertices | 12 × count | 4.16 x, y, z; **no pad**, where PSX has 8-byte vertices |
| normals | 12 × count | 4.16 x, y, z; no pad |
| face count | `u32` | |
| faces | 28 × count | below |
| checksum | `u32` | byte sum of everything before it, big-endian |

Face (28 bytes): normal as 3 × `i32` (4.16), one `i32` of zero, four `u16`
indices, `u16` texture slot, one byte, flags (`0x08` = quad, as PSX).

**V**, from the bytes: every face normal is unit length in 4.16 (min and max
1.0000 over all 2 006 faces), every index is in range, and the parse lands on
the checksum for all seven blobs.

## What the differential settles

`SWIMCROC` exists in both builds, so the two can be compared:

* the submodel count, and every per-submodel vertex and face count, are
  **identical** (100/117, 34/35, 8/6, 8/6, 16/19, 16/19, 8/6, 8/8, 14/18,
  14/18, 12/10) — **V**;
* of the 262 faces, 164 are byte-identical in their index tuples and the other
  98 differ *only* in one convention: a triangle stored as a quad carries a
  zero fourth index on the PSX side and a repeated third index on the Saturn
  side. Nothing is unexplained — **V**;
* vertices agree to within **0.94 x2012 units** per component, i.e. the beta's
  `i16` values are the same geometry rounded. Sixteen times the precision is
  therefore not a guess but the scale that makes the two agree — **V**.

So the Saturn file is the same model at 4.16, and the layout above is the one
that reproduces it.

## Open questions

* **The three `i32` after the radius.** They behave as a centre on the
  single-submodel blobs, but they are *not* the centre of the PSX nine-corner
  box on `SWIMCROC` (they match its first corner in x and y only). **N** —
  needs the loader, or a model whose box is derivable independently.
* **Collision data.** No Saturn sample has flags bit 0 set, so what follows a
  flagged submodel is unknown; the reader rejects such a model rather than
  guess.
* **Untextured faces.** Every face in all seven blobs is textured (`0x08`).
  What the three bytes after the slot mean on an untextured face is
  unattested, and the reader leaves them alone rather than reading them as
  the PSX variant's colour.
* **Texture slot encoding.** The same face carries 33483 here and 45915 in the
  PSX build; the Saturn numbering is a different scheme and is not decoded.
