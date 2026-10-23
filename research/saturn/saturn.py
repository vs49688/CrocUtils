#!/usr/bin/env python3
"""
Saturn/PSX Croc data probes. Read-only; writes only under this directory.

Subcommands
-----------
  dir        parse CROCFILE.DIR / STRAT.DIR (big-endian variant)
  mapwad     walk MPLOAD##.WAD (Saturn) / MAP##.WAD (PSX) map containers
  maps       extract every map from a set of map containers (to out/maps/)
  datwad     walk the MP###_##.WAD / CROC.WAD "data area" containers
  bin        classify the standalone .BIN files
"""
import sys, os, struct, json, glob, hashlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))

# Inputs are the extracted trees built from the pinned images
# (`nix build .#legacyPackages.x86_64-linux.research`), reached through ./result
# unless RESEARCH says otherwise.  Outputs are writable and git-ignored:
# research/work by default, or WORK.
RESEARCH = os.environ.get("RESEARCH") or os.path.join(ROOT, "result")
WORK = os.environ.get("WORK") or os.path.join(ROOT, "research", "work")

SAT = os.path.join(RESEARCH, "saturnj")
PSX = os.path.join(RESEARCH, "slus")
OUT = os.path.join(WORK, "saturn")


def require(*paths):
    """Exit with how to produce the trees, rather than reading an empty tree."""
    for p in paths:
        if not os.path.isdir(p):
            sys.exit("%s: no extracted tree; run `nix build "
                     ".#legacyPackages.x86_64-linux.research` or set RESEARCH" % p)


def rd(path):
    with open(path, "rb") as f:
        return f.read()


def bsum(b, start=0, end=None):
    return sum(b[start:end]) & 0xFFFFFFFF


# ---------------------------------------------------------------- directory
def dir_parse(path):
    """CROCFILE.DIR / STRAT.DIR: u32 be count; count * 24-byte entries; u32 ck."""
    d = rd(path)
    n = struct.unpack_from(">I", d, 0)[0]
    res = {"path": path, "filesize": len(d), "count": n, "entries": []}
    if 4 + n * 24 > len(d):
        res["error"] = "count %d needs %d bytes, file is %d" % (n, 4 + n * 24, len(d))
        return res
    for i in range(n):
        o = 4 + i * 24
        name = d[o:o + 12].split(b"\0")[0].decode("latin-1")
        sr, off, usage = struct.unpack_from(">III", d, o + 12)
        res["entries"].append({"i": i, "name": name, "size": sr & 0xFFFFFF,
                               "restart": sr >> 24, "offset": off, "usage": usage,
                               "off_field_at": o + 16})
    res["trailer"] = struct.unpack_from(">I", d, 4 + n * 24)[0] if len(d) >= 8 + n * 24 else None
    res["trailer_le"] = struct.unpack_from("<I", d, 4 + n * 24)[0] if len(d) >= 8 + n * 24 else None
    res["computed"] = bsum(d, 0, 4 + n * 24)
    res["trailer_ok"] = res["trailer"] == res["computed"] or res["trailer_le"] == res["computed"]
    res["surplus"] = len(d) - (4 + n * 24)
    return res


# ------------------------------------------------------------ map container
def mapwad_parse(path, hlen):
    """[u32 payload(n times)][rec: u32 size, data[size], u32 ck][u32 file ck (PSX only)]

    hlen is the number of leading size dwords: 4 for PSX MAP##.WAD,
    8 for Saturn MPLOAD##.WAD (payload length is repeated).
    """
    d = rd(path)
    A = struct.unpack_from("<I", d, 0)[0]
    B = struct.unpack_from("<I", d, 4)[0] if hlen == 8 else None
    res = {"path": path, "filesize": len(d), "hlen": hlen, "A": A, "B": B,
           "recs": [], "errors": []}
    pos, i = hlen, 0
    while pos + 8 <= hlen + A:
        size = struct.unpack_from("<I", d, pos)[0]
        if pos + 8 + size > hlen + A:
            res["errors"].append("rec %d @0x%x size %d overruns payload (%d left)"
                                 % (i, pos, size, hlen + A - pos))
            break
        body = d[pos + 4:pos + 4 + size]
        ck = struct.unpack_from("<I", d, pos + 4 + size)[0]
        res["recs"].append({"i": i, "off": pos, "size": size, "ck": ck,
                            "ck_calc": (bsum(body) + bsum(d, pos, pos + 4)) & 0xFFFFFFFF,
                            "first8": body[:8].hex()})
        pos += size + 8
        i += 1
    res["payload_end"] = pos
    res["hdr_ok"] = (pos == hlen + A)
    res["tail"] = d[pos:].hex()
    if len(d) - pos == 4:
        res["tail_u32"] = struct.unpack_from("<I", d, pos)[0]
        res["tail_ok"] = res["tail_u32"] == bsum(d, 0, pos)
    return res


# ----------------------------------------------------------- data container
def datwad_parse(path):
    """MP###_##.WAD / CROC.WAD: [u32 filesize-8][u32 spu_off-8][data area ...]"""
    d = rd(path)
    A, B = struct.unpack_from("<II", d, 0)
    res = {"path": path, "filesize": len(d), "A": A, "B": B,
           "A_is_size8": A == len(d) - 8, "spu_off": B + 8,
           "spu_len": (len(d) - (B + 8)) if B + 8 <= len(d) else None}
    return res


# ------------------------------------------------------------------ command
def cmd_dir(argv):
    for p in argv:
        r = dir_parse(p)
        print("== %s count=%d filesize=%d surplus=%d trailer=%s(0x%x) computed=0x%x %s"
              % (os.path.basename(p), r["count"], r["filesize"], r["surplus"],
                 r["trailer"], r["trailer"] or 0, r["computed"],
                 "OK" if r["trailer_ok"] else "MISMATCH"))
        if r.get("error"):
            print("   ! " + r["error"])
        for e in r["entries"][:8]:
            print("   %3d %-12s size=%-8d restart=%-2d offset=%-8d usage=%d"
                  % (e["i"], e["name"], e["size"], e["restart"], e["offset"], e["usage"]))
        if len(r["entries"]) > 8:
            print("   ... %d more; last: %s" % (len(r["entries"]) - 8, r["entries"][-1]))


def cmd_mapwad(argv):
    for p in argv:
        hlen = 8 if os.path.basename(p).upper().startswith("MPLOAD") else 4
        r = mapwad_parse(p, hlen)
        print("== %-16s size=%-8d hlen=%d A=%-8d B=%-8s recs=%d end=0x%x hdr_ok=%s tail=%s%s"
              % (os.path.basename(p), r["filesize"], hlen, r["A"], r["B"],
                 len(r["recs"]), r["payload_end"], r["hdr_ok"], r["tail"],
                 " ck_ok" if r.get("tail_ok") else ""))
        for e in r["recs"]:
            print("   rec%02d off=0x%-6x size=%-6d ck=%08x calc=%08x %s first8=%s"
                  % (e["i"], e["off"], e["size"], e["ck"], e["ck_calc"],
                     "OK " if e["ck"] == e["ck_calc"] else "BAD", e["first8"]))
        for x in r["errors"]:
            print("   ! " + x)


if __name__ == "__main__":
    require(SAT, PSX)
    cmd = sys.argv[1]
    {"dir": cmd_dir, "mapwad": cmd_mapwad}[cmd](sys.argv[2:])
