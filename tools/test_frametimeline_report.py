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
        check("hist5 <16,7 = 0", hist["lt_16_7"]["count"] == 0)
        check("hist5 [16,7,33,4) = 1", hist["16_7_to_33_4"]["count"] == 1)
        check("hist5 [50,66,7) = 1", hist["50_to_66_7"]["count"] == 1)
        check("hist5 >=66,7 = 0", hist["ge_66_7"]["count"] == 0)
        check("hist legacy <33,4 = 1", hist["lt_33_4"]["count"] == 1)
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
        # CSV factice : en-tête incomplet / valeurs absentes -> --check exit 1
        # (jamais « Coherence OK »), sans --check exit 0 (lisible).
        fake_cases = {
            "factice_frame_only": (["frame"], [[0], [1], [2]]),
            "factice_garbage_header": (["foo", "bar"], [[1, 2], [3, 4]]),
            "factice_missing_flip": (
                ["frame", "prod_start_ms", "prod_end_ms", "draw_start_ms",
                 "draw_end_ms"], [[0, 0, 10, 30, 40], [1, 40, 50, 45, 55]]),
            "factice_empty_values": (
                ["frame", "prod_start_ms", "prod_end_ms", "draw_start_ms",
                 "draw_end_ms", "flip_req_ms", "flip_done_ms"],
                [[0, "", "", "", "", "", ""], [1, "", "", "", "", "", ""]]),
        }
        for name, (hdr, data) in fake_cases.items():
            fp = os.path.join(td, name + ".csv")
            with open(fp, "w", newline="") as f:
                w = csv.writer(f)
                w.writerow(hdr)
                w.writerows(data)
            r5 = subprocess.run([sys.executable, TOOL, fp, "--check"],
                                capture_output=True, text=True)
            check(name + " --check exit 1", r5.returncode == 1,
                  "rc=%d out=%s" % (r5.returncode, r5.stdout[:200]))
            check(name + " jamais Coherence OK",
                  "Coherence: OK" not in r5.stdout)
            check(name + " mentionne en-tete",
                  "en-tete incomplet" in r5.stdout)
            r6 = subprocess.run([sys.executable, TOOL, fp],
                                capture_output=True, text=True)
            check(name + " sans --check exit 0", r6.returncode == 0,
                  "rc=%d" % r6.returncode)

    # En-tête exact sessionframes (perf/sessionframes c96b3134, 39 col. ns).
    test_sessionframes_header(check)
    print("---")
    if fails:
        print("ECHECS: %d (%s)" % (len(fails), ", ".join(fails)))
        return 1
    print("TOUS LES TESTS PASSENT")
    return 0


SF_HEADER = (
    "frame,buffer,flip_seq,prod_first_ns,prod_last_ns,put_first,put_last,"
    "put_first_ns,put_last_ns,draw_first_ns,draw_last_ns,submit_begin_ns,"
    "submit_end_ns,flip_req_ns,present_done_ns,flip_done_ns,vb_before_ns,"
    "vb_after_ns,packets,draws,production_ms,guest_put_span_ms,draw_ms,"
    "gap_draw_to_submit_ms,submit_span_ms,present_tail_ms,"
    "gap_submit_to_flipreq_ms,flip_wait_ms,vblank_align_ms,vblank_lag_ms,"
    "gap_ms,put_wait_us,sema_wait_us,sync_wait_us,stageu_us,submit_us,"
    "live_flush_us,sum_segments_ms,residual_ms").split(",")


def sf_row(f, p0, p1, d0, d1, s0, s1, frq, fd, waits, resid, gap):
    def ms(x):
        return round(x * 1e-6, 3)
    pw, sw, syw, st, sub, lf = waits
    seg = round(gap - resid, 3)
    return [f, 1, f, p0, p1, 0, 36864, p0, p1, d0, d1, s0, s1, frq, s1, fd,
            fd + 1000000, fd + 8000000, 1200, 180, ms(p1 - p0), ms(p1 - p0),
            ms(d1 - d0), ms(s0 - d1), ms(s1 - s0), 0.0, ms(frq - s1),
            ms(fd - frq), 8.0, -1.0, gap, pw, sw, syw, st, sub, lf,
            seg, resid]


