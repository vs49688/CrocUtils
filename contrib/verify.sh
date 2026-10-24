#!/usr/bin/env bash
# Corpus verification for CrocUtils.
#
# Runs the tools over every available fixture and compares the results with the
# committed data and the known-good extractions.
#
#   * croctool is taken from PATH, or from CROCTOOL=/path/to/croctool;
#   * the retail data is read from $GDATA (default: <repo>/gdata);
#   * croctool is taken from PATH, or from CROCTOOL=/path/to/croctool;
#   * the retail data is read from $GDATA (default: <repo>/gdata);
#   * the extracted trees are read from $RESEARCH (default: <repo>/result, the
#     output of `nix build .#legacyPackages.x86_64-linux.research`).
#
# A section whose data is absent is skipped and says so. It writes under $WORK
# (default: <repo>/cmake-build-work/verify) and does not modify tracked files.
# See contrib/README.md.
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
GDATA="${GDATA:-$ROOT/gdata}"
RESEARCH="${RESEARCH:-$ROOT/result}"
WORK="${WORK:-$ROOT/cmake-build-work/verify}"
FAILED=0

C="${CROCTOOL:-croctool}"
if ! command -v "$C" >/dev/null 2>&1; then
    echo "croctool not found; put it on PATH or set CROCTOOL=/path/to/croctool" >&2
    exit 1
fi

# Say which binary is being run: a released croctool on PATH is not this tree's.
echo "croctool: $(command -v "$C") ($("$C" version 2>/dev/null | head -1))"

rm -rf "$WORK"
mkdir -p "$WORK"

echo "== map decompile + round-trip =="
python3 - "$C" "$ROOT" "$WORK" "$RESEARCH" <<'EOF'
import subprocess, glob, json, struct, sys, os
C, root, work, research = sys.argv[1:5]
bad = 0; n = 0
files = glob.glob(root + '/resources/maps/map/**/*.[Mm][Aa][Pp]', recursive=True)
for d in ('slus', 'sles', 'slps'):
    files += glob.glob(os.path.join(research, d, 'out', '*.[Mm][Aa][Pp]'))
for f in files:
    a = json.loads(subprocess.run([C, 'map', 'decompile', f, '-'], capture_output=True, check=True).stdout)
    out = os.path.join(work, 'rt.bin')
    subprocess.run([C, 'map', 'compile', '-', out], input=json.dumps(a).encode(), check=True)
    b = json.loads(subprocess.run([C, 'map', 'decompile', out, '-'], capture_output=True, check=True).stdout)
    raw = open(out, 'rb').read()
    ok = (all(a[k] == b[k] for k in a if k != '_meta')
          and struct.unpack('<I', raw[-4:])[0] == sum(raw[:-4]) & 0xFFFFFFFF
          and len(raw) == struct.unpack('<I', raw[:4])[0] + 8)
    n += 1
    if not ok:
        bad += 1
        print('  BAD', f)
print(f'  maps={n} bad={bad}')
EOF
[ $? -ne 0 ] && FAILED=1

echo "== early maps (techdemo) =="
if [ -d "$RESEARCH/techdemo/out" ]; then
    python3 - "$C" "$RESEARCH/techdemo/out" "$WORK" <<'PYEOF'
import subprocess, glob, struct, json, collections, sys, os
C, src, work = sys.argv[1:4]
ok = collections.Counter(); fail = collections.Counter(); bad = 0
for f in sorted(glob.glob(src + '/*.[Mm][Aa][Pp]')):
    v = struct.unpack('<H', open(f, 'rb').read(2))[0]
    r = subprocess.run([C, 'map', 'decompile', f, '-'], capture_output=True)
    if r.returncode != 0:
        fail[v] += 1
        continue
    ok[v] += 1
    a = json.loads(r.stdout)
    out = os.path.join(work, 'early.bin')
    subprocess.run([C, 'map', 'compile', '-', out], input=json.dumps(a).encode(), check=True)
    b = json.loads(subprocess.run([C, 'map', 'decompile', out, '-'], capture_output=True, check=True).stdout)
    raw = open(out, 'rb').read()
    if not (all(a[k] == b[k] for k in a if k != '_meta') and
            struct.unpack('<I', raw[-4:])[0] == sum(raw[:-4]) & 0xFFFFFFFF):
        bad += 1
print('  parsed', sum(ok.values()), 'of', sum(ok.values()) + sum(fail.values()),
      'by version', dict(sorted(ok.items())), 'roundtrip bad', bad)
if bad or ok[7] != 8 or ok[8] != 43 or ok[9] != 136:
    raise SystemExit(1)
PYEOF
    [ $? -ne 0 ] && FAILED=1
else
    echo "  skipped (no early maps in $RESEARCH)"
fi

