import glob, os, sys, collections, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from modparse import parse_mod, FACE_TEXTURED
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
RESEARCH = os.environ.get('RESEARCH') or os.path.join(ROOT, 'result')
CORPORA = {'retail': os.path.join(RESEARCH, 'slus', 'out'),
           'techdemo': os.path.join(RESEARCH, 'techdemo', 'out')}

def scan(corpus):
    if not os.path.isdir(corpus):
        sys.exit("%s: no extracted tree; run `nix build "
                 ".#legacyPackages.x86_64-linux.research` or set RESEARCH" % corpus)
    ids = collections.Counter()
    per = {}
    files = 0; bad = []; types = collections.Counter(); tfaces = 0; ufaces = 0
    for p in sorted(glob.glob(os.path.join(corpus, '*.MOD'))):
        try:
            m = parse_mod(p)
        except Exception as e:
            bad.append((os.path.basename(p), str(e))); continue
        files += 1; types[m['type']] += 1
        f = []
        for s in m['submodels']:
            for face in s['faces']:
                if face['flags'] & FACE_TEXTURED:
                    ids[face['w16']] += 1; f.append(face['w16']); tfaces += 1
                else:
                    ufaces += 1
        per[os.path.basename(p)] = {'faces': f, 'submodels': len(m['submodels']),
                                    'type': m['type'], 'bytes': m['size'],
                                    'parsed': m['parsed_bytes']}
    return dict(ids=ids, per=per, files=files, bad=bad, types=types,
                tfaces=tfaces, ufaces=ufaces)

def summarize(name, s):
    ids = s['ids']; vals = sorted(ids)
    out = {}
    out['files_glob'] = len(s['per']) + len(s['bad'])
    out['files_parsed'] = s['files']; out['files_rejected'] = s['bad']
    out['types'] = dict(s['types'])
    out['faces_textured'] = s['tfaces']; out['faces_untextured'] = s['ufaces']
    out['distinct_tex_no'] = len(vals)
    out['min'] = vals[0]; out['max'] = vals[-1]
    out['faces_lt64'] = sum(v for k, v in ids.items() if k < 64)
    out['faces_ge64'] = sum(v for k, v in ids.items() if k >= 64)
    out['ids_lt64'] = sum(1 for k in ids if k < 64)
    out['ids_ge64'] = sum(1 for k in ids if k >= 64)
    out['coverage'] = '%d/%d = %.1f%%' % (len(vals), vals[-1] + 1, 100.0 * len(vals) / (vals[-1] + 1))
    buckets = [(0, 15), (16, 31), (32, 47), (48, 63), (64, 95), (96, 127), (128, 191), (192, 255),
               (256, 383), (384, 511), (512, 639), (640, 767)]
    out['hist'] = [('%d-%d' % b, sum(v for k, v in ids.items() if b[0] <= k <= b[1])) for b in buckets]
    out['top20'] = ids.most_common(20)
    out['blocks64'] = [sum(1 for k in ids if k // 64 == b) for b in range(vals[-1] // 64 + 1)]
    return out

if __name__ == '__main__':
    res = {}
    for name, c in CORPORA.items():
        s = scan(c)
        res[name] = summarize(name, s)
        print('==', name)
        print(json.dumps(res[name], indent=1))
        # per-file table: top used / widest
        per = s['per']
        rows = [(len(set(v['faces'])), len(v['faces']), min(v['faces']) if v['faces'] else -1,
                 max(v['faces']) if v['faces'] else -1, fn.split('.')[0], v['submodels'])
                for fn, v in per.items() if v['faces']]
        rows.sort(reverse=True)
        print(' widest per-file id sets:')
        for r in rows[:12]:
            print('   %-12s subs=%-3d faces=%-4d distinct=%-3d range=%d..%d' % (r[4], r[5], r[1], r[0], r[2], r[3]))
        print(' files whose single model needs >64 distinct ids:',
              sum(1 for r in rows if r[0] > 64), 'of', len(rows))
        json.dump({'summary': res[name],
                   'per_file': {k: {'nfaces': len(v['faces']),
                                    'distinct': len(set(v['faces'])),
                                    'min': min(v['faces']) if v['faces'] else None,
                                    'max': max(v['faces']) if v['faces'] else None,
                                    'ids': sorted(set(v['faces'])),
                                    'submodels': v['submodels'], 'type': v['type'],
                                    'bytes': v['bytes'], 'parsed': v['parsed']}
                               for k, v in per.items()}},
                  open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'scan_%s.json' % name), 'w'), indent=1)
