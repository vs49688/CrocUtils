"""Independent PSX tpage reader + renderer, written against the bytes.

Retail layout (verified arithmetically against the file size):
  +0   u32  size - 8          (131865 - 8 = 131857 = 0x20311)
  +4   u16  type       = 5
  +6   u8   num_extra  = 3
  +7   6 bytes extra   (3 x u16 = f8f8 f8f8 f8f8)
  +13  u16  num_rects  = 64
  +15  u16  num_pages  = 1
  +17  u16  unknown    = 0
  +19  u16  num_anims  = 0
  +21  64 rects of 12 bytes:
         u16 x, u16 y, u8 bl[2], u8 br[2], u8 tl[2], u8 tr[2]
  +789 0x20000-byte texture page
  +131861 u32 checksum

The page is 512x256 at 8bpp (0x20000 bytes). The first 512 bytes are a
256-entry little-endian BGR555 palette; the texture area is everything after
it, and rect UVs are relative to that area (u in halfwords = 2 pixels,
v in rows = 1 pixel).
"""
import struct, sys, os

RS = 12
HDR = 21
PAGE_OFF = HDR + 64 * RS     # 789
PAGE_SIZE = 0x20000
PAGE_W, PAGE_H = 512, 256


def parse(path):
    d = open(path, 'rb').read()
    size_m8, = struct.unpack_from('<I', d, 0)
    typ, = struct.unpack_from('<H', d, 4)
    nex = d[6]
    extra = d[7:7 + 2 * nex]
    nrect, npages, unk = struct.unpack_from('<3H', d, 13)
    nanims, = struct.unpack_from('<H', d, 19)
    rects = []
    for i in range(nrect):
        o = HDR + i * RS
        x, y = struct.unpack_from('<HH', d, o)
        bl, br, tl, tr = d[o + 4:o + 6], d[o + 6:o + 8], d[o + 8:o + 10], d[o + 10:o + 12]
        rects.append({'i': i, 'x': x, 'y': y, 'bl': tuple(bl), 'br': tuple(br),
                      'tl': tuple(tl), 'tr': tuple(tr)})
    r = {
        'size_m8': size_m8, 'type': typ, 'num_extra': nex, 'extra': extra.hex(),
        'num_rects': nrect, 'num_pages': npages, 'unknown': unk, 'num_anims': nanims,
        'rects': rects, 'rects_off': HDR, 'page_off': PAGE_OFF,
        'page': d[PAGE_OFF:PAGE_OFF + PAGE_SIZE],
        'checksum': struct.unpack_from('<I', d, PAGE_OFF + PAGE_SIZE)[0],
        'filesize': len(d),
    }
    r['size_ok'] = (size_m8 == len(d) - 8)
    r['arith_ok'] = (PAGE_OFF + PAGE_SIZE + 4 == len(d))
    return r


def bgr555_to_rgb(v):
    r = (v & 0x1f) << 3
    g = ((v >> 5) & 0x1f) << 3
    b = ((v >> 10) & 0x1f) << 3
    return (r | (r >> 5), g | (g >> 5), b | (b >> 5))


def palette(tp):
    return [bgr555_to_rgb(struct.unpack_from('<H', tp['page'], 2 * i)[0]) for i in range(256)]


def rect_stats(tp, i):
    """Geometry checks for one rect; independent of any palette."""
    r = tp['rects'][i]
    u0, v0 = r['bl']
    u1, v1 = r['br'][0], r['tl'][1]
    ok_inv = (r['bl'][0] == r['tl'][0] and r['bl'][1] == r['br'][1] and
              r['br'][0] == r['tr'][0] and r['tl'][1] == r['tr'][1])
    w = (u1 - u0 + 1) * 2
    h = v1 - v0 + 1
    x0 = u0 * 2
    y0 = v0 + 1               # +1: skip the palette row
    in_range = (u1 < PAGE_W // 2 and v0 < PAGE_H - 1 and v1 < PAGE_H - 1)
    return {'index': i, 'u': (u0, u1), 'v': (v0, v1), 'w': w, 'h': h,
            'x0': x0, 'y0': y0, 'invariants': ok_inv,
            'nondegenerate': (w > 0 and h > 0 and in_range), 'in_range': in_range}


def render_page(tp, path, grid=False):
    from PIL import Image, ImageDraw
    pal = palette(tp)
    im = Image.new('RGB', (PAGE_W, PAGE_H))
    px = im.load()
    pg = tp['page']
    for yy in range(PAGE_H):
        row = yy * PAGE_W
        for xx in range(PAGE_W):
            px[xx, yy] = pal[pg[row + xx]]
    if grid:
        dr = ImageDraw.Draw(im)
        for s in tp['rects']:
            st = rect_stats(tp, s['i'])
            if not st['nondegenerate']:
                continue
            dr.rectangle([st['x0'], st['y0'], st['x0'] + st['w'] - 1, st['y0'] + st['h'] - 1],
                         outline=(255, 0, 255))
    im.save(path)
    return im


def render_rect(tp, i, scale=1):
    from PIL import Image
    st = rect_stats(tp, i)
    pal = palette(tp)
    im = Image.new('RGB', (max(1, st['w']), max(1, st['h'])))
    px = im.load()
    pg = tp['page']
    for yy in range(st['h']):
        for xx in range(st['w']):
            X, Y = st['x0'] + xx, st['y0'] + yy
            if X < PAGE_W and Y < PAGE_H:
                px[xx, yy] = pal[pg[Y * PAGE_W + X]]
    if scale != 1:
        im = im.resize((im.width * scale, im.height * scale), Image.NEAREST)
    return im


def render_sheet(tp, path, cols=8, label=True):
    from PIL import Image, ImageDraw
    cell_w = max(rect_stats(tp, i)['w'] for i in range(tp['num_rects']))
    cell_h = max(rect_stats(tp, i)['h'] for i in range(tp['num_rects']))
    rows = (tp['num_rects'] + cols - 1) // cols
    pad = 10
    sheet = Image.new('RGB', (cols * (cell_w + pad) + pad, rows * (cell_h + pad + 10) + pad), (32, 32, 32))
    dr = ImageDraw.Draw(sheet)
    for i in range(tp['num_rects']):
        st = rect_stats(tp, i)
        im = render_rect(tp, i)
        cx = pad + (i % cols) * (cell_w + pad)
        cy = pad + (i // cols) * (cell_h + pad + 10)
        sheet.paste(im, (cx, cy))
        dr.text((cx, cy + cell_h + 1), '%d %dx%d' % (i, st['w'], st['h']), fill=(200, 200, 200))
        dr.rectangle([cx - 1, cy - 1, cx + st['w'], cy + st['h']], outline=(90, 90, 90))
    sheet.save(path)
    return sheet


if __name__ == '__main__':
    tp = parse(sys.argv[1])
    print({k: v for k, v in tp.items() if k not in ('rects', 'page')})
    bad = [i for i in range(tp['num_rects']) if not rect_stats(tp, i)['nondegenerate']]
    print('rects total', tp['num_rects'], 'degenerate/out-of-range indices', bad)
    tot = sum(rect_stats(tp, i)['w'] * rect_stats(tp, i)['h'] for i in range(tp['num_rects']))
    print('sum of rect areas', tot, 'of texture area', PAGE_W * (PAGE_H - 1))
