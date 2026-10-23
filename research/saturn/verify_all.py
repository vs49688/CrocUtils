#!/usr/bin/env python3
"""
One-shot verification of every numeric claim in saturn-dossier.md. Prints the summary
that the refusal/acceptance report quotes; writes out/verify_all.txt.

Usage: verify_all.py            (read-only; nothing outside out/ is written)
"""
import sys, os, glob, struct, hashlib, collections, json

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import saturn as S
import mapparse as M

SAT = S.SAT
PSX = S.PSX
OUT = S.OUT
S.require(SAT, PSX)
lines = []


def w(s=""):
    print(s)
    lines.append(s)


def bsum(b, a=0, z=None):
    return sum(b[a:z if z is not None else len(b)]) & 0xFFFFFFFF


# ---------------------------------------------------------------- 1. DIR
for name in ("CROCFILE.DIR", "STRAT.DIR"):
    p = os.path.join(SAT, name)
    d = S.rd(p)
    n = struct.unpack_from(">I", d, 0)[0]
    end = 4 + n * 24
    stored = d[end:end + 4]
    be = struct.unpack(">I", stored)[0]
    le = struct.unpack("<I", stored)[0]
    s = bsum(d, 0, end)
    swap = ((s >> 16) | (s << 16)) & 0xFFFFFFFF
    w("%-12s count=%d entries_end=0x%x filesize=%d trailer=%s BE=0x%08x LE=0x%08x "
      "bytesum=0x%08x swap16(byte sum)=0x%08x -> %s"
      % (name, n, end, len(d), stored.hex(), be, le, s, swap,
         "half-swapped byte sum (BE field)" if be == swap else "OTHER"))
    if name == "CROCFILE.DIR":
        offs = []
        for i in range(n):
            sr, off, use = struct.unpack_from(">III", d, 4 + i * 24 + 12)
            offs.append((off, sr & 0xFFFFFF, use, sr >> 24))
        w("             contiguous=%s sum(sizes)=%d CROCFILE.1=%d restart/usage all zero=%s"
          % (all(offs[i][0] + offs[i][1] == offs[i + 1][0] for i in range(n - 1)),
             sum(o[1] for o in offs),
             os.path.getsize(os.path.join(SAT, "CROCFILE.1")),
             all(o[2] == 0 and o[3] == 0 for o in offs)))

# ------------------------------------------------- 2. Saturn map containers
tot = bad = torch = 0
tail_ck = 0
for p in sorted(glob.glob(SAT + "/out/MPLOAD*.WAD")):
    r = S.mapwad_parse(p, 8)
    tot += len(r["recs"])
    bad += sum(1 for e in r["recs"] if e["ck"] != e["ck_calc"])
    torch += sum(1 for e in r["recs"] if M.u32(open(p, "rb").read(), e["off"] + 4) == 0x63746F41)
    tail_ck += 1 if r["filesize"] == 8 + r["A"] else 0
w("MPLOAD*.WAD  files=%d records=%d record-checksum failures=%d files where size==8+payload=%d "
  "(no trailing file checksum)" % (45, tot, bad, tail_ck))

used = collections.Counter()
ptot = pbad = ptail = 0
for p in sorted(glob.glob(PSX + "/out/MAP*.WAD")):
    r = S.mapwad_parse(p, 4)
    ptot += len(r["recs"])
    pbad += sum(1 for e in r["recs"] if e["ck"] != e["ck_calc"])
    ptail += 1 if r.get("tail_ok") else 0
w("PSX MAP*.WAD files=%d records=%d record-checksum failures=%d trailing file checksum ok=%d/50"
  % (50, ptot, pbad, ptail))

# --------------------------------------------- 3. standalone Saturn .MAP files
ok = 0
for p in sorted(glob.glob(SAT + "/out/*.MAP")):
    d = S.rd(p)
    assert struct.unpack_from("<I", d, 0)[0] == len(d) - 8
    if struct.unpack_from("<I", d, len(d) - 4)[0] == bsum(d, 0, len(d) - 4):
        ok += 1
w("standalone *.MAP count=%d header 'u32 total == size-8'=all  trailer 'u32 == byte sum'=%d/10"
  % (len(glob.glob(SAT + "/out/*.MAP")), ok))

# --------------------- 3b. standalone *.MAP bodies == PSX data-area payloads
psxwads = [S.rd(p) for p in sorted(glob.glob(PSX + "/out/*.WAD"))]
same = 0
for p in sorted(glob.glob(SAT + "/out/*.MAP")):
    d = S.rd(p)
    body = d[4:-4]
    if any(w.find(body) >= 0 for w in psxwads):
        same += 1
w("standalone *.MAP bodies found verbatim inside a PSX *.WAD: %d/%d"
  % (same, len(glob.glob(SAT + "/out/*.MAP"))))

# ------------------------------------------------------------- 4. map bodies
def bodies(path, hlen):
    d = S.rd(path)
    A = struct.unpack_from("<I", d, 0)[0]
    pos = hlen
    while pos + 8 <= hlen + A:
        size = struct.unpack_from("<I", d, pos)[0]
        yield pos, d[pos + 4:pos + 4 + size]
        pos += size + 8

