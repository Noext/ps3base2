#!/usr/bin/env python3
"""compare.py <dir_ref> <dir_arm> <label>

Imprime SAME/DIFF et le sha256 des flux frame N pour N=0..3 : image publiee
(.ppm), octets lus par les draws (.reads et .ubytes), contenu des buffers
(.staging) et flux de commandes (.stream). Les compteurs sont lus dans
stdout.txt du bras (wbuf, write_bytes, errors, device_lost, mappe/ringmap).
"""
import hashlib
import os
import re
import sys

def sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()

def counters(d):
    rows = []
    p = os.path.join(d, "stdout.txt")
    if not os.path.exists(p):
        return rows
    for line in open(p, encoding="utf-8", errors="replace"):
        if not line.startswith("frame "):
            continue
        toks = line.split()
        def g(k, default="?"):
            m = re.search(r"\b%s=(\S+)" % re.escape(k), line)
            return m.group(1) if m else default
        rows.append({
            "frame": toks[1],
            "wbuf": g("wbuf"),
            "write_bytes": g("write_bytes"),
            "errors": g("errors"),
            "lost": g("device_lost"),
            "mapped_in_use": g("mapped_in_use"),
            "written_after_release": g("written_after_release"),
        })
    return rows

ref, arm, label = sys.argv[1], sys.argv[2], sys.argv[3]
# Flux SEMANTIQUES : doivent etre identiques a la base. .staging et .stream
# portent l'identite des buffers et les offsets, qui different par construction
# (c'est le transport qui change) : ils sont imprimes a titre informatif.
REQUIRED = ["ppm", "reads", "ubytes"]
INFO = ["staging", "stream"]
bad = 0
print("--- %s : flux par trame" % label)
for f in range(4):
    print("frame %d" % f)
    for s in REQUIRED + INFO:
        a = os.path.join(ref, "frame%d.%s" % (f, s))
        b = os.path.join(arm, "frame%d.%s" % (f, s))
        if not (os.path.exists(a) and os.path.exists(b)):
            print("  %-8s ABSENT" % s)
            bad += 1
            continue
        ha, hb = sha(a), sha(b)
        same = ha == hb
        if not same and s in REQUIRED:
            bad += 1
        print("  %-8s %s %s%s" % (s, "SAME" if same else "DIFF", hb,
                                  "" if same else "  (base %s)%s" % (ha, "" if s in REQUIRED else "  [info]"))))

r = {x["frame"]: x for x in counters(ref)}
a = {x["frame"]: x for x in counters(arm)}
print("--- %s : compteurs (base -> bras)" % label)
for f in sorted(a):
    rb = r.get(f, {})
    keys = ["wbuf", "write_bytes", "errors", "lost", "mapped_in_use", "written_after_release"]
    print("frame %s  " % f + "  ".join("%s %s->%s" % (k, rb.get(k, "?"), a[f].get(k, "?")) for k in keys))
print("--- %s : %s" % (label, "FLUX IDENTIQUES" if bad == 0 else "%d FLUX DIFFERENTS" % bad))
sys.exit(0 if bad == 0 else 1)
