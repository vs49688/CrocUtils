#!/usr/bin/env python3
"""
Classify the 145 standalone .BIN files of the Saturn bundle and write a CSV.

Families (see saturn-dossier.md):
  SCRN   - 4-byte magic "SCRN", big-endian u16 fields, size = 16 + 2*A*B + C*D
  BANK   - Saturn texture/pattern bank (no magic): u32 be count, u32 be field2,
           then big-endian 16-bit data (RGB555 palettes, 128-byte 8x8 16bpp cells)
  FONT   - 4-byte magic "256P"
  RECORD - [u32 le size][payload][u32 le checksum] wrapper (STRUN.BIN)
Usage: classify_bins.py [out.csv]
"""
import glob, os, sys, struct, hashlib, collections

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import saturn as S

SAT = os.path.join(S.SAT, "out")
OUT = S.OUT


def classify(p):
    d = open(p, "rb").read()
    n = os.path.basename(p)
    if d[:4] == b"SCRN":
        A, B, C, D, E, F = struct.unpack_from(">6H", d, 4)
        ok = (16 + 2 * A * B + C * D) == len(d)
        return ("SCRN", ok, "A=%d B=%d C=%d D=%d E=%d F=%d" % (A, B, C, D, E, F))
    if d[:4] == b"256P":
        v = struct.unpack_from(">I", d, 4)[0]
        return ("FONT", True, "magic=256P be32@4=%d(0x%x)" % (v, v))
    if n.upper().startswith("STRUN"):
        size, ck = struct.unpack_from("<II", d, 0)[0], struct.unpack_from("<I", d, len(d) - 4)[0]
        return ("RECORD", size + 8 == len(d),
                "size=%d payload%d+8 payload_head=%r ck=%08x" % (size, len(d), d[4:16], ck))
    v0, v1 = struct.unpack_from(">II", d, 0)
    return ("BANK", v0 < 0x10000, "be32@0=%d be32@4=0x%08x" % (v0, v1))


def main():
    S.require(SAT)
    rows = []
    fam = collections.Counter()
    for p in sorted(glob.glob(os.path.join(SAT, "*.BIN"))):
        f, ok, detail = classify(p)
        fam[f] += 1
        rows.append((os.path.basename(p), os.path.getsize(p), f, "ok" if ok else "BAD", detail,
                     hashlib.sha1(open(p, "rb").read()).hexdigest()[:12]))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(OUT, "bins.csv")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w") as f:
        f.write("name,size,family,check,detail,sha1_12\n")
        for r in rows:
            f.write("%s,%d,%s,%s,\"%s\",%s\n" % r)
    print("families:", dict(fam), "total", len(rows), "->", out)
    bad = [r for r in rows if r[3] == "BAD"]
    print("failed self-check:", bad)


if __name__ == "__main__":
    main()
