#!/usr/bin/env python3
"""
Croc PSX texture-page ("TPAGE*.BIN" / "Texture.BIN") reader and renderer.

Everything here is derived from the bytes of the files
  {techdemo,beta012}/out/TPAGE*.BIN
in the extracted trees built by `nix build .#legacyPackages.x86_64-linux.research`
and reached through $RESEARCH (default ./result).
See tpage-dossier.md in this directory for the byte-level evidence behind each
field, and for the fields that are still unknown.

  ./tpage.py info    FILE...                  parse + validate, one JSON line each
  ./tpage.py page    FILE OUT.png  [--depth 8|16|4] [--palette P.bin]
  ./tpage.py rects   FILE OUTDIR   [--depth ...] [--palette P.bin] [--page N] [--scale N]
  ./tpage.py sheet   FILE OUT.png  [--depth ...] [--palette P.bin]
  ./tpage.py overlay FILE OUT.png  [--depth ...] [--palette P.bin]
  ./tpage.py cluts   FILE...                 bounded search for an in-page CLUT

`cluts` prints, for each page: rows that could be a 256-entry palette, the
count of wide-gamut linear 256-entry ramps anywhere in the page, and the best
16x16 PSX CLUT blocks scored by colour coherence.  It is bounded: no
per-candidate image rendering, no scan of non-aligned offsets.
"""
import json
import os
import struct
import sys

TPAGE_SIZE = 0x20000     # 256 halfwords x 256 rows = one 16bpp-sized VRAM page
RECT_SIZE_T4 = 0x0E      # what the techdemo/beta012 TPAGE2*/3*/5 files use
RECT_SIZE_T56 = 0x0E     # ...and what beta012 type-5 files use too (not 0x0C)

# Observed UV byte order inside a rect:
#   (u,v) pairs at +6,+8,+10,+12 are (x0,y0) (x1,y0) (x0,y1) (x1,y1)
# i.e. top-left, top-right, bottom-left, bottom-right.
# u is in 16-bit (halfword) VRAM units, v is in VRAM rows.


class TPageError(Exception):
    pass


class Rect:
    __slots__ = ("unk_0", "unk_2", "unk_4", "uv", "index", "offset")

    def __init__(self, buf, off, index):
        self.offset = off
        self.index = index
        self.unk_0, self.unk_2, self.unk_4 = struct.unpack_from("<HHH", buf, off)
        self.uv = tuple(buf[off + 6:off + 14])

    u0 = property(lambda s: s.uv[0])
    v0 = property(lambda s: s.uv[1])
    u1 = property(lambda s: s.uv[2])
    v1 = property(lambda s: s.uv[5])

    def consistent(self):
        u = self.uv
        return (u[0] == u[4] and u[2] == u[6] and
                u[1] == u[3] and u[5] == u[7])

    units_w = property(lambda s: s.u1 - s.u0 + 1)
    units_h = property(lambda s: s.v1 - s.v0 + 1)

    def texel_box(self, depth):
        scale = {4: 4, 8: 2, 16: 1}[depth]
        return (self.u0 * scale, self.v0, self.units_w * scale, self.units_h)

    def __repr__(self):
        return "Rect(#%d unk=(%d,%d,%d) uv=%s)" % (
            self.index, self.unk_0, self.unk_2, self.unk_4,
            ",".join(str(x) for x in self.uv))


