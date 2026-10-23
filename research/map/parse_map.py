#!/usr/bin/env python3
"""
parse_map.py -- reference/throwaway parser for Croc .MAP versions 4..9.

Implements the on-disk layout derived in map-v4-v9.md (same directory).
Everything here is expressed as on-disk facts: byte offsets, widths, byte order.

Usage:
    python3 parse_map.py <dir-or-file> [...] [--json] [--verbose]

Exit status is 0 if every input file parsed to a consistent end of file,
1 otherwise.  Never writes to the parsed files.
"""
import sys, os, glob, struct, json, collections

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
RESEARCH = os.environ.get('RESEARCH') or os.path.join(ROOT, 'result')

# ---------------------------------------------------------------------------
# Per-version framing table.
#
#   block_size   size of the fixed info block that follows the map-path string
#   ntrk_off     offset of the u16 track count inside that block
#   preamble     bytes between the map-NAME string and the first track record
#   door_size    bytes per door record
#
# Verified in map-v4-v9.md.  Entries marked (?) are not confirmed.
# ---------------------------------------------------------------------------
VERSIONS = {
    4: dict(block_size=32, ntrk_off=30, preamble=90, door_size=14, confirmed=False),
    5: dict(block_size=32, ntrk_off=30, preamble=90, door_size=14, confirmed=False),
    6: dict(block_size=36, ntrk_off=34, preamble=90, door_size=14, confirmed=False),
    7: dict(block_size=38, ntrk_off=36, preamble=90, door_size=12, confirmed=True),
    8: dict(block_size=38, ntrk_off=36, preamble=90, door_size=14, confirmed=True),
    9: dict(block_size=38, ntrk_off=36, preamble=90, door_size=32, confirmed=True),
}

TRACK_SIZE       = 10
WAYPOINT_SIZE    = 16
STRAT_FIXED_SIZE = 18      # x,y,z as x16.16 (12) + xr,yr,zr as x4.12 (6)
MAX_PARAMS       = 8
CHECKSUM_SIZE    = 4
MAX_STRATS       = 64
MAX_WAYPOINTS    = 64
MAX_DOORS        = 32
MAX_TRACKS       = 4096
STYLE_MAX        = 25      # CROC_MAP_STYLE_MAX
EFFECT_MAX       = 16      # CROC_MAP_EFFECT_MAX
AMBIENCE_MAX     = 23      # CROC_MAP_AMBI_MAX

# The 70 bytes between the 20-byte start record and the first track record.
# Two variants are observed; see the spec.  Not interpreted.
def _gap_default():
    """70-byte preamble block observed in 169 of 187 v7/v8/v9 maps."""
    b = bytearray(70)
    for o in (7, 17, 25, 35, 43, 53, 61):
        b[o] = 0x80
    return bytes(b)


GAP_VARIANTS = {
    'default': _gap_default(),
    'zero':    bytes(70),
}


class MapError(Exception):
    pass


class Reader:
    def __init__(self, data, fname):
        self.d = data
        self.n = len(data)
        self.fname = fname
        self.warnings = []

    def need(self, off, size, what):
        if off < 0 or off + size > self.n:
            raise MapError("truncated file: %s needs bytes %d..%d of %d"
                           % (what, off, off + size, self.n))

    def u16(self, off):
        self.need(off, 2, 'u16')
        return struct.unpack_from('<H', self.d, off)[0]

    def s16(self, off):
        self.need(off, 2, 's16')
        return struct.unpack_from('<h', self.d, off)[0]

    def u32(self, off):
        self.need(off, 4, 'u32')
        return struct.unpack_from('<I', self.d, off)[0]

    def s32(self, off):
        self.need(off, 4, 's32')
        return struct.unpack_from('<i', self.d, off)[0]

    def mapstring(self, off, what):
        """u8 length, then that many bytes.

        The length is a count of BYTES ON DISK, not necessarily of characters:
        the published format note ("Filename length, including trailing 00h, if
        any") and the modern PC corpus show that a writer may include a
        terminating 0x00 inside the count (209 of 475 files in
        resources/maps/map/pc).  None of the 218 techdemo files nor the 267
        v12_old files does, but one trailing 0x00 is stripped defensively.
        """
        self.need(off, 1, what + ' length')
        ln = self.d[off]
        self.need(off + 1, ln, what)
        raw = self.d[off + 1:off + 1 + ln]
        if raw.endswith(b'\x00'):
            raw = raw[:-1]
        if any(c < 0x20 or c > 0x7e for c in raw):
            self.warnings.append("%s @%d contains non-printable bytes" % (what, off))
        return raw.decode('latin1'), off + 1 + ln


