#!/usr/bin/env python3
"""
Probe the Saturn level container (MP###_##.WAD) and the PSX MAP##.WAD for
comparison. Read-only. Emits bounded text output.

Usage:
    wadprobe.py header  <file> [...]      # dump first 32 bytes + both endian fields
    wadprobe.py walk    <file> [...]      # walk the subfile chain, LE and BE
"""
import sys, os, struct

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")


def byte_sum(b):
    return sum(b) & 0xFFFFFFFF


def walk(path, endian="<", verbose=False):
    """Walk the size/data/checksum chain assumed by map_unwad.c.

    Layout assumed (as in croctool/map_unwad.c):
        u32 total_size;
        repeat: u32 size; u8 data[size]; u32 checksum;
        u32 final_checksum;
    with `total_size` counting only the repeated records.
    """
    data = open(path, "rb").read()
    res = {"path": path, "filesize": len(data), "ok": True, "notes": []}
    if len(data) < 8:
        res["ok"] = False
        res["notes"].append("too short")
        return res

    hdr0 = struct.unpack_from(endian + "I", data, 0)[0]
    hdr1 = struct.unpack_from(endian + "I", data, 4)[0]
    res["hdr0"] = hdr0
    res["hdr1"] = hdr1
    res["hdr0_note"] = describe(hdr0, len(data))
    res["hdr1_note"] = describe(hdr1, len(data))

    total = hdr1          # second field, per map_unwad.c skip=4
    pos = 8
    subs = []
    while pos < 8 + total:
        if pos + 4 > len(data):
            res["ok"] = False
            res["notes"].append("EOF at subfile header @0x%x" % pos)
            break
        size = struct.unpack_from(endian + "I", data, pos)[0]
        if size + 8 > total - (pos - 8):
            res["ok"] = False
            res["notes"].append("size %d @0x%x overruns total %d" % (size, pos, total))
            break
        body = data[pos + 4:pos + 4 + size]
        ck = struct.unpack_from(endian + "I", data, pos + 4 + size)[0]
        calc = byte_sum(body)
        subs.append({"off": pos, "size": size, "ck": ck, "ck_calc": calc,
                     "ck_ok": ck == calc, "first16": body[:16]})
        pos += size + 8

    res["subs"] = subs
    res["end"] = pos
    res["tail"] = data[pos:pos + 4]
    res["tail_u32"] = struct.unpack_from(endian + "I", data[pos:pos + 4])[0] if len(data) - pos >= 4 else None
    # The trailing 4 bytes: whole-file byte sum minus the checksum itself?
    if len(data) - pos == 4:
        res["tail_matches_file_sum_minus_tail"] = (byte_sum(data[:pos]) & 0xFFFFFFFF) == res["tail_u32"]
        res["tail_matches_hdr0"] = res["tail_u32"] == hdr0
    else:
        res["notes"].append("trailing bytes after chain: %d" % (len(data) - pos))
    return res


def describe(v, filesize):
    out = []
    if v == filesize:
        out.append("== filesize")
    if v == filesize - 8:
        out.append("== filesize-8")
    if v == filesize - 4:
        out.append("== filesize-4")
    return ",".join(out) or "-"


def cmd_header(files):
    for p in files:
        data = open(p, "rb").read(32)
        print("%-24s size=%-9d %s" % (os.path.basename(p), os.path.getsize(p), data.hex(" ")))
        for endian, tag in (("<", "LE"), (">", "BE")):
            w = struct.unpack_from(endian + "8I", data.ljust(32, b"\0"), 0)
            print("   %s %s" % (tag, " ".join("%10d" % x for x in w)))


def cmd_walk(files):
    for p in files:
        for endian, tag in (("<", "LE"), (">", "BE")):
            r = walk(p, endian)
            print("== %s [%s] size=%d ok=%s hdr0=%d(%s) hdr1=%d(%s) nsub=%d end=0x%x tail=%s%s" % (
                os.path.basename(p), tag, r["filesize"], r["ok"],
                r["hdr0"], r["hdr0_note"], r["hdr1"], r["hdr1_note"],
                len(r["subs"]), r["end"], r.get("tail", b"").hex() if "tail" in r else "?",
                " tfs=" + str(r.get("tail_matches_file_sum_minus_tail")) if "tail_matches_file_sum_minus_tail" in r else ""))
            for n in r["notes"]:
                print("   ! " + n)
            for i, s in enumerate(r["subs"][:6]):
                print("   sub%02d off=0x%-6x size=%-7d ck=%08x calc=%08x %s  %s" % (
                    i, s["off"], s["size"], s["ck"], s["ck_calc"],
                    "OK " if s["ck_ok"] else "BAD", s["first16"].hex(" ")))
            if len(r["subs"]) > 6:
                print("   ... %d more" % (len(r["subs"]) - 6))
            if not r["ok"]:
                break


if __name__ == "__main__":
    cmd = sys.argv[1]
    files = sys.argv[2:]
    {"header": cmd_header, "walk": cmd_walk}[cmd](files)
