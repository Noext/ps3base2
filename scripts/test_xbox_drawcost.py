#!/usr/bin/env python3
"""Tests synthétiques xbox-drawcost.py / xbox-ms-per-draw.py — aucun run.

Fabrique des frames.bin GFRM1 (`<d12f6I`, draw@2, draws@13) + logs ly-,
puis vérifie : coût en baisse (µs/draw et ms/draw cohérents), neutre,
hausse, décomposition coût vs nombre, n requis ±5 %/±2 %, --all, wrapper.
Sortie style dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import json
import math
import os
import random
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-drawcost.py")
WRAP = os.path.join(HERE, "xbox-ms-per-draw.py")
MAGIC = b"GFRM1\x00\x00\x00"
REC = struct.Struct("<d12f6I")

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


def make_leg(root, name, per_draw_us=25.0, n=400, draws=1000, t_ly=10.0, noise=0.0, seed=1):
    d = os.path.join(root, name)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "ps3base.log"), "w") as fh:
        fh.write("I 1.000 [boot] build: id fixture\n")
        fh.write("I %.3f [16669] input: vpad file: ly- at 0.20s for 62.00s\n" % t_ly)
    rng = random.Random(seed)
    blob = bytearray(MAGIC)
    t0 = t_ly + 5.2
    for i in range(n):
        us = per_draw_us * (1.0 + noise * rng.uniform(-1, 1))
        draw_ms = us * draws / 1000.0
        blob += REC.pack(round(t0 + i * 0.05, 6), 16.0, float(draw_ms),
                         0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                         int(draws), 0, 0, 0, 0, 0)
    with open(os.path.join(d, "frames.bin"), "wb") as fh:
        fh.write(bytes(blob))
    return d


def run_json(tool, *args):
    out = subprocess.run([sys.executable, tool] + list(args),
                         capture_output=True, text=True, timeout=120)
    if "Traceback" in out.stderr:
        raise AssertionError("traceback: %s" % out.stderr[-400:])
    if not out.stdout.lstrip().startswith("{"):
        raise AssertionError("sortie non-JSON: %s" % out.stdout[:400])
    return json.loads(out.stdout)


def main():
    tmp = tempfile.mkdtemp(prefix="drawcost-test-")
    # baisse franche : 25 -> 20 µs/draw (-20 %), mêmes draws
    a = make_leg(tmp, "A", 25.0, 400, 1000, seed=1)
    b = make_leg(tmp, "B", 20.0, 400, 1000, seed=2)
    j = run_json(TOOL, "--arms", a, b, "--json", "--bootstrap", "200")
    check("baisse: verdict_cout", j["verdict_cout"] == "coût par draw en baisse", j["verdict_cout"])
    check("baisse: ms = µs/1000", abs(j["arms"]["A"]["ms_per_draw"]["mean"]
                                     - j["arms"]["A"]["us_per_draw"]["mean"] / 1000.0) < 1e-9)
    check("baisse: p50/p95 ms", j["arms"]["A"]["ms_per_draw"]["p50"] is not None
          and j["arms"]["A"]["ms_per_draw"]["p95"] is not None)
    check("baisse: n_5 <= n_2", (j["n_required"]["n_5"] or 10**9) <= (j["n_required"]["n_2"] or 10**9),
          str(j["n_required"]))
    check("baisse: effet coût < 0", j["decomposition"]["effet_cout_ms"] < 0,
          str(j["decomposition"]))
    # neutre : identique
    a2 = make_leg(tmp, "A2", 25.0, 400, 1000, seed=1)
    b2 = make_leg(tmp, "B2", 25.0, 400, 1000, seed=1)
    j2 = run_json(TOOL, "--arms", a2, b2, "--json", "--bootstrap", "200")
    check("neutre: verdict_cout", j2["verdict_cout"] == "coût par draw neutre", j2["verdict_cout"])
    # hausse franche
    a3 = make_leg(tmp, "A3", 20.0, 400, 1000, seed=3)
    b3 = make_leg(tmp, "B3", 25.0, 400, 1000, seed=3)
    j3 = run_json(TOOL, "--arms", a3, b3, "--json", "--bootstrap", "200")
    check("hausse: verdict_cout", j3["verdict_cout"] == "coût par draw en hausse", j3["verdict_cout"])
    # moins de draws, même coût : décomposition effet nombre domine
    a4 = make_leg(tmp, "A4", 25.0, 400, 1000, seed=4)
    b4 = make_leg(tmp, "B4", 25.0, 400, 500, seed=4)
    j4 = run_json(TOOL, "--arms", a4, b4, "--json", "--bootstrap", "200")
    check("nombre: coût neutre", j4["verdict_cout"] == "coût par draw neutre", j4["verdict_cout"])
    check("nombre: effet nombre < 0", j4["decomposition"]["effet_nombre_ms"] < 0,
          str(j4["decomposition"]))
    check("nombre: verdict global", j4["verdict"] == "nombre de draws en baisse", j4["verdict"])
    # --all sur racine synthétique (1 session A/B)
    sess = os.path.join(tmp, "sess-test")
    make_leg(os.path.join(sess), "A", 25.0, 200, 1000, seed=5)
    make_leg(os.path.join(sess), "B", 20.0, 200, 1000, seed=6)
    ja = run_json(TOOL, "--all", tmp, "--json", "--bootstrap", "100")
    rows = [r for r in ja["sessions"] if r["session"] == "sess-test"]
    check("--all: session trouvée", len(rows) == 1, str(ja["sessions"][:1]))
    check("--all: verdict coût", bool(rows) and rows[0]["verdict_cout"] == "coût par draw en baisse",
          rows[0]["verdict_cout"] if rows else "absente")
    out_all = subprocess.run([sys.executable, TOOL, "--all", tmp, "--bootstrap", "50"],
                             capture_output=True, text=True, timeout=120)
    check("--all texte: tableau", "Traceback" not in out_all.stderr
          and "ms/draw" in out_all.stdout and "sess-test" in out_all.stdout,
          out_all.stdout[:300] + out_all.stderr[:200])
    # wrapper délègue
    jw = run_json(WRAP, "--arms", a, b, "--json", "--bootstrap", "200")
    check("wrapper: délègue", jw["verdict_cout"] == "coût par draw en baisse", jw.get("verdict_cout"))
    # absent -> n/a, pas de traceback
    out = subprocess.run([sys.executable, TOOL, "--arms", os.path.join(tmp, "nope"),
                          os.path.join(tmp, "nope2"), "--bootstrap", "20"],
                         capture_output=True, text=True, timeout=60)
    check("absent: tolérant", "Traceback" not in out.stderr and "n/a" in out.stdout,
          out.stdout[:200] + out.stderr[:200])
    print("%d/%d ok" % (CASES - FAILS, CASES))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