def test_sessionframes_header(check):
    """10 images (calme/série/recouvrement/flip tardif/spike) en-tête réel ;
    puis résidu > seuil et frame manquante -> exit 1 (--check)."""
    specs = [
        # p0,p1,d0,d1,s0,s1,frq,fd,waits,resid,gap fournie (0 en ligne 1)
        (0, 10000000, 12000000, 15000000, 15500000, 16000000, 16500000,
         16700000, (500, 200, 100, 300, 500, 0), -4.0, 0.0),
        (16700000, 24700000, 25700000, 30700000, 31200000, 31700000,
         32200000, 33400000, (800, 0, 0, 200, 500, 0), 0.8, 16.7),
        (33400000, 45400000, 40400000, 48400000, 48900000, 49400000,
         50000000, 50100000, (200, 100, 0, 100, 500, 0), 0.5, 16.7),
        (50100000, 56100000, 57100000, 61100000, 61600000, 62100000,
         63100000, 83100000, (1000, 500, 0, 200, 500, 0), 1.2, 33.0),
        (83100000, 93100000, 94100000, 104100000, 104600000, 105100000,
         105600000, 143100000, (45000, 5000, 0, 500, 500, 0), 1.0, 60.0),
    ]
    t = 143100000
    for _ in range(5):
        specs.append((t, t + 6000000, t + 7000000, t + 10000000,
                      t + 10500000, t + 11000000, t + 11500000,
                      t + 16700000, (400, 100, 0, 100, 500, 0), 0.3, 16.7))
        t += 16700000
    rows = [sf_row(i + 1, *s) for i, s in enumerate(specs)]
    with tempfile.TemporaryDirectory() as td:
        def write(name, data):
            p = os.path.join(td, name)
            with open(p, "w", newline="") as f:
                w = csv.writer(f)
                w.writerow(SF_HEADER)
                w.writerows(data)
            return p

        def run(path):
            return subprocess.run([sys.executable, TOOL, path, "--check",
                                   "--json", os.path.join(td, "sf.json")],
                                  capture_output=True, text=True)

        good = write("sf.csv", rows)
        r = run(good)
        check("sf exit 0", r.returncode == 0, "rc=%d %s"
              % (r.returncode, r.stdout[:300]))
        rep = json.load(open(os.path.join(td, "sf.json")))
        check("sf raw_columns", rep["input"]["raw_columns"] == [
            "draw_end", "draw_start", "flip_done", "flip_req", "frame",
            "prod_end", "prod_start", "vblank", "vblank_next"],
            str(rep["input"]["raw_columns"]))
        check("sf residual mediane", close(rep["residual_ms"]["median"], 0.3),
              str(rep["residual_ms"]))
        check("sf une lente (spike)", len(rep["slow_frames"]) == 1
              and rep["slow_frames"][0]["frame"] == 5
              and close(rep["slow_frames"][0]["frame_gap_ms"], 60.0),
              str(rep["slow_frames"]))
        check("sf coherence OK", rep["coherence"]["ok"] is True)
        # Résidu au-dessus du seuil (identité seg+resid=gap préservée).
        bad = [row[:] for row in rows]
        gi, si, ri = SF_HEADER.index("gap_ms"), SF_HEADER.index(
            "sum_segments_ms"), SF_HEADER.index("residual_ms")
        bad[2][ri] = 9.0
        bad[2][si] = round(bad[2][gi] - 9.0, 3)
        r2 = run(write("sf_bad.csv", bad))
        check("sf resid>seuil exit 1", r2.returncode == 1,
              "rc=%d" % r2.returncode)
        check("sf resid mentionne", "residual_ms" in r2.stdout)
        # Frame manquante -> exit 1.
        miss = [row for row in rows if row[0] != 7]
        r3 = run(write("sf_miss.csv", miss))
        check("sf frame manquante exit 1", r3.returncode == 1,
              "rc=%d" % r3.returncode)


if __name__ == "__main__":
    sys.exit(main())
