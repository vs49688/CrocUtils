#!/usr/bin/env python3
"""
Independent (pure python) re-implementation of libcroc's croc_map_read(), used to
report exactly which bytes of a map record each section occupies and whether the
record body ends with a trailing u32 checksum or with the ambient colour.

Mirrors libcroc/map_read.c (format CROC_MAP_FMT_NORMAL / _V12) for versions
12/20/21 - the only ones present in the Saturn bundle.
"""
import struct, sys, os, glob, json

MAX_STR = 255


def u8(b, o):  return b[o]
def u16(b, o): return struct.unpack_from("<H", b, o)[0]
def u32(b, o): return struct.unpack_from("<I", b, o)[0]
def s16(b, o): return struct.unpack_from("<h", b, o)[0]
def s32(b, o): return struct.unpack_from("<i", b, o)[0]


class Cur:
    def __init__(self, b):
        self.b = b
        self.o = 0
        self.trace = []

    def take(self, n, what):
        start = self.o
        self.o += n
        self.trace.append((start, n, what))
        return start

    def string(self, what):
        start = self.o
        l = u8(self.b, self.o)
        self.o += 1 + l
        self.trace.append((start, 1 + l, what))
        return self.b[start + 1:start + 1 + l].split(b"\0")[0].decode("latin-1")


def parse(b, fmt=None, trace=False):
    """Return dict with the section map, or raise ValueError."""
    c = Cur(b)
    ver = u16(b, 0)
    if ver == 12 and fmt in (None, "v12_old"):
        # Not present in the Saturn bundle; only reached when forced.
        raise ValueError("v12_old not modelled")
    c.take(2, "version")
    c.take(2, "pad")
    path = c.string("path")
    if u16(b, c.o) >= 32:      # placeholder; real check below
        pass
    ver = u16(b, 0)
    # info block
    info_off = c.take(38, "info(38)")
    name = c.string("name")
    rot = c.take(2, "start_rotation")
    ntrk = u16(b, info_off + 36)
    tsz = 14 if ver >= 21 else 10
    tracks = c.take(ntrk * tsz, "tracks[%d]*%d" % (ntrk, tsz))
    nstrat = u16(b, c.take(2, "num_strats"))
    strats = []
    for i in range(nstrat):
        if fmt == "v12":
            np = u16(b, c.take(2, "strat%d.nparam" % i))
            c.take(np * 4, "strat%d.params[%d]" % (i, np))
        else:
            c.take(32, "strat%d.params[8]" % i)
        c.take(12, "strat%d.xyz" % i)
        c.take(6, "strat%d.rot" % i)
        nm = c.string("strat%d.name" % i)
        nw = u16(b, c.take(2, "strat%d.num_waypoints" % i))
        c.take(nw * 16, "strat%d.waypoints[%d]" % (i, nw))
        strats.append(nm)
    ndoor = u16(b, c.take(2, "num_doors"))
    doors = c.take(ndoor * 14, "doors[%d]*14" % ndoor)
    npl = u16(b, c.take(2, "num_point_lights"))
    c.take(npl * 24, "point_lights[%d]*24" % npl)
    c.take(36, "direct_lights[3]*12")
    amb = c.take(4, "ambient_colour")
    end_nock = c.o
    tail = None
    if c.o + 4 <= len(b):
        tail = u32(b, c.take(4, "trailing u32"))
    return {"version": ver, "path": path, "name": name, "ntrk": ntrk,
            "nstrat": nstrat, "ndoor": ndoor, "npl": npl,
            "end": c.o, "end_nock": end_nock, "len": len(b), "tail": tail,
            "ambient": b[amb:amb + 4].hex(), "trace": c.trace}


def parse_auto(b):
    """Try NORMAL then V12 strat layout, like croc_map_read()'s fallback."""
    try:
        r = parse(b, "normal")
        if r["end"] == len(b) or r["end"] == len(b) - 4:
            return r
    except Exception:
        r = None
    try:
        r2 = parse(b, "v12")
        return r2
    except Exception:
        if r is not None:
            return r
        raise


def records(path, hlen):
    d = open(path, "rb").read()
    total = u32(d, 0)
    pos = hlen
    while pos + 8 <= hlen + total:
        size = u32(d, pos)
        yield pos, d[pos + 4:pos + 4 + size]
        pos += size + 8


if __name__ == "__main__":
    name = sys.argv[1] if len(sys.argv) > 1 else "MPLOAD10.WAD"
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import saturn as S
    S.require(S.SAT, S.PSX)
    for path, hlen in ((os.path.join(S.SAT, "out", "MPLOAD10.WAD"), 8),
                       (os.path.join(S.PSX, "out", "MAP10.WAD"), 4)):
        print("==", os.path.basename(path))
        for i, (off, b) in enumerate(records(path, hlen)):
            try:
                r = parse_auto(b)
            except Exception as e:
                print("  rec%d off=0x%-5x len=%-6d NOT A MAP (%s) first8=%s" % (i, off, len(b), e, b[:8].hex(" ")))
                continue
            print("  rec%d off=0x%-5x len=%-6d ver=%-3d end=%-6d end-4=%-6d tail=%s ntrk=%-4d nstrat=%-3d ndoor=%-2d npl=%-2d %s"
                  % (i, off, len(b), r["version"], r["end"], r["end_nock"],
                     "%08x" % r["tail"] if r["tail"] is not None else "-",
                     r["ntrk"], r["nstrat"], r["ndoor"], r["npl"], r["path"]))
