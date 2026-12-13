#!/usr/bin/env python3
"""Tests de scripts/xbox-verdict.py -- l'arbitre de nos conclusions.

Aucune console, aucun run, aucun reseau : journaux reels deja telecharges si
presentes, sinon synthetiques. Ce fichier verifie trois choses que l'outil
affirme et qui, si elles sont fausses, rendent tout le reste faux :

  1. la cadence : un recalcul independant (autre regex, autre boucle) doit
     retrouver n, p50, p95, >=50/min et >=60/min a 1 % pres ;
  2. l'isolation des runs : deux runs concatenes dans un `ps3base.log` ne se
     melangent pas (le second repart a 0) ;
  3. l'OSD : une capture sans panneau ne vaut PAS « bande rouge vide ».

Usage : python3 scripts/test_xbox_verdict.py
"""
from __future__ import annotations

import glob
import importlib.util
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-verdict.py")
LOG_DIR = "/tmp/opencode/logs"
SHOT_GLOB = "/tmp/opencode/shots/run-*-shot-*.png"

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


def load_tool():
    spec = importlib.util.spec_from_file_location("xbox_verdict", TOOL)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# --- recalcul independant : ancre sur l'horodatage, regex differente, boucle
# --- differente, percentile par la meme definition lineaire mais code a part.

INDEP_RE = re.compile(r"^[IVDWE]\s+(\d+\.\d+)\s+\[[^\]]*\]\s+.*?"
                      r"submit\s*\(\s*frame\s*\)\s*:\s*enter\s*$", re.IGNORECASE)


def indep(path, window=180.0):
    ts = []
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            m = INDEP_RE.match(line.rstrip("\n"))
            if m:
                ts.append(float(m.group(1)))
    if len(ts) < 2:
        return {"n": 0}
    last = ts[-1]
    sel = [t for t in ts if t >= last - window]
    gaps = sorted((b - a) * 1000.0 for a, b in zip(sel, sel[1:]))
    if not gaps:
        return {"n": 0}
    span = sel[-1] - sel[0]

    def pct(q):
        pos = (len(gaps) - 1) * q
        lo = int(pos)
        hi = min(lo + 1, len(gaps) - 1)
        return gaps[lo] * (1 - (pos - lo)) + gaps[hi] * (pos - lo)

    mins = span / 60.0
    g50 = sum(1 for g in gaps if g >= 50.0)
    g60 = sum(1 for g in gaps if g >= 60.0)
    return {"n": len(sel), "p50": pct(.5), "p95": pct(.95),
            "ge_50_per_min": g50 / mins if mins else None,
            "ge_60_per_min": g60 / mins if mins else None}


def close(a, b, tol=0.01):
    if a is None or b is None:
        return a is b
    if b == 0:
        return a == 0
    return abs(a - b) <= tol * abs(b)


