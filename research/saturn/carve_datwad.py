#!/usr/bin/env python3
"""
Carve the payloads that are identifiable inside a Saturn data-area container
(MP###_##.WAD, CROC.WAD, TEXT##.WAD, ...):

  * the contiguous tail run of SCRN blobs that ends exactly at EOF (saturn-dossier.md §2.3)
  * TEXT##.WAD payloads, which split exactly into ENEMY##.BIN + STYLE##.BIN

Everything before that tail is *not* carved: the container has no directory
(saturn-dossier.md §2.3, "N - the main blocker").

Usage:
  carve_datwad.py <file.WAD> [outdir]
  carve_datwad.py --all-tails <outdir>    # only the SCRN tails, all 389 WADs
"""
import sys, os, struct, glob, hashlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import saturn as S

SAT = os.path.join(S.SAT, "out")
OUT = S.OUT


def scrn_blobs(d):
    """All SCRN blobs in d whose size rule holds, in file order."""
    out = []
    i = 0
    while True:
        i = d.find(b"SCRN", i)
        if i < 0:
            return out
        if i + 16 <= len(d):
            A, B, C, D, E, F = struct.unpack_from(">6H", d, i + 4)
            sz = 16 + 2 * A * B + C * D
            if D == 128 and A and B and i + sz <= len(d):
                out.append((i, sz))
        i += 1


def tail_run(d):
    pos = len(d)
    run = []
    for o, sz in reversed(scrn_blobs(d)):
        if o + sz == pos:
            run.append((o, sz))
            pos = o
        else:
            break
    return list(reversed(run))


def main():
    S.require(SAT)
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if "--all-tails" in sys.argv:
        outdir = args[0]
        os.makedirs(outdir, exist_ok=True)
        n = tot = 0
        for p in sorted(glob.glob(SAT + "/*.WAD")):
            d = open(p, "rb").read()
            for k, (o, sz) in enumerate(tail_run(d)):
                nm = "%s_tail%d.bin" % (os.path.basename(p)[:-4], k)
                open(os.path.join(outdir, nm), "wb").write(d[o:o + sz])
                n += 1
                tot += sz
        print("carved %d SCRN blobs, %d bytes -> %s" % (n, tot, outdir))
        return

    wad = args[0]
    outdir = args[1] if len(args) > 1 else os.path.join(OUT, "datwad_carve")
    os.makedirs(outdir, exist_ok=True)
    d = open(wad, "rb").read()
    A, B = struct.unpack_from("<II", d, 0)
    base = os.path.basename(wad)[:-4]
    print("%s: filesize=%d  u32@0=0x%x (== size-8: %s)  u32@4=0x%x (== u32@0: %s)"
          % (base, len(d), A, A == len(d) - 8, B, B == A))
    run = tail_run(d)
    print("  SCRN tail run: %d blob(s) starting at 0x%x (data area is 0x8..0x%x)"
          % (len(run), run[0][0] if run else 0, len(d)))
    for k, (o, sz) in enumerate(run):
        body = d[o:o + sz]
        nm = os.path.join(outdir, "%s_scrn%d.bin" % (base, k))
        open(nm, "wb").write(body)
        h = hashlib.sha1(body).hexdigest()
        same = ""
        for q in glob.glob(SAT + "/*.BIN"):
            if os.path.getsize(q) == sz and hashlib.sha1(open(q, "rb").read()).hexdigest() == h:
                same = " == " + os.path.basename(q)
                break
        print("    [%d] off=0x%-8x size=%-7d -> %s%s" % (k, o, sz, os.path.basename(nm), same))
    if run:
        print("  uncarved: 0x8..0x%x (%d bytes) - no directory in the container"
              % (run[0][0], run[0][0] - 8))


if __name__ == "__main__":
    main()
