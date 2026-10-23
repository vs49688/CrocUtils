#!/usr/bin/env python3
"""
Extract every map from the Saturn MPLOAD##.WAD containers and the 10 standalone
Saturn .MAP files, and from the PSX MAP##.WAD containers, then run the existing
croctool map reader over all of them.

Usage: extract_maps.py [--ct PATH] [--run]
"""
import sys, os, glob, struct, subprocess, json, collections

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import saturn as S

SAT = S.SAT
PSX = S.PSX
OUT = S.OUT
CT = os.environ.get("CROCTOOL") or "croctool"


def rd(p):
    with open(p, "rb") as f:
        return f.read()


def map_records(path, hlen):
    """Yield (offset_of_size_field, size, body)."""
    d = rd(path)
    total = struct.unpack_from("<I", d, 0)[0]
    pos = hlen
    while pos + 8 <= hlen + total:
        size = struct.unpack_from("<I", d, pos)[0]
        if pos + 8 + size > hlen + total:
            raise ValueError("%s: record @0x%x size %d overruns" % (path, pos, size))
        yield pos, size, d[pos + 4:pos + 4 + size]
        pos += size + 8


def mappath(body):
    ln = body[4]
    return body[5:5 + ln].split(b"\0")[0].decode("latin-1")


def dump_side(srcs_map_wads, hlen, outdir, tag):
    os.makedirs(outdir, exist_ok=True)
    n = 0
    for wad in srcs_map_wads:
        base = os.path.splitext(os.path.basename(wad))[0]
        for i, (off, size, body) in enumerate(map_records(wad, hlen)):
            nm = "%s_%02d" % (base, i)
            with open(os.path.join(outdir, nm + ".rec"), "wb") as f:
                f.write(struct.pack("<I", size) + body)   # [size][body] = what the reader wants
            n += 1
    return n


def main():
    S.require(SAT, PSX)
    run = "--run" in sys.argv
    satdir = os.path.join(OUT, "maps_sat")
    psxdir = os.path.join(OUT, "maps_psx")
    n1 = dump_side(sorted(glob.glob(SAT + "/out/MPLOAD*.WAD")), 8, satdir, "sat")
    n2 = dump_side(sorted(glob.glob(PSX + "/out/MAP*.WAD")), 4, psxdir, "psx")
    # standalone Saturn .MAP files: whole file is a valid reader stream
    for p in sorted(glob.glob(SAT + "/out/*.MAP")):
        with open(os.path.join(satdir, os.path.basename(p)[:-4] + "_standalone.rec"), "wb") as f:
            f.write(rd(p))
        n1 += 1
    print("extracted: saturn %d records, psx %d records" % (n1, n2))

    if not run:
        return
    for d in (satdir, psxdir):
        ok = bad = 0
        fails = collections.Counter()
        for p in sorted(glob.glob(d + "/*.rec")):
            r = subprocess.run([CT, "map", "decompile", p, "-"], capture_output=True)
            if r.returncode == 0 and r.stdout.strip().startswith(b"{"):
                ok += 1
            else:
                bad += 1
                fails[(r.returncode, r.stderr.decode()[:160].strip())] += 1
        print("%-40s parsed %d, failed %d" % (os.path.basename(d), ok, bad))
        for k, v in fails.most_common(5):
            print("   rc=%s %-100s x%d" % (k[0], k[1], v))


if __name__ == "__main__":
    main()