def parse_file(path):
    data = open(path, 'rb').read()
    r = Reader(data, path)
    out = {'file': os.path.basename(path), 'size': len(data)}

    # ---- file header ------------------------------------------------------
    # +0 u16 version, then a length-prefixed map-path string.
    version = r.u16(0)
    out['version'] = version
    if version not in VERSIONS:
        raise MapError("unsupported version %d" % version)
    lay = VERSIONS[version]
    out['layout_confirmed'] = lay['confirmed']

    out['path'], off = r.mapstring(2, 'path')

    # ---- fixed info block -------------------------------------------------
    blk = off
    out['block_offset'] = blk
    r.need(blk, lay['block_size'], 'info block')
    if lay['block_size'] == 38:
        out['num_waypoints_decl'] = r.u16(blk + 0)
        f = 2
    else:
        out['num_waypoints_decl'] = None
        f = 0
    out['width']      = r.u16(blk + f + 0)
    out['height']     = r.u16(blk + f + 2)
    out['depth']      = r.u16(blk + f + 4)
    out['style']      = r.u16(blk + f + 6)
    out['flags']      = r.u32(blk + f + 8)
    out['cd_track']   = r.u32(blk + f + 12)
    out['background'] = r.u32(blk + f + 16)
    out['effect']     = r.u32(blk + f + 20)
    out['wait']       = r.u32(blk + f + 24)
    if lay['block_size'] >= 36:
        out['ambience'] = r.u32(blk + f + 28)
        pad_off = blk + f + 32
    else:
        out['ambience'] = None
        pad_off = blk + f + 28
    out['pad_raw'] = r.u16(pad_off)
    num_tracks = r.u16(blk + lay['ntrk_off'])
    out['num_tracks'] = num_tracks

    if out['style'] >= STYLE_MAX:
        raise MapError("style %d out of range" % out['style'])
    if out['effect'] >= EFFECT_MAX:
        raise MapError("effect %d out of range" % out['effect'])
    if out['ambience'] is not None and out['ambience'] >= AMBIENCE_MAX:
        raise MapError("ambience %d out of range" % out['ambience'])
    if num_tracks > MAX_TRACKS:
        raise MapError("num_tracks %d implausible" % num_tracks)

    # ---- map name ---------------------------------------------------------
    out['name'], off = r.mapstring(blk + lay['block_size'], 'name')

    # ---- preamble: 20-byte start record + 70-byte gap ---------------------
    start = off
    r.need(start, 20, 'start record')
    out['start_pos'] = [r.s32(start + 0) / 65536.0,
                        r.s32(start + 4) / 65536.0,
                        r.s32(start + 8) / 65536.0]
    out['start_tail'] = [r.u16(start + 12), r.u16(start + 14),
                         r.u16(start + 16), r.u16(start + 18)]
    gap = data[start + 20:start + 90]
    out['gap'] = 'default' if gap == GAP_VARIANTS['default'] else \
                 ('zero' if gap == GAP_VARIANTS['zero'] else 'other')
    if out['gap'] == 'other':
        r.warnings.append("preamble gap is neither of the two known variants")
    if len(gap) != 70:
        raise MapError("preamble gap truncated")

    # ---- tracks -----------------------------------------------------------
    off = start + lay['preamble']
    tracks = []
    oor = [0, 0, 0]
    for i in range(num_tracks):
        r.need(off, TRACK_SIZE, 'track %d' % i)
        t = dict(x=r.u16(off + 0), y=r.u16(off + 2), z=r.u16(off + 4),
                 yr=r.s16(off + 6), index=r.u16(off + 8))
        if t['x'] >= out['width']:
            oor[0] += 1
        if t['y'] >= out['height']:
            oor[1] += 1
        if t['z'] >= out['depth']:
            oor[2] += 1
        tracks.append(t)
        off += TRACK_SIZE
    out['tracks'] = tracks
    out['tracks_out_of_range'] = oor
    if any(oor):
        r.warnings.append("%d/%d/%d tracks outside width/height/depth" % tuple(oor))

    # ---- strats -----------------------------------------------------------
    num_strats = r.u16(off); off += 2
    out['num_strats'] = num_strats
    if num_strats > MAX_STRATS:
        raise MapError("num_strats %d implausible (offset %d)" % (num_strats, off - 2))
    strats = []
    for i in range(num_strats):
        npar = r.u16(off); off += 2
        if npar > MAX_PARAMS:
            raise MapError("strat %d: %d params (offset %d)" % (i, npar, off - 2))
        params = [r.u32(off + 4 * p) for p in range(npar)]
        off += 4 * npar
        s = dict(params=params,
                 x=r.s32(off + 0) / 65536.0,
                 y=r.s32(off + 4) / 65536.0,
                 z=r.s32(off + 8) / 65536.0,
                 xr=r.s16(off + 12) / 4096.0,
                 yr=r.s16(off + 14) / 4096.0,
                 zr=r.s16(off + 16) / 4096.0)
        off += STRAT_FIXED_SIZE
        s['name'], off = r.mapstring(off, 'strat %d name' % i)
        if not s['name']:
            raise MapError("strat %d has an empty name (offset %d)" % (i, off))
        nwp = r.u16(off); off += 2
        if nwp > MAX_WAYPOINTS:
            raise MapError("strat %d: %d waypoints (offset %d)" % (i, nwp, off - 2))
        wps = []
        for w in range(nwp):
            r.need(off, WAYPOINT_SIZE, 'waypoint')
            wps.append([r.s32(off + 0) / 65536.0,
                        r.s32(off + 4) / 65536.0,
                        r.s32(off + 8) / 65536.0,
                        r.u32(off + 12)])
            off += WAYPOINT_SIZE
        s['waypoints'] = wps
        strats.append(s)
    out['strats'] = strats

    # ---- doors ------------------------------------------------------------
    num_doors = r.u16(off); off += 2
    out['num_doors'] = num_doors
    if num_doors > MAX_DOORS:
        raise MapError("num_doors %d implausible (offset %d)" % (num_doors, off - 2))
    doors = []
    for i in range(num_doors):
        r.need(off, lay['door_size'], 'door %d' % i)
        d = dict(x=r.u16(off + 0), y=r.u16(off + 2), z=r.u16(off + 4),
                 level=r.u16(off + 6), sublevel=r.u16(off + 8),
                 flags=r.u16(off + 10))
        if lay['door_size'] >= 14:
            d['id'] = r.u16(off + 12)
        if lay['door_size'] > 14:
            d['extra'] = data[off + 14:off + lay['door_size']].hex(' ')
        doors.append(d)
        off += lay['door_size']
    out['doors'] = doors

    # ---- no lights / ambient colour section in v4..v9 ---------------------
    out['tracks_end'] = None

    # ---- trailing checksum ------------------------------------------------
    if off + CHECKSUM_SIZE != len(data):
        raise MapError("end of file mismatch: parsed %d of %d bytes (%+d)"
                       % (off, len(data) - CHECKSUM_SIZE, len(data) - CHECKSUM_SIZE - off))
    stored = r.u32(off)
    computed = sum(data[:off]) & 0xFFFFFFFF
    out['checksum'] = {'stored': stored, 'computed': computed,
                       'ok': stored == computed}
    if stored != computed:
        raise MapError("checksum 0x%08x != byte-sum 0x%08x" % (stored, computed))

    out['ok'] = True
    out['warnings'] = r.warnings
    return out


