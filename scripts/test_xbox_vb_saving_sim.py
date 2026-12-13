#!/usr/bin/env python3
"""Tests synthétiques de xbox-vb-saving-sim.py — aucun run, aucun frames.bin réel.

Fabrique une manche GFRM1 synthétique (gaps contrôlés, fenêtre marche via
log ly-) puis vérifie : grille k=0…12 pas 0,5 (25 points), modèle uniforme
et proportionnel, seuils (≥3≤5 %, ≥3≤0,5 %, ≥3=0, ≥4=0) sur valeurs
connues, sortie --json/--markdown, manche absente → n/a sans traceback.

Sortie style des tests du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import json
import math
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-vb-saving-sim.py")
MAGIC = b"GFRM1\x00\x00\x00"
GFRM = struct.Struct("<d12f6I")
VB_MS = 1000.0 / 60.0

CASES = 0
FAILS = 0


def check(name, ok, detail=""):
    global CASES, FAILS
    CASES += 1
    if ok:
        print("ok %s - %s" % (CASES, name))
    else:
        FAILS += 1
        print("FAIL %s - %s %s" % (CASES, name, detail))


def make_leg(tmp, gaps, draws=1000):
    """frames.bin (t croissants 0,1 s) + ps3base.log ly- couvrant tout."""
    leg = os.path.join(tmp, "leg")
    os.makedirs(leg)
    recs = b""
    for i, gap in enumerate(gaps):
        t = 10.0 + i * 0.1
        recs += GFRM.pack(t, gap, 20.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                          0.0, 0.0, 0.0, 0.0, draws, 0, 0, 0, 0, 0)
    with open(os.path.join(leg, "frames.bin"), "wb") as fh:
        fh.write(MAGIC + recs)
    last = 10.0 + (len(gaps) - 1) * 0.1
    with open(os.path.join(leg, "ps3base.log"), "w") as fh:
        fh.write("I   1.000000 [   1] input: vpad file: ly- at 0.00s for %.2fs\n"
                 % (last + 10.0))
    return leg


def run(args):
    return subprocess.run([sys.executable, TOOL] + args,
                          capture_output=True, text=True)


def main():
    tmp = tempfile.mkdtemp(prefix="vb-saving-sim-test-")
    # 97 images à 33,33 ms (2 vb) + 3 à 50 ms (3 vb) : ≥3 = 3 %.
    gaps = [2 * VB_MS] * 97 + [3 * VB_MS] * 3
    leg = make_leg(tmp, gaps)

    r = run([leg, "--window", "marche"])
    check("exit 0 manche synthétique", r.returncode == 0, r.stderr[-500:])
    check("k=0 ≥3 = 3,0 %", "≥3 vb 3.0% (3/100)" in r.stdout, r.stdout[:400])
    check("seuil ≥3≤5 % = 0 ms (déjà ≤5 %)", "≥3≤5% k=0.00 ms" in r.stdout)
    # ≥3=0 : il faut ramener 50,0 ms sous 41,667 → k > 8,333.
    check("seuil ≥3=0 ≈ 8,33 ms", "≥3=0 k=8.33 ms" in r.stdout, r.stdout[:800])
    check("seuil ≥4=0 = 0 ms (déjà 0)", "≥4=0 k=0.00 ms" in r.stdout)

    rj = run([leg, "--window", "marche", "--json"])
    try:
        payload = json.loads(rj.stdout)
        data = payload["legs"]["leg"]
        grid = data["grid"]["uniforme"]
        check("json grille 25 points", len(grid) == 25)
        check("json k=0 ≥3 3 %", grid[0]["ge3_pct"] == 3.0, str(grid[0]))
        check("json seuil ge3_zero ≈8,3333",
              data["seuils"]["uniforme"]["ge3_zero"] is not None
              and abs(data["seuils"]["uniforme"]["ge3_zero"] - 25.0 / 3.0) < 0.01,
              str(data["seuils"]))
        check("json baseline proportionnel = uniforme à k=0",
              data["baseline"]["uniforme"] == data["baseline"]["proportionnel"])
    except Exception as exc:
        check("json parse", False, str(exc))

    rm = run([leg, "--window", "marche", "--markdown"])
    check("markdown tableau seuils", "| manche (n) |" in rm.stdout
          and "8.33" in rm.stdout)

    ra = run([os.path.join(tmp, "absente")])
    check("manche absente exit 1 sans traceback",
          ra.returncode == 1 and "Traceback" not in (ra.stdout + ra.stderr),
          "rc=%d out=%s err=%s" % (ra.returncode, ra.stdout, ra.stderr))

    print("\n%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    raise SystemExit(main())