def main():
    v = load_tool()
    tmp = tempfile.mkdtemp(prefix="xbox-verdict-test-", dir="/tmp/opencode")

    # ---- 0. le selftest interne de l'outil --------------------------------
    p = subprocess.run([sys.executable, TOOL, "--selftest"],
                       capture_output=True, text=True, timeout=300)
    check("selftest interne", p.returncode == 0 and "selftest OK" in p.stdout,
          p.stdout.strip().splitlines()[-1:] or p.stderr[-200:])

    # ---- 1. recalcul independant sur les journaux reels -------------------
    logs = sorted(glob.glob(os.path.join(LOG_DIR, "*.log")))[:0]
    for name in ("211-pipewarm-1320.log", "210-methodprof-1325.log",
                 "194-runframes-1215.log", "198-runframes-1310.log"):
        path = os.path.join(LOG_DIR, name)
        if os.path.exists(path):
            logs.append(path)
    if not logs:
        print("skip - recalcul independant (aucun journal dans %s)" % LOG_DIR)
    for path in logs:
        got = v.measure_log(path, 180.0)
        ref = indep(path, 180.0)
        name = os.path.basename(path)
        check("%s n" % name, got["n"] == ref["n"], "%s != %s" % (got["n"], ref["n"]))
        for key in ("p50", "p95", "ge_50_per_min", "ge_60_per_min"):
            check("%s %s" % (name, key), close(got[key], ref[key]),
                  "%s != %s (independant)" % (got[key], ref[key]))

    # ---- 2. deux runs concatenes -----------------------------------------
    def blk(start, dur, gap_ms):
        out, t = [], start
        while t < start + dur:
            out.append("I %12.6f [ 1] wgpu: submit(frame): enter\n" % t)
            t += gap_ms / 1000.0
        return "".join(out)

    two = Path(tmp) / "two.log"
    two.write_text("I 0.1 [ 1] build: id A\n" + blk(3.0, 200.0, 20.0)
                   + "I 0.1 [ 1] build: id B\n" + blk(0.1, 100.0, 30.0))
    m = v.measure_log(two, 180.0)
    check("deux runs : runs=2", m["runs"] == 2, m["runs"])
    check("deux runs : seul le dernier compte",
          3330 <= m["n"] <= 3340, "n=%s (attend 3334, pas 13334)" % m["n"])
    check("deux runs : p50 du dernier run", close(m["p50"], 30.0, 0.02), m["p50"])
    fr, _cv, _ch = v.read_draw_stream(two)
    check("deux runs : flux draws coupe aussi", len(fr) == m["n"], len(fr))

    # ---- 3. OSD : sans panneau, la bande n'est pas « vide » --------------
    black = Path(tmp) / "black.png"
    v.write_png(black, 320, 200, bytearray(320 * 200 * 3))
    w, h, rgb = v.read_png(black)
    band = v.measure_band(w, h, rgb)
    perfect = {"n": 4000, "p50": 37.0, "ge_50": 0, "ge_60": 0,
               "ge_50_per_min": 0.0, "ge_60_per_min": 0.0}
    verdict, checks, _ = v.judge(perfect, {"fps": None, "decoded": []}, band)
    check("capture noire + cadence parfaite = KO", verdict == "KO", verdict)
    check("capture noire : band_empty faux", checks["band_empty"] is False, checks)

    # ---- 4. captures reelles : geometrie de la bande ---------------------
    shots = sorted(glob.glob(SHOT_GLOB))
    seen = 0
    for shot in shots:
        try:
            w, h, rgb = v.read_png(shot)
        except ValueError:
            continue
        if w != 1920:
            continue
        b = v.measure_band(w, h, rgb)
        if not b["present"]:
            continue
        seen += 1
        check("%s bande y336-365" % os.path.basename(shot)[-14:],
              b["y0"] == 336 and b["y1"] == 365, (b["y0"], b["y1"]))
        if seen >= 3:
            break
    if not shots:
        print("skip - geometrie de la bande (aucune capture)")

    # ---- 5. draws absent : bande ignoree --------------------------------
    nod = Path(tmp) / "nodraws.log"
    nod.write_text(blk(1.0, 40.0, 40.0))
    c = v.measure_content(nod, 600.0, v.DEFAULT_CONTENT_BAND)
    check("draws absent : bande ignoree",
          c["band_applied"] is False and c["kept_pct"] is None, c)

    # ---- 5b. selection par IMAGE, pas par moyenne de fenetre ------------
    check("portee publiee = image",
          v.measure_content(nod, 600.0, v.DEFAULT_CONTENT_BAND)["band_scope"]
          == "image")
    imgs = v.content_images([1.0, 2.0, 3.0, 4.0], [(0.0, 0), (4.0, 16000)])
    check("une valeur de draws par image",
          [i for (i, _d) in imgs] == [1, 2, 3]
          and all(abs(d - 4000.0) < 1e-6 for (_i, d) in imgs), imgs)

    # alternance 900/1300 a duree constante : aucune image dans 950-1150.
    # Une moyenne de 8 intervalles donnerait 1100 et retiendrait 100 %.
    alt = Path(tmp) / "alt.log"
    lines, t, cum = [], 0.0, 0
    for i in range(400):
        d = 900 if i % 2 == 0 else 1300
        t += 0.020
        cum += d
        lines.append("I %12.6f [ 1] wgpu: submit(frame): enter\n" % t)
        lines.append("I %12.6f [ 1] drawprof2: x (per draw, %d draws)\n"
                     % (t, cum))
    alt.write_text("".join(lines))
    ca = v.measure_content(alt, 600.0, v.DEFAULT_CONTENT_BAND)
    check("alternance 900/1300 : 0 % dans la bande",
          ca["band_applied"] and ca["kept_pct"] == 0.0 and ca["kept"] == 0,
          "%s (%s/%s)" % (ca["kept_pct"], ca["kept"], ca["n_images"]))
    check("alternance : p50 non calcule sur du vide", ca["p50"] is None, ca["p50"])

    # ---- 5c. kept_pct porte sur des images ------------------------------
    scene = Path(tmp) / "scene.log"
    lines, t, cum = [], 0.0, 0
    for i in range(300):
        d = 1000 if i % 3 else 1450
        t += 0.020
        cum += d
        lines.append("I %12.6f [ 1] wgpu: submit(frame): enter\n" % t)
        lines.append("I %12.6f [ 1] drawprof2: x (per draw, %d draws)\n"
                     % (t, cum))
    scene.write_text("".join(lines))
    cs = v.measure_content(scene, 600.0, v.DEFAULT_CONTENT_BAND)
    check("kept_pct = kept/n_images",
          cs["n_images"] > 0 and 0.60 < cs["kept"] / cs["n_images"] < 0.72
          and cs["kept_pct"] == round(100.0 * cs["kept"] / cs["n_images"], 1),
          "%s %s/%s img=%s" % (cs["kept_pct"], cs["kept"], cs["n_images"],
                               cs["n_images"]))
    check("kept_img_pct est le meme nombre",
          cs["kept_img_pct"] == cs["kept_pct"],
          (cs["kept_img_pct"], cs["kept_pct"]))

    # ---- 6. log le plus recent ------------------------------------------
    check("artefact le plus recent",
          v.newest_artifact([{"id": 1}, {"id": 9}])["id"] == 9)
    check("artefact sans id : le dernier",
          v.newest_artifact([{"name": "a"}, {"name": "b"}])["name"] == "b")

    print("%d cas, %d echec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