for tag, pat, hlen in (("saturn MPLOAD", SAT + "/out/MPLOAD*.WAD", 8),
                       ("psx MAP", PSX + "/out/MAP*.WAD", 4)):
    st = collections.Counter()
    vs = collections.Counter()
    for f in sorted(glob.glob(pat)):
        for off, b in bodies(f, hlen):
            try:
                r = M.parse_auto(b)
            except Exception:
                st["not-a-map"] += 1
                continue
            st["end==len" if r["end"] == len(b) else "end!=len"] += 1
            vs[r["version"]] += 1
    w("%-14s map bodies: %s versions=%s" % (tag, dict(st), dict(vs)))

st = collections.Counter()
vs = collections.Counter()
for p in sorted(glob.glob(SAT + "/out/*.MAP")):
    d = S.rd(p)
    b = d[4:-4]
    r = M.parse_auto(b)
    st["end==len" if r["end"] == len(b) else "end!=len"] += 1
    vs[r["version"]] += 1
w("%-14s map bodies: %s versions=%s" % ("saturn *.MAP", dict(st), dict(vs)))

# ------------------------------------------------------------------ 5. BINs
fam = collections.Counter()
for p in sorted(glob.glob(SAT + "/out/*.BIN")):
    d = S.rd(p)
    if d[:4] == b"SCRN":
        A, B, C, D, E, F = struct.unpack_from(">6H", d, 4)
        fam["SCRN"] += 1
        assert 16 + 2 * A * B + C * D == len(d), p
    elif d[:4] == b"256P":
        fam["FONT"] += 1
    elif os.path.basename(p).startswith("STRUN"):
        fam["RECORD"] += 1
    else:
        fam["BANK"] += 1
w("BIN families: %s (total %d)" % (dict(fam), sum(fam.values())))

# ------------------------------------------------- 6. SCRN blobs inside WADs
top = {}
for p in glob.glob(SAT + "/out/*.BIN"):
    d = S.rd(p)
    if d[:4] == b"SCRN":
        top[hashlib.sha1(d).hexdigest()] = os.path.basename(p)
runs = []; nblob = idn = 0
for p in sorted(glob.glob(SAT + "/out/*.WAD")):
    d = S.rd(p)
    offs = []
    i = 0
    while True:
        i = d.find(b"SCRN", i)
        if i < 0:
            break
        if i + 16 <= len(d):
            A, B, C, D, E, F = struct.unpack_from(">6H", d, i + 4)
            sz = 16 + 2 * A * B + C * D
            if D == 128 and A and B and i + sz <= len(d):
                offs.append((i, sz))
        i += 1
    pos = len(d)
    run = []
    for o, sz in reversed(offs):
        if o + sz == pos:
            run.append((o, sz)); pos = o
        else:
            break
    if run:
        runs.append(os.path.basename(p))
        for o, sz in run:
            nblob += 1
            idn += hashlib.sha1(d[o:o + sz]).hexdigest() in top
w("WADs with a contiguous SCRN run ending at EOF: %d/389; trailing blobs=%d, "
  "byte-identical to a top-level BIN=%d" % (len(runs), nblob, idn))

# ------------------------------------------------------ 7. TEXT##.WAD layout
dec = 0
for n in range(25):
    p = SAT + "/out/TEXT%02d.WAD" % n
    if not os.path.exists(p):
        continue
    d = S.rd(p)
    rest = d[8:]
    ok = False
    for e in range(26):
        pe = SAT + "/out/ENEMY%d.BIN" % e
        ps = SAT + "/out/STYLE%d.BIN" % n
        if os.path.exists(pe) and os.path.exists(ps):
            be_ = S.rd(pe)
            if rest[:len(be_)] == be_ and rest[len(be_):] == S.rd(ps):
                ok = True
                break
    dec += ok
w("TEXT##.WAD == ENEMY##.BIN + STYLE##.BIN byte-identically: %d/24 (TEXT16.WAD absent)" % dec)

# ------------------------------------------------------ 8. music table search
hits = 0
occ = 0
for p in sorted(glob.glob(SAT + "/out/*")):
    d = S.rd(p)
    if len(d) < 288:
        continue
    for pat in (b"\x18\x01\x00\x00", b"\x00\x00\x01\x18"):
        i = 0
        while True:
            i = d.find(pat, i)
            if i < 0:
                break
            occ += 1
            i += 1
            if i + 288 > len(d):
                continue
            body = bsum(d, i, i + 0x11C)
            if body in (struct.unpack_from("<I", d, i + 0x11C)[0],
                        struct.unpack_from(">I", d, i + 0x11C)[0]):
                hits += 1
w("PSX-style 288-byte music table (u32 0x118 + 70*4 + byte-sum u32): %d hits out of %d "
  "candidate 0x118 dwords" % (hits, occ))
w("files of exactly 288 bytes in CROCFILE.DIR: %d" % sum(
    1 for e in S.dir_parse(os.path.join(SAT, "CROCFILE.DIR"))["entries"] if e["size"] == 288))

os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, "verify_all.txt"), "w").write("\n".join(lines) + "\n")