class TPage:
    """
    Container layout (verified against file sizes for all 44 non-empty
    TPAGE*.BIN files in the two ISO trees):

      variant "type4"   (techdemo TPAGE2*/3*/5):
        u16  type == 4
        u8   extra_flag      (0 or 3 in techdemo; 1 in TPAGE2I..2N)
        u8[] extra           (extra_len bytes; 0, 3 or 6 observed)
        u16  num_rects
        u16  num_pages
        u16  unknown
        Rect rects[num_rects]        (0x0E bytes each)
        u8   pages[num_pages][0x20000]
        u32  checksum                (sum of every preceding byte)

      variant "type56"  (beta012 TPAGE2*):
        u32  size             (0 here;  "size-8" in other files per reference)
        u16  type             (5 = uncompressed pages, 6 = RLE16 pages)
        u8   extra_flag       (3 here)
        u8[] extra
        u16  num_rects
        u16  num_pages
        u16  num_unknown_blocks
        [unknown blocks]
        u16  num_anim
        [animation blocks]
        Rect rects[num_rects]
        u8   pages[...]
        u32  checksum

    The length of `extra` is NOT a simple function of extra_flag, so the
    header length is recovered from the total file size instead.
    """

    def __init__(self, path, data=None):
        self.path = path
        self.data = data if data is not None else open(path, "rb").read()
        self._parse()

    # ---------------------------------------------------------------- parse
    def _parse(self):
        b = self.data
        n = len(b)
        if n < 32:
            raise TPageError("file too short (%d bytes)" % n)

        self.checksum = struct.unpack_from("<I", b, n - 4)[0]
        self.checksum_calc = sum(b[:-4]) & 0xFFFFFFFF
        self.checksum_ok = (self.checksum == self.checksum_calc)

        first = struct.unpack_from("<H", b, 0)[0]
        if first == 4:
            self.variant = "type4"
            self.size_field = 0
            self.type = 4
            self.extra_flag = b[2]
            self.prefix_end = 3
        else:
            self.variant = "type56"
            self.size_field = struct.unpack_from("<I", b, 0)[0]
            self.type = struct.unpack_from("<H", b, 4)[0]
            self.extra_flag = b[6]
            self.prefix_end = 7
        if self.type not in (4, 5, 6):
            raise TPageError("unknown texture type %d" % self.type)

        best = None
        for extra_len in range(0, 9):
            for rect_size in ((RECT_SIZE_T56, RECT_SIZE_T4)
                              if self.type != 4 else (RECT_SIZE_T4,)):
                try:
                    cand = self._try_layout(b, n, extra_len, rect_size)
                except (struct.error, TPageError):
                    continue
                if cand is not None:
                    best = cand
                    break
            if best:
                break
        if not best:
            raise TPageError("no layout explains the file size")

        (self.extra_len, self.rect_size, self.count_off, self.rect_off,
         self.rect_count, self.num_pages, self.unknown,
         self.num_unknown_blocks, self.num_anim) = best

        self.extra = b[self.prefix_end:self.prefix_end + self.extra_len]
        self.rects = [Rect(b, self.rect_off + i * self.rect_size, i)
                      for i in range(self.rect_count)]
        self.pages_off = self.rect_off + self.rect_count * self.rect_size
        self.pages = [b[self.pages_off + i * TPAGE_SIZE:
                        self.pages_off + (i + 1) * TPAGE_SIZE]
                      for i in range(self.num_pages)]
        self.size_ok = (self.pages_off +
                        self.num_pages * TPAGE_SIZE + 4 == n)

    def _try_layout(self, b, n, extra_len, rect_size):
        p = self.prefix_end + extra_len
        nr, npages = struct.unpack_from("<HH", b, p)
        p += 4
        nub = nani = None
        if self.variant == "type4":
            unknown = struct.unpack_from("<H", b, p)[0]
            p += 2
        else:
            # type 5/6 has no trailing "unknown" u16 here; instead:
            # num_unknown_blocks, blocks, num_anim, anims
            unknown = None
            nub = struct.unpack_from("<H", b, p)[0]
            p += 2
            for _ in range(nub):
                hdr_idx, cnt = struct.unpack_from("<HH", b, p)
                p += 4 + cnt * 6
            nani = struct.unpack_from("<H", b, p)[0]
            p += 2
            for _ in range(nani):
                frames, w, h, u6, u8, u10 = struct.unpack_from("<6H", b, p)
                p += 12 + frames * w * h * 2
        rect_off = p
        if nr == 0 or nr > 8192:
            return None
        if rect_off + nr * rect_size + npages * TPAGE_SIZE + 4 != n:
            return None
        for i in range(nr):
            if not Rect(b, rect_off + i * rect_size, i).consistent():
                return None
        return (extra_len, rect_size, self.prefix_end + extra_len, rect_off,
                nr, npages, unknown, nub, nani)

    # ------------------------------------------------------------- rendering
    def render_page(self, index=0, depth=8, palette=None):
        from PIL import Image
        raw = self.pages[index]
        if depth == 16:
            vals = struct.unpack("<%dH" % (TPAGE_SIZE // 2), raw)
            img = Image.new("RGB", (256, 256))
            img.putdata([((v & 0x1f) << 3, ((v >> 5) & 0x1f) << 3,
                          ((v >> 10) & 0x1f) << 3) for v in vals])
            return img
        if depth == 8:
            img = Image.frombytes("P", (512, 256), raw)
            img.putpalette(palette or default_palette())
            return img
        if depth == 4:
            px = bytearray(TPAGE_SIZE * 2)
            for i, byte in enumerate(raw):
                px[2 * i] = byte & 0x0f
                px[2 * i + 1] = byte >> 4
            img = Image.frombytes("P", (1024, 256), bytes(px))
            img.putpalette(palette or default_palette())
            return img
        raise TPageError("bad depth %r" % (depth,))

    def export_rects(self, outdir, depth=8, palette=None, page=0, scale=1):
        from PIL import Image
        os.makedirs(outdir, exist_ok=True)
        img = self.render_page(page, depth, palette)
        base = os.path.splitext(os.path.basename(self.path))[0]
        out = []
        for r in self.rects:
            x, y, w, h = r.texel_box(depth)
            if w <= 0 or h <= 0 or x < 0 or y < 0 or \
               x + w > img.width or y + h > img.height:
                out.append((r.index, None, "outside page"))
                continue
            crop = img.crop((x, y, x + w, y + h))
            if scale > 1:
                crop = crop.resize((w * scale, h * scale), Image.NEAREST)
            name = "%s_p%d_%02d_%dx%d.png" % (base, page, r.index, w, h)
            crop.save(os.path.join(outdir, name))
            out.append((r.index, (w, h), name))
        return out

    def contact_sheet(self, out, depth=8, palette=None, page=0, scale=2, cols=8):
        from PIL import Image, ImageDraw
        img = self.render_page(page, depth, palette)
        cell_w, cell_h = 136, 108
        rows = (len(self.rects) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (24, 24, 24))
        d = ImageDraw.Draw(sheet)
        for r in self.rects:
            x, y, w, h = r.texel_box(depth)
            if x + w > img.width or y + h > img.height or w <= 0 or h <= 0:
                continue
            crop = img.crop((x, y, x + w, y + h))
            if crop.mode == "P":
                crop = crop.convert("RGB")
            crop = crop.resize((w * scale, h * scale), Image.NEAREST)
            cx = (r.index % cols) * cell_w + 4
            cy = (r.index // cols) * cell_h + 4
            if cy + crop.height > sheet.height:
                continue
            sheet.paste(crop, (cx, cy))
            col = (255, 64, 64) if r.unk_0 == 2 else (64, 255, 64)
            d.rectangle([cx - 1, cy - 1, cx + crop.width, cy + crop.height],
                        outline=col)
            d.text((cx + 2, cy + 1), "%d/%d" % (r.index, r.unk_0), fill=col)
        sheet.save(out)

    def overlay(self, out, depth=8, palette=None, page=0, scale=2):
        from PIL import Image, ImageDraw
        img = self.render_page(page, depth, palette).convert("RGB")
        img = img.resize((img.width * scale, img.height * scale), Image.NEAREST)
        d = ImageDraw.Draw(img)
        for r in self.rects:
            x, y, w, h = r.texel_box(depth)
            col = {0: (0, 255, 0), 2: (255, 0, 0)}.get(r.unk_0, (0, 160, 255))
            d.rectangle([x * scale, y * scale, (x + w) * scale - 1,
                         (y + h) * scale - 1], outline=col)
            d.text((x * scale + 2, y * scale + 2), str(r.unk_2), fill=col)
        img.save(out)

    # ------------------------------------------------------------------ info
    def info(self, with_rects=False):
        d = {
            "file": os.path.basename(self.path),
            "size": len(self.data),
            "variant": self.variant,
            "type": self.type,
            "size_field": self.size_field,
            "extra_flag": self.extra_flag,
            "extra_len": self.extra_len,
            "extra": self.extra.hex(),
            "num_rects": self.rect_count,
            "rect_size": self.rect_size,
            "num_pages": self.num_pages,
            "unknown": self.unknown,
            "num_unknown_blocks": self.num_unknown_blocks,
            "num_anim": self.num_anim,
            "rect_off": self.rect_off,
            "pages_off": self.pages_off,
            "checksum": "0x%08x" % self.checksum,
            "checksum_ok": self.checksum_ok,
            "layout_ok": self.size_ok,
            "rects_consistent": all(r.consistent() for r in self.rects),
        }
        if with_rects:
            d["rects"] = [{"i": r.index,
                           "unk": [r.unk_0, r.unk_2, r.unk_4],
                           "uv": list(r.uv),
                           "w_units": r.units_w, "h_units": r.units_h}
                          for r in self.rects]
        return d


def probe_cluts(page_bytes, rects=None):
    """Bounded search for an in-page CLUT.  Returns a dict of findings.

    Three layouts are tested, all of them the ones a PlayStation CLUT can take
    inside a 256-halfword x 256-row VRAM window:

    * a full row used as a linear 256-entry palette (row-major),
    * any linear 256-entry window anywhere in the page (row-major order),
    * a 16x16 block at 16-halfword / 16-row alignment (the hardware layout).

    Scoring for the 16x16 blocks is the ratio
    mean|lost colour between adjacent texels| / mean random colour distance,
    which is low for a palette that maps neighbouring indices to neighbouring
    colours and is not degenerate.  It is a *hint*, not a proof: always look at
    the render.
    """
    import numpy as np
    raw = page_bytes
    V = np.frombuffer(raw, dtype="<u2").reshape(256, 256).astype(np.int32)
    C = np.stack([V & 0x1f, (V >> 5) & 0x1f, (V >> 10) & 0x1f], 2)

    def ramp_stats(row_c):
        d = np.abs(np.diff(row_c, axis=0)).sum(1)
        span = int(np.abs(row_c[0] - row_c[-1]).sum())
        mono = max(float((np.diff(row_c, axis=0).sum(1) <= 0).mean()),
                   float((np.diff(row_c, axis=0).sum(1) >= 0).mean()))
        return span, float(d.mean()), mono

    rows = []
    for v in range(256):
        span, step, mono = ramp_stats(C[v])
        if span > 200 and step < 12 and mono > 0.6 and (V[v] != 0).sum() > 48:
            rows.append({"row": v, "span": span, "mean_step": round(step, 2),
                         "monotone": round(mono, 2)})

    flat = C.reshape(-1, 3)
    d = np.abs(np.diff(flat, axis=0)).sum(1)
    win = 256
    csum = np.concatenate([[0], np.cumsum(d)])
    steps = csum[win:] - csum[:-win]
    n = len(steps)
    span = np.abs(flat[win - 1:win - 1 + n] - flat[:n]).sum(1)
    luma = flat[:, 0] * 3 + flat[:, 1] * 6 + flat[:, 2]
    dl = np.diff(luma)
    pos = np.concatenate([[0], np.cumsum(dl > 0)])
    neg = np.concatenate([[0], np.cumsum(dl < 0)])
    mono = np.maximum(pos[win - 1:win - 1 + n] - pos[:n],
                      neg[win - 1:win - 1 + n] - neg[:n]) / (win - 1)
    lin = int(np.count_nonzero((span > 300) & (steps / (win - 1) < 9) &
                               (mono > 0.85)))

    blocks = []
    if rects:
        tests = [rects[i] for i in range(0, len(rects), max(1, len(rects) // 8))][:8]
        for cy in range(0, 256, 16):
            for cx in range(0, 256, 16):
                e = []
                for r in range(16):
                    e.extend(V[cy + r, cx:cx + 16])
                pal = C.reshape(-1, 3)[np.array(
                    [(cy + i // 16) * 256 + cx + i % 16 for i in range(256)])]
                D = np.abs(pal[:, None, :] - pal[None, :, :]).sum(2)
                tot = 0.0
                ok = True
                for r in rects:
                    x, y, w, h = r.texel_box(8)
                    reg = np.frombuffer(raw, dtype=np.uint8).reshape(
                        256, 512)[y:y + h, x:x + w]
                    cnt = np.bincount(reg.ravel(), minlength=256).astype(np.float64)
                    W = np.outer(cnt, cnt) + 1e-9
                    spread = (W * D).sum() / W.sum()
                    if spread < 12:
                        ok = False
                        break
                    Cij = np.zeros((256, 256))
                    np.add.at(Cij, (reg[:, :-1].ravel(), reg[:, 1:].ravel()), 1)
                    np.add.at(Cij, (reg[:-1, :].ravel(), reg[1:, :].ravel()), 1)
                    tot += ((Cij * D).sum() / max(Cij.sum(), 1)) / spread
                if ok:
                    blocks.append({"u": cx, "v": cy,
                                   "score": round(tot / len(rects), 3),
                                   "entry0": "0x%04x" % int(V[cy, cx])})
        blocks.sort(key=lambda d: d["score"])
    return {"palette_rows": rows, "linear_ramps": lin,
            "clut_blocks": blocks[:8]}


def default_palette():
    """Rendering aid only: grey ramp, index 0 -> black.

    The CLUTs are not stored in this container (see tpage-dossier.md), so with no
    external palette every colour in a render is produced by this function.
    """
    pal = bytearray(768)
    for i in range(256):
        pal[3 * i:3 * i + 3] = bytes((i, i, i))
    return bytes(pal)


def load_palette(path):
    """Load 256 little-endian RGB555 CLUT entries (512 bytes) from a raw file."""
    raw = open(path, "rb").read()
    if len(raw) < 512:
        raise TPageError("palette file needs at least 512 bytes")
    pal = bytearray(768)
    for i, c in enumerate(struct.unpack("<256H", raw[:512])):
        pal[3 * i:3 * i + 3] = bytes((((c) & 0x1f) << 3,
                                      ((c >> 5) & 0x1f) << 3,
                                      ((c >> 10) & 0x1f) << 3))
    return bytes(pal)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    cmd = argv[1]
    opts, args = {}, []
    i = 2
    while i < len(argv):
        if argv[i].startswith("--"):
            opts[argv[i][2:]] = argv[i + 1]
            i += 2
            continue
        args.append(argv[i])
        i += 1
    if cmd not in ("info", "page", "rects", "sheet", "overlay", "cluts") or len(args) < 1:
        print(__doc__)
        return 2
    depth = int(opts.get("depth", "8"))
    palette = load_palette(opts["palette"]) if "palette" in opts else None

    if cmd == "info":
        rc = 0
        for f in args:
            try:
                print(json.dumps(TPage(f).info()))
            except (TPageError, OSError) as e:
                print(json.dumps({"file": os.path.basename(f), "error": str(e)}))
                rc = 1
        return rc
    if cmd == "cluts":
        for f in args:
            try:
                t = TPage(f)
            except (TPageError, OSError) as e:
                print(json.dumps({"file": os.path.basename(f), "error": str(e)}))
                continue
            d = probe_cluts(t.pages[0], t.rects)
            d["file"] = os.path.basename(f)
            print(json.dumps(d))
        return 0
    t = TPage(args[0])
    if cmd == "page":
        t.render_page(0, depth, palette).save(args[1])
    elif cmd == "rects":
        for idx, size, name in t.export_rects(
                args[1], depth, palette, page=int(opts.get("page", "0")),
                scale=int(opts.get("scale", "1"))):
            if size is None:
                print("rect %02d: %s" % (idx, name))
    elif cmd == "sheet":
        t.contact_sheet(args[1], depth, palette)
    elif cmd == "overlay":
        t.overlay(args[1], depth, palette)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