if [ -d "$GDATA" ]; then
    echo "== wad extraction =="
    while read -r w; do
        rel=${w#"$GDATA"/}; d=$(dirname "$rel"); b=$(basename "$w" .wad)
        out="$WORK/wad/$d/$b"; mkdir -p "$out"
        "$C" wad extract-all "${w%.wad}" "$out" >/dev/null 2>"$WORK/wad.err" || {
            echo "  FAIL $w"; head -2 "$WORK/wad.err"; FAILED=1; }
    done < <(find "$GDATA" -name '*.wad')
    echo "  files=$(find "$WORK/wad" -type f | wc -l) empty=$(find "$WORK/wad" -type f -size 0 | wc -l)"
    if [ "$(find "$WORK/wad" -type f -size 0 | wc -l)" -ne 0 ]; then FAILED=1; fi

    echo "== texture conversion =="
    png="$WORK/png"; mkdir -p "$png"
    texok=0; texfail=0
    for f in "$WORK"/wad/textures/*.[Pp][Ii][Xx]; do
        b=$(basename "$f"); b=${b%.*}
        if (cd "$png" && "$C" tex convert "$f" "$b" >/dev/null 2>&1); then texok=$((texok+1)); else texfail=$((texfail+1)); fi
    done
    echo "  converted=$texok failed=$texfail pngs=$(ls "$png" | wc -l)"
    [ "$texfail" -ne 0 ] && FAILED=1

    echo "== mod burst2obj =="
    obj="$WORK/obj"; mkdir -p "$obj"
    modok=0; modfail=0
    for f in "$WORK"/wad/objects/*.[Mm][Oo][Dd]; do
        if "$C" mod burst2obj "$f" "$obj" >/dev/null 2>&1; then modok=$((modok+1)); else modfail=$((modfail+1)); echo "  FAIL $(basename "$f")"; fi
    done
    echo "  ok=$modok failed=$modfail"
    [ "$modfail" -ne 0 ] && FAILED=1
else
    echo "== wad, texture and model checks skipped (no retail data at $GDATA) =="
fi

echo "== crocfile build/extract round-trip =="
cf="$WORK/crocfile"; mkdir -p "$cf/in" "$cf/out"
printf 'first file' > "$cf/in/ONE.BIN"
printf 'second'     > "$cf/in/TWO.BIN"
: > "$cf/in/EMPTY.BIN"
"$C" crocfile build "$cf/CROCFILE.DIR" "$cf/CROCFILE.DAT" "$cf/in/ONE.BIN" "$cf/in/TWO.BIN" "$cf/in/EMPTY.BIN" >/dev/null 2>&1
"$C" crocfile extract "$cf/CROCFILE.DIR" "$cf/CROCFILE.DAT" "$cf/out" >/dev/null 2>&1 || FAILED=1
for f in ONE.BIN TWO.BIN EMPTY.BIN; do
    cmp -s "$cf/in/$f" "$cf/out/$f" || { echo "  MISMATCH $f"; FAILED=1; }
done
echo "  files=$(ls "$cf/out" | wc -l)"

echo "== crocfile extraction =="
if [ -f "$RESEARCH/techdemo/CROCFILE.DIR" ]; then
    for d in techdemo beta012; do
        data="$RESEARCH/$d/CROCFILE.DAT"
        [ -s "$data" ] || data="$RESEARCH/$d/CROCFILE.1"
        out="$WORK/iso/$d"; mkdir -p "$out"
        "$C" crocfile extract "$RESEARCH/$d/CROCFILE.DIR" "$data" "$out" >/dev/null 2>&1 || { echo "  FAIL $d"; FAILED=1; }
        echo "  $d files=$(find "$out" -type f | wc -l) bytes=$(du -sb "$out" | cut -f1)"
    done

    n=0; bad=0
    for f in "$WORK"/iso/beta012/*.MAP; do
        b=$(basename "$f")
        r="$ROOT/resources/maps/map/beta012/$b"
        [ -f "$r" ] || continue
        n=$((n+1))
        cmp -s "$f" "$r" || bad=$((bad+1))
    done
    echo "  beta012 maps compared=$n diffs=$bad"
    [ "$bad" -ne 0 ] && FAILED=1
else
    echo "  skipped (no extracted trees in $RESEARCH)"
fi

echo "== texture pages and music =="
SLUS="$RESEARCH/slus/out"; BETA="$RESEARCH/beta012/out"
if [ -f "$SLUS/TPAGE213.BIN" ]; then
    mkdir -p "$WORK/tpage/retail" "$WORK/tpage/beta"
    "$C" tex tpage "$SLUS/TPAGE213.BIN" "$WORK/tpage/retail" >/dev/null 2>&1
    "$C" tex tpage "$BETA/TPAGE200.BIN" "$WORK/tpage/beta" >/dev/null 2>&1
    echo "  retail pngs=$(ls "$WORK/tpage/retail" | wc -l) beta pngs=$(ls "$WORK/tpage/beta" | wc -l)"
    [ "$(ls "$WORK/tpage/retail" | wc -l)" -ne 64 ] && FAILED=1
    [ "$(ls "$WORK/tpage/beta" | wc -l)" -ne 64 ] && FAILED=1

    m=$("$C" music dump "$SLUS/MUSIC.BIN" - 2>/dev/null)
    printf '%s' "$m" | python3 -c "import json,sys;d=json.load(sys.stdin);assert d['num_tracks']==63 and d['end']==600 and d['checksum']==12655" || FAILED=1
    m=$("$C" music dump "$SLUS/MAGMUS.BIN" - 2>/dev/null)
    printf '%s' "$m" | python3 -c "import json,sys;d=json.load(sys.stdin);assert d['num_tracks']==6 and d['end']==750 and d['checksum']==865" || FAILED=1
    echo "  music tables verified"

    "$C" tex tpage-info "$SLUS/TB21.BIN" - 2>/dev/null | python3 -c "import json,sys;d=json.load(sys.stdin);assert d['type']==6 and d['num_rects']==64 and d['rect_size']==12 and d['rects'][0]['depth']==8" || FAILED=1
    "$C" tex tpage-info "$SLUS/TK16_TRK.BIN" - 2>/dev/null | python3 -c "import json,sys;d=json.load(sys.stdin);assert d['type']==6 and d['num_rects']==111" || FAILED=1
    echo "  RLE16 pages verified"
else
    echo "  skipped (no retail extraction)"
fi

echo "== result =="
if [ "$FAILED" -ne 0 ]; then echo "FAILED"; exit 1; else echo "OK"; fi
