#!/usr/bin/env python3
# Une garde range_mapped(x, N) protege les acces a x jusqu'a N octets. Si, dans la meme portee,
# une lecture atteint x + K avec K + largeur > N, la garde s'arrete avant la lecture.
#
# Trois gardes trop courtes ont ete trouvees par ce script, toutes de la meme forme : la garde
# avait ete ecrite pour le PREMIER acces de la fonction, et les acces suivants sont alles plus
# loin. Que des gardes existent ne dit rien de leur dimension, et une relecture qui les voit en
# conclut qu'elles couvrent.
#
# Defauts trouves : hooks.cpp (0x1100 contre 0x1200), cellOskDialog (8 contre 12), cellSaveData
# (4 contre 0xa2c -- deux kilobytes). Over-report is possible (a variable reassigned to another
# base inside the window); exit 0, review aid.
import re, glob, os, sys
root = sys.argv[1] if len(sys.argv) > 1 else 'runtime/src'
GUARD = re.compile(r'range_mapped\s*\(\s*(\w+)\s*(?:\+\s*(0x[0-9a-fA-F]+|\d+))?\s*,\s*(0x[0-9a-fA-F]+|\d+)\s*\)')
READ = re.compile(r'\b(?:read8|read16|read32|read64|ld8|ld16|ld32|ld64)\s*\(\s*(\w+)\s*\+\s*(0x[0-9a-fA-F]+|\d+)')
NL = chr(10)
hits = 0
for p in sorted(glob.glob(os.path.join(root, '**', '*.cpp'), recursive=True)):
    try: text = open(p, errors='replace').read()
    except OSError: continue
    lines = text.split(NL)
    for i, ln in enumerate(lines):
        m = GUARD.search(ln)
        if not m: continue
        var = m.group(1)
        gbase = int(m.group(2), 0) if m.group(2) else 0
        covered_to = gbase + int(m.group(3), 0)
        for k in range(i + 1, min(i + 41, len(lines))):
            if lines[k].strip() == '}': break
            gm = GUARD.search(lines[k])
            if gm and gm.group(1) == var:
                ob = int(gm.group(2), 0) if gm.group(2) else 0
                covered_to = max(covered_to, ob + int(gm.group(3), 0))
            r = READ.search(lines[k])
            if not r or r.group(1) != var: continue
            off = int(r.group(2), 0)
            tok = r.group(0)
            width = 8 if '64' in tok else (2 if '16' in tok else (1 if ('read8' in tok or 'ld8' in tok) else 4))
            if off + width > covered_to:
                print('%s:%d  guard covers 0x%x, read %s+0x%x (width %d) reaches 0x%x' % (os.path.relpath(p, root), k + 1, covered_to, var, off, width, off + width))
                hits += 1
print('%d guard(s) too short' % hits)