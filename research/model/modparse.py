"""Independent .MOD parser written against the on-disk bytes (no decompiler).

Layout (all little-endian), cross-checked against libcroc/mod.c:
  file   : u16 num_submodels, u16 flags
  submodel:
     u32 radius
     9 * (u16 x,u16 y,u16 z,u16 pad)              # 72 bytes bbox
     u32 num_vertices
     num_vertices * (u16 x,u16 y,u16 z,u16 pad)   # 8 bytes each, CROC_VECTOR_SIZE
     num_vertices * (u16 x,u16 y,u16 z,u16 pad)   # 8 bytes each
     u32 num_faces
     num_faces * face
     if file flags & 1 (collision):
         u16 x, u16 y, 44*(x+y) bytes skipped
  PSX face (20 bytes): 8-byte normal, 4 x u16 indices, u16 (tex_no | r,g),
     u8 (b), u8 flags
  NORMAL face (84 bytes): 64-byte material name, then the same 20 bytes.
Trailing 4 bytes of the file are a checksum, not part of the last submodel.
"""
import struct, sys, os, json

FACE_TEXTURED = 1 << 0
FACE_QUAD = 1 << 3
FACE_UV_FLIP = 1 << 4


def _parse(data, face_type):
    off = 0
    n = len(data)

    def u16():
        nonlocal off
        v = struct.unpack_from('<H', data, off)[0]; off += 2; return v

    def u32():
        nonlocal off
        v = struct.unpack_from('<I', data, off)[0]; off += 4; return v

    if n < 4:
        raise ValueError('too small')
    num_sub = u16()
    flags = u16()
    if num_sub == 0 or num_sub > 300:
        raise ValueError('bad submodel count %d' % num_sub)
    fsz = 20 if face_type == 'PSX' else 84
    subs = []
    for si in range(num_sub):
        sub = {'index': si, 'faces': []}
        sub['radius'] = u32()
        off += 9 * 8
        nv = u32()
        if nv > 65535:
            raise ValueError('bad vertex count')
        sub['num_vertices'] = nv
        off += nv * 8 * 2
        nf = u32()
        if nf > 65535:
            raise ValueError('bad face count')
        sub['num_faces'] = nf
        for fi in range(nf):
            if off + fsz > n:
                raise ValueError('face out of bounds')
            base = off + fsz - 20
            (nx, ny, nz, npad, i0, i1, i2, i3,
             w16, b18, fflags) = struct.unpack_from('<8HH2B', data, base)
            material = None
            if face_type != 'PSX':
                material = data[off:off + 64].split(b'\0')[0].decode('latin1')
            off += fsz
            sub['faces'].append({
                'normal': [nx, ny, nz, npad],
                'idx': [i0, i1, i2, i3],
                # textured: mod.c reads a u16 at face+16 (tex id) and leaves
                # face+18 unused; untextured: it reads RGB from 16,17,18.
                'w16': w16, 'b18': b18, 'flags': fflags,
                'material': material,
            })
        if flags & 1:
            x = u16(); y = u16()
            off += 44 * (x + y)
        subs.append(sub)
    return {'flags': flags, 'submodels': subs, 'parsed_bytes': off, 'size': n}


def check(m, face_type):
    for s in m['submodels']:
        nv = s['num_vertices']
        for f in s['faces']:
            nidx = 4 if f['flags'] & FACE_QUAD else 3
            for i in f['idx'][:nidx]:
                if i >= nv:
                    return False
            if face_type != 'PSX':
                if not f['material'] or not all(32 <= ord(c) < 127 for c in f['material']):
                    return False
    # a well-formed file leaves only the 4-byte trailer
    return m['size'] - m['parsed_bytes'] == 4


def parse_mod(path, face_type='AUTO'):
    data = open(path, 'rb').read()
    if face_type == 'AUTO':
        order = ('PSX', 'NORMAL')
    else:
        order = (face_type,)
    last = None
    for t in order:
        try:
            m = _parse(data, t)
            if not check(m, t):
                last = 'validation failed for type %s' % t
                continue
        except Exception as e:
            last = str(e); continue
        m['type'] = t
        m['path'] = path
        return m
    raise ValueError(last or 'unparseable')


if __name__ == '__main__':
    for p in sys.argv[1:]:
        try:
            m = parse_mod(p)
            print(os.path.basename(p), m['type'], 'subs=%d' % len(m['submodels']),
                  'bytes=%d/%d' % (m['parsed_bytes'], m['size']))
        except Exception as e:
            print(p, 'ERR', e)
