#!/usr/bin/env python3
"""Test synthétique vérifié à la main pour frametimeline_report.py.

Fixture (ms, calculés à la main) — interprétation du contrat :
  frame 0 séquentiel/sérialisation : production [0,10] puis draw [30,40]
    -> production=10, gap_prod_to_draw=+20 (serialisation=20), draw=10,
       gap_draw_to_flip=0 (flip_req=40), flip_wait=0 (flip_done=40),
       vblank_align=0 (vblank=40), overlap=0, span=40.
  frame 1 recouvré/sans attente : production [40,50], draw [45,55]
    -> production=10, gap=-5 (serialisation=0), draw=10,
       gap_draw_to_flip=0 (flip_req=55), flip_wait=5 (flip_done=60),
       vblank_align=10 (vblank=50), overlap=5, span=20,
       cov prod=50 %, cov draw=50 %.
  frame 2 flip tardif/attente flip : production [60,70], draw [70,80]
    -> production=10, gap=0 (serialisation=0), draw=10,
       gap_draw_to_flip=20 (flip_req=100), flip_wait=10 (flip_done=110),
       vblank_align=0 (vblank=110), overlap=0, span=50.
frame_gap (flip_done) : f1=60-40=20 (<33,4), f2=110-60=50 (>=50, lent).
Poste dominant f2 : attente_flip=20 (production=10, serialisation=0,
draw=10, vblank=10).
"""
import csv
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "frametimeline_report.py")

HEADER = ["frame", "prod_start_ms", "prod_end_ms", "draw_start_ms",
          "draw_end_ms", "flip_req_ms", "flip_done_ms", "vblank_tick_ms"]
ROWS = [
    [0, 0, 10, 30, 40, 40, 40, 40],
    [1, 40, 50, 45, 55, 55, 60, 50],
    [2, 60, 70, 70, 80, 100, 110, 110],
]
EXPECT_PROD = [10.0, 10.0, 10.0]
EXPECT_GAP_PD = [20.0, -5.0, 0.0]
EXPECT_SER = [20.0, 0.0, 0.0]
EXPECT_DRAW = [10.0, 10.0, 10.0]
EXPECT_GAP_DF = [0.0, 0.0, 20.0]
EXPECT_WAIT = [0.0, 5.0, 10.0]
EXPECT_VB = [0.0, 10.0, 0.0]
EXPECT_OVL = [0.0, 5.0, 0.0]
EXPECT_GAPS = [None, 20.0, 50.0]


def close(a, b, tol=1e-9):
    return a is not None and b is not None and abs(a - b) <= tol


