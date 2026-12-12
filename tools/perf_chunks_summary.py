#!/usr/bin/env python3
"""Resume un CSV de balayage perf_chunks : mediane par point sur les runs."""
import csv, sys, statistics

def med(xs):
    xs = [x for x in xs if x is not None]
    return statistics.median(xs) if xs else float('nan')

path = sys.argv[1]
rows = list(csv.DictReader(open(path)))
cols = ['draw_p50_us', 'draw_p95_us', 'frame_p50_ms', 'frame_mean_ms',
        'fence_p50_ms', 'submits_per_frame', 'draws_per_s',
        'ring_created_per_frame', 'errors']
groups = {}
for r in rows:
    key = (int(r['chunk_draws']), int(r['chunk_bytes']), int(r['chunk_us']), int(r['fence']))
    groups.setdefault(key, []).append(r)
hdr = ['draws', 'bytes', 'us', 'fence', 'n'] + cols
print(','.join(hdr))
for key in sorted(groups):
    g = groups[key]
    out = [str(key[0]), str(key[1]), str(key[2]), str(key[3]), str(len(g))]
    for c in cols:
        out.append('%.3f' % med([float(r[c]) for r in g]))
    print(','.join(out))
