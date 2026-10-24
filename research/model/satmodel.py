#!/usr/bin/env python3
"""
Saturn model layout: parse every model blob in the Saturn trees and check the
layout against itself and against the PSX variant of the same asset.

Read-only.  Reads the extracted trees from $RESEARCH (default ./result, the
output of `nix build .#legacyPackages.x86_64-linux.research`); prints a report.

A Saturn model blob is not an indexed file: the WADs it lives in are
directory-less, so blobs are found by assuming one ends at the end of its file
and walking back to a start whose parse lands exactly on the trailing
checksum.
"""
import glob
import math
import os
import struct
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
RESEARCH = os.environ.get("RESEARCH") or os.path.join(ROOT, "result")

SEARCH_WINDOW = 80000


def require(*paths):
    for p in paths:
        if not os.path.isdir(p):
            sys.exit("%s: no extracted tree; run `nix build "
                     ".#legacyPackages.x86_64-linux.research` or set RESEARCH" % p)


def parse(d, start, end):
    """Parse a Saturn model in d[start:end]; return the list of submodels."""
    if start + 24 > end:
        return None

    n, flags = struct.unpack_from(">2H", d, start)
    if not 1 <= n <= 300 or flags > 15:
        return None

    off = start + 4
    subs = []
    for _ in range(n):
        if off + 20 > end:
            return None

        radius = struct.unpack_from(">i", d, off)[0]
        off += 4
        centre = struct.unpack_from(">3i", d, off)
        off += 12
        if not 0 <= radius <= 200000 or any(not -60000 <= v <= 60000 for v in centre):
            return None

        nv = struct.unpack_from(">I", d, off)[0]
        off += 4
        if not 1 <= nv <= 20000 or off + 24 * nv + 4 > end:
            return None

        verts = [struct.unpack_from(">3i", d, off + 12 * k) for k in range(nv)]
        off += 12 * nv
        norms = [struct.unpack_from(">3i", d, off + 12 * k) for k in range(nv)]
        off += 12 * nv

        nf = struct.unpack_from(">I", d, off)[0]
        off += 4
        if nf > 40000 or off + 28 * nf > end:
            return None

        faces = []
        for _ in range(nf):
            fn = struct.unpack_from(">3i", d, off)
            idx = struct.unpack_from(">4H", d, off + 16)
            flags_b = d[off + 27]
            off += 28
            faces.append((fn, idx, flags_b))

        subs.append({
            "radius": radius,
            "centre": centre,
            "vertices": verts,
            "normals": norms,
            "faces": faces,
        })

    if off != end:
        return None

    return subs


def find_blobs(path):
    """Yield (start, length, submodels) for each model ending at the end of the file."""
    d = open(path, "rb").read()
    end = len(d) - 4
    for start in range(max(0, len(d) - SEARCH_WINDOW), end):
        if d[start] != 0 or d[start + 2] != 0:
            continue
        subs = parse(d, start, end)
        if subs is None:
            continue
        stored = struct.unpack_from(">I", d, end)[0]
        if stored != (sum(d[start:end]) & 0xFFFFFFFF):
            continue
        yield start, len(d) - start, subs
        return


def parse_psx(d):
    """The PSX layout, enough to compare against: per submodel vertices and the
    face index tuples."""
    n = struct.unpack_from("<H", d, 0)[0]
    off = 4
    subs = []
    for _ in range(n):
        off += 4 + 72
        nv = struct.unpack_from("<I", d, off)[0]
        off += 4
        verts = [struct.unpack_from("<3h", d, off + 8 * k) for k in range(nv)]
        off += 16 * nv
        nf = struct.unpack_from("<I", d, off)[0]
        off += 4
        idx = []
        for _ in range(nf):
            idx.append(struct.unpack_from("<4H", d[off + 8:off + 16]))
            off += 20
        subs.append((verts, idx))
    return subs


def main():
    require(RESEARCH)

    blobs = []
    for w in sorted(glob.glob(os.path.join(RESEARCH, "saturnj", "out", "*.WAD"))):
        for start, length, subs in find_blobs(w):
            blobs.append((os.path.basename(w), start, length, subs))

    print("model blobs ending at the end of their WAD: %d" % len(blobs))

    sizes = {}
    for _, _, length, _ in blobs:
        sizes[length] = sizes.get(length, 0) + 1
    print("  sizes: %s" % ", ".join("%d x%d" % (k, v) for k, v in sorted(sizes.items())))

    print()
    print("per blob: submodels, vertices, faces, checksum, normal length (4.16), "
          "largest index used")
    for name, start, length, subs in blobs:
        nv = sum(len(s["vertices"]) for s in subs)
        nf = sum(len(s["faces"]) for s in subs)
        lens = [math.sqrt(sum(c * c for c in f[0])) / 65536.0 for s in subs for f in s["faces"]]
        bad = sum(1 for s in subs for f in s["faces"] for i in f[1] if i >= len(s["vertices"]))
        print("  %-14s off=%-7d len=%-6d subs=%-3d verts=%-5d faces=%-5d "
              "|n|=%.4f..%.4f indices-out-of-range=%d"
              % (name, start, length, len(subs), nv, nf, min(lens), max(lens), bad))

    # Differential against the PSX variant of the same asset, where one exists.
    psx_path = os.path.join(RESEARCH, "beta012", "out", "SWIMCROC.MOD")
    saturn = [(n, s, subs) for n, s, l, subs in blobs if l == 13320]
    if os.path.exists(psx_path) and saturn:
        name, start, subs = saturn[0]
        psx = parse_psx(open(psx_path, "rb").read())
        print()
        print("differential against beta012/SWIMCROC.MOD (%d submodels)" % len(psx))
        if len(psx) != len(subs):
            print("  submodel counts differ: %d vs %d" % (len(psx), len(subs)))
            return

        counts = all(len(a[0]) == len(b["vertices"]) and len(a[1]) == len(b["faces"])
                     for a, b in zip(psx, subs))
        print("  per-submodel vertex and face counts match: %s" % counts)

        same = degen = other = 0
        for (_, pidx), sat in zip(psx, subs):
            for a, b in zip(pidx, [f[1] for f in sat["faces"]]):
                if a == b:
                    same += 1
                elif a[:3] == b[:3] and a[3] == 0 and b[3] == b[2]:
                    degen += 1
                else:
                    other += 1
        print("  faces: %d identical, %d differ only in storing a triangle as a quad "
              "with a zero fourth index (PSX) rather than a repeated third index "
              "(Saturn), %d unexplained" % (same, degen, other))

        worst = 0
        over = 0
        for (pverts, _), sat in zip(psx, subs):
            for p, s in zip(pverts, sat["vertices"]):
                for c, raw in zip(p, s):
                    d = abs(c - raw / 16)
                    worst = max(worst, d)
                    over += d > 1
        print("  vertices agree within %.2f x2012 unit(s); %d components off by more"
              % (worst, over))


if __name__ == "__main__":
    main()