def main():
    fails = []

    def check(name, cond, detail=""):
        print("%s %s %s" % ("OK  " if cond else "FAIL", name, detail))
        if not cond:
            fails.append(name)

    with tempfile.TemporaryDirectory() as td:
        csv_path = os.path.join(td, "frametimeline.csv")
        with open(csv_path, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(HEADER)
            w.writerows(ROWS)
        jpath = os.path.join(td, "out.json")
        mpath = os.path.join(td, "out.md")
        cpath = os.path.join(td, "out.csv")
        r = subprocess.run(
            [sys.executable, TOOL, csv_path, "--check", "--json", jpath,
             "--markdown", mpath, "--csv", cpath],
            capture_output=True, text=True)
        check("exit 0 --check", r.returncode == 0,
              "rc=%d err=%s" % (r.returncode, r.stderr.strip()[:200]))
        check("markdown sur stdout", "Histogramme" in r.stdout)
        rep = json.load(open(jpath))
        slow = rep["slow_frames"]
        check("1 frame lente", len(slow) == 1, "n=%d" % len(slow))
        if len(slow) == 1:
            s = slow[0]
            check("frame lente = 2", s["frame"] == 2)
            check("dominant = attente_flip", s["dominant_post"] == "attente_flip",
                  "got %r" % s["dominant_post"])
            check("dominant_ms = 20", close(s["dominant_ms"], 20.0))
        hist = rep["histogram_frame_gap_ms"]
        check("hist <33,4 = 1", hist["lt_33_4"]["count"] == 1)
        check("hist [33,4,50) = 0", hist["33_4_to_50"]["count"] == 0)
        check("hist >=50 = 1", hist["ge_50"]["count"] == 1)
        check("hist 50 %", close(hist["lt_33_4"]["pct"], 50.0))
        gs = rep["stats_ms"]["frame_gap_ms"]
        check("gap mediane 35", close(gs["median"], 35.0))
        check("gap p95 48.5", close(gs["p95"], 48.5))
        check("gap p99 49.7", close(gs["p99"], 49.7))
        check("gap max 50", close(gs["max"], 50.0))
        dec = rep["decomposition_mean_ms"]
        check("moy prod 10", close(dec["production_ms"], 10.0))
        check("moy serialisation 20/3", close(dec["serialisation_ms"], 20.0 / 3.0))
        check("moy gap signe 15/3", close(dec["gap_prod_to_draw_ms"], 5.0))
        check("moy draw 10", close(dec["draw_ms"], 10.0))
        check("moy attente flip 20/3", close(dec["gap_draw_to_flip_ms"], 20.0 / 3.0))
        check("moy flip_wait 5", close(dec["flip_wait_ms"], 5.0))
        check("moy overlap 5/3", close(dec["overlap_ms"], 5.0 / 3.0))
        check("moy span 110/3", close(dec["span_ms"], 110.0 / 3.0))
        ov = rep["overlap"]
        check("overlap mediane prod 0", close(ov["median_prod_cov_pct"], 0.0))
        check("overlap mediane draw 0", close(ov["median_draw_cov_pct"], 0.0))
        check("overlap moy prod 50/3", close(ov["mean_prod_cov_pct"], 50.0 / 3.0))
        check("coherence OK", rep["coherence"]["ok"] is True,
              str(rep["coherence"]["errors"]))
        md = open(mpath).read()
        check("markdown fichier", "attente_flip" in md and "50" in md)
        rows = list(csv.DictReader(open(cpath)))
        check("csv 3 lignes", len(rows) == 3)
        for i, row in enumerate(rows):
            tag = "frame %d" % i
            check(tag + " production", close(float(row["production_ms"]), EXPECT_PROD[i]))
            check(tag + " gap_prod_to_draw", close(float(row["gap_prod_to_draw_ms"]), EXPECT_GAP_PD[i]))
            check(tag + " serialisation", close(float(row["serialisation_ms"]), EXPECT_SER[i]))
            check(tag + " draw", close(float(row["draw_ms"]), EXPECT_DRAW[i]))
            check(tag + " gap_draw_to_flip", close(float(row["gap_draw_to_flip_ms"]), EXPECT_GAP_DF[i]))
            check(tag + " flip_wait", close(float(row["flip_wait_ms"]), EXPECT_WAIT[i]))
            check(tag + " vblank_align", close(float(row["vblank_align_ms"]), EXPECT_VB[i]))
            check(tag + " overlap", close(float(row["overlap_ms"]), EXPECT_OVL[i]))
            got_gap = row["frame_gap_ms"]
            exp_gap = EXPECT_GAPS[i]
            if exp_gap is None:
                check(tag + " frame_gap vide", got_gap == "" or got_gap is None)
            else:
                check(tag + " frame_gap", close(float(got_gap), exp_gap))
        r1 = rows[1]
        check("frame1 cov prod 50", close(float(r1["overlap_prod_cov_pct"]), 50.0))
        check("frame1 cov draw 50", close(float(r1["overlap_draw_cov_pct"]), 50.0))

        # Cas d'erreur : frame dupliquée -> --check exit 1.
        bad = os.path.join(td, "bad.csv")
        with open(bad, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(HEADER)
            w.writerows([ROWS[0], ROWS[0], ROWS[1]])
        r2 = subprocess.run([sys.executable, TOOL, bad, "--check"],
                            capture_output=True, text=True)
        check("doublon -> exit 1", r2.returncode == 1, "rc=%d" % r2.returncode)
        check("doublon mentionne", "double" in r2.stdout)
        # Sans --check : exit 0 malgré l'erreur de cohérence.
        r3 = subprocess.run([sys.executable, TOOL, bad],
                            capture_output=True, text=True)
        check("sans --check -> exit 0", r3.returncode == 0, "rc=%d" % r3.returncode)
        # Entrée absente : exit 2.
        r4 = subprocess.run([sys.executable, TOOL, os.path.join(td, "absent.csv")],
                            capture_output=True, text=True)
        check("absent -> exit 2", r4.returncode == 2, "rc=%d" % r4.returncode)

    print("---")
    if fails:
        print("ECHECS: %d (%s)" % (len(fails), ", ".join(fails)))
        return 1
    print("TOUS LES TESTS PASSENT")
    return 0


if __name__ == "__main__":
    sys.exit(main())