def main(argv):
    as_json = '--json' in argv
    verbose = '-v' in argv or '--verbose' in argv
    args = [a for a in argv[1:] if not a.startswith('-')]
    if not args:
        args = [os.path.join(RESEARCH, 'techdemo', 'out')]
        if not os.path.isdir(args[0]):
            sys.exit("%s: no extracted tree; run `nix build "
                     ".#legacyPackages.x86_64-linux.research` or set RESEARCH" % args[0])
    files = []
    for a in args:
        if os.path.isdir(a):
            files += sorted(glob.glob(os.path.join(a, '*.MAP')))
        else:
            files.append(a)
    files = [f for f in files if os.path.basename(f).upper().endswith('.MAP')]

    results, failures = [], []
    per_version = collections.Counter()
    ok_version = collections.Counter()
    gapv = collections.Counter()
    for f in files:
        try:
            res = parse_file(f)
            results.append(res)
            per_version[res['version']] += 1
            ok_version[res['version']] += 1
            gapv[(res['version'], res['gap'])] += 1
        except (MapError, struct.error) as e:
            try:
                v = struct.unpack_from('<H', open(f, 'rb').read(2))[0]
            except Exception:
                v = None
            per_version[v] += 1
            failures.append({'file': os.path.basename(f), 'version': v, 'error': str(e)})

    if as_json:
        print(json.dumps({'parsed': results, 'failures': failures}, indent=1))
        return 0 if not failures else 1

    print("parsed %d/%d files to an exact end of file" % (len(results), len(files)))
    for v in sorted(k for k in per_version if k is not None):
        print("  v%-2d  %3d/%3d" % (v, ok_version[v], per_version[v]))
    print("preamble-gap variants:", dict(gapv))
    oor_files = sum(1 for r in results if any(r['tracks_out_of_range']))
    oor_x = sum(r['tracks_out_of_range'][0] for r in results)
    oor_y = sum(r['tracks_out_of_range'][1] for r in results)
    oor_z = sum(r['tracks_out_of_range'][2] for r in results)
    ntrk = sum(r['num_tracks'] for r in results)
    if ntrk:
        print("track coords outside (width,height,depth): x=%d y=%d z=%d of %d records;"
              " %d files affected" % (oor_x, oor_y, oor_z, ntrk, oor_files))
    other = collections.Counter()
    for r in results:
        for w in r['warnings']:
            if 'outside width/height/depth' in w:
                continue
            other[w] += 1
    if other:
        print("other warnings:", dict(other))
    if failures:
        print("\nfailures:")
        for f in failures:
            print("  %-16s v%-3s %s" % (f['file'], f['version'], f['error']))
    if verbose:
        for r in results:
            print("%-14s v%d %-16s %-20s %dx%dx%d tracks=%d strats=%d doors=%d gap=%s"
                  % (r['file'], r['version'], r['path'], r['name'],
                     r['width'], r['height'], r['depth'], r['num_tracks'],
                     r['num_strats'], r['num_doors'], r['gap']))
    return 0 if not failures else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
