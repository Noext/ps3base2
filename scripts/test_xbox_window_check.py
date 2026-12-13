#!/usr/bin/env python3
"""Tests synthétiques de xbox-window-check.py — aucune console, aucun run.

Fabrique des sessions ABBA/AB (frames.bin GFRM1 + ps3base.log avec ly-) :
saine (OK), tronquée (couverture + tardif KO), bras divergents (d KO),
et vérifie tableau + verdict + codes retour + --fix-suggest + --json.

Sortie style des tests du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import json
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-window-check.py")

GFRM = struct.Struct("<d12f6I")

CASES = 0
FAILS = 0


def check(name, ok, detail=""):
    global CASES, FAILS
    CASES += 1
    if ok:
        print("ok %s - %s" % (CASES, name))
    else:
        FAILS += 1
        print("FAIL %s - %s %s" % (CASES, name, detail), file=sys.stderr)


def run_tool(args):
    p = subprocess.run([sys.executable, TOOL] + list(args),
                       capture_output=True, text=True, timeout=120)
    return p.returncode, p.stdout + p.stderr


def write_leg(legdir, t_inj=80.0, n_in=40, n_win=420, n_late_extra=0,
              win_span=19.9, tail_extra=0.0):
    """Manche synthétique : n_in avant fenêtre, n_win dans [lo,hi],
    n_late_extra images de plus au-delà de hi (rel = win_span inclus)."""
    os.makedirs(legdir, exist_ok=True)
    lo = t_inj + 5.20
    hi = t_inj + 25.20
    ts = []
    # avant fenêtre
    for i in range(n_in):
        ts.append(lo - 2.0 + i * 0.05)
    # dans la fenêtre : répartition uniforme sur win_span
    for i in range(n_win):
        ts.append(lo + (win_span * i / max(1, n_win - 1)))
    # au-delà de hi (couverture longue) : images espacées 20 ms
    for i in range(n_late_extra):
        ts.append(hi + 0.02 + i * 0.02)
    # queue éventuelle au-delà (t_last long sans beaucoup d'images)
    if tail_extra:
        ts.append(hi + tail_extra)
    ts.sort()
    with open(os.path.join(legdir, "frames.bin"), "wb") as fh:
        fh.write(b"GFRM1\x00\x00\x00")
        for t in ts:
            fh.write(GFRM.pack(t, 16.0, *([0.0] * 11), *([0] * 5), 1000))
    with open(os.path.join(legdir, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("I %.3f [    1] vpad file: ly- at 0.20s for 25.00s\n" % t_inj)
        fh.write("I %.3f [    1] demo\n" % (hi + 1.0))
    return legdir


def build_session(root, legs):
    os.makedirs(root, exist_ok=True)
    for name, kw in legs.items():
        write_leg(os.path.join(root, name), **kw)
    return root


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # 1. saine ABBA : fenêtre couverte, n≈420, tardif (rel≥15) ≈105
        #    (420 images sur 19,9 s → ~105 dans les 5 dernières secondes)
        healthy = build_session(os.path.join(tmp, "healthy"), {
            "A1": {}, "B1": {}, "B2": {}, "A2": {},
        })
        rc, out = run_tool([healthy])
        check("saine ABBA exploitable rc=0", rc == 0, out[-500:])
        check("saine verdict", "fenêtre exploitable" in out, out[-300:])
        check("saine tableau A1 OK", "A1" in out and "OK" in out, out[:800])
        rc, out = run_tool([healthy, "--json"])
        try:
            d = json.loads(out)
            check("saine JSON exploitable",
                  d["exploitable"] is True and len(d["legs"]) == 4, str(d)[:300])
            check("saine JSON n_tardif>=100",
                  all(r["n_tardif"] >= 100 for r in d["legs"]),
                  str([(r["leg"], r["n"], r["n_tardif"]) for r in d["legs"]]))
        except Exception as exc:
            check("saine JSON exploitable", False, "JSON invalide: %s" % exc)

        # 2. tronquée : win_span 17,6 s → couverture KO + tardif KO
        #    (tardif rel≥15 ≈ 55 images seulement)
        trunc = build_session(os.path.join(tmp, "trunc"), {
            "A1": {"win_span": 17.6}, "B1": {"win_span": 17.6},
            "B2": {"win_span": 17.6}, "A2": {"win_span": 17.6},
        })
        rc, out = run_tool([trunc])
        check("tronquée non exploitable rc=1", rc == 1, out[-500:])
        check("tronquée verdict", "fenêtre non exploitable" in out, out[-300:])
        check("tronquée raison couverture", "non couverte" in out, out[:1200])
        check("tronquée raison tardif", "n_tardif" in out, out[:1200])
        rc, out = run_tool([trunc, "--fix-suggest"])
        check("tronquée fix-suggest propose borne", "17.60" in out
              or "+17.6" in out, out[-800:])
        check("tronquée fix-suggest rc reste 1", rc == 1, "rc=%s" % rc)

        # 3. bras divergents (d) : A court (17,6 s) vs B long (20 s pleins)
        diverg = build_session(os.path.join(tmp, "diverg"), {
            "A1": {"win_span": 17.6}, "B1": {},
            "B2": {}, "A2": {"win_span": 17.6},
        })
        rc, out = run_tool([diverg])
        check("divergent non exploitable rc=1", rc == 1, out[-500:])
        check("divergent raison bras", "non comparables" in out, out[-800:])

        # 4. manche unique tronquée + session inexistante → usage
        rc, out = run_tool([os.path.join(trunc, "A1")])
        check("manche unique tronquée rc=1", rc == 1, out[-400:])
        rc, out = run_tool([os.path.join(tmp, "absente")])
        check("session absente rc=2", rc == 2, out[-400:])
        check("session absente sans traceback", "Traceback" not in out, out[-400:])

        # 5. --fix-suggest sur saine : borne = t_last (≤ 20 s demandées)
        rc, out = run_tool([healthy, "--fix-suggest"])
        check("saine fix-suggest rc=0", rc == 0, out[-400:])
        check("saine fix-suggest borne t_last", "+19.90" in out, out[-800:])

    print("%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
