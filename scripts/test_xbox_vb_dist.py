#!/usr/bin/env python3
"""Tests synthétiques de xbox-vb-dist.py — aucune console, aucun run.

Fabrique des manches synthétiques (frames.bin GFRM1/GVBS1 binaires,
ps3base.log avec injections vpad + lignes framebudget vb=, frametimeline.csv
et buckets hist_*) puis vérifie : distribution et IC de Wilson, verdict
A/B sur ≥3 vb (amélioration nette / neutre), source estimée étiquetée,
incomparabilité exact-vs-estimé, cohérence hist_* (conforme et écart signalé),
fenêtre marche, et sortie JSON.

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
TOOL = os.path.join(HERE, "xbox-vb-dist.py")
MAGIC = b"GFRM1\x00\x00\x00"
GFRM = struct.Struct("<d12f6I")
GVBS = struct.Struct("<4q3q2Q2I")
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
        print("FAIL %s - %s %s" % (CASES, name, detail), file=sys.stderr)


def run_tool(args):
    p = subprocess.run([sys.executable, TOOL] + list(args),
                       capture_output=True)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def wilson_brut(k, n, z=1.959963984540054):
    p = k / n
    d = 1.0 + z * z / n
    c = (p + z * z / (2.0 * n)) / d
    h = z * math.sqrt(p * (1.0 - p) / n + z * z / (4.0 * n * n)) / d
    return (c - h, c + h)


def write_frames_bin(path, rows, paired=False):
    """rows : [(t, gap, draws, nb_vb|None)] ; paired → paires GFRM/GVBS."""
    out = bytearray(MAGIC)
    for (t, gap, draws, nb) in rows:
        out += GFRM.pack(float(t), float(gap), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, int(draws), 0, 0, 0, 0, 0)
        if paired:
            out += GVBS.pack(int(t * 1e9), 0, 0, int(t * 1e9), 0, 0, 0,
                             int(nb if nb is not None else 2), 1000, 0, 0)
    with open(path, "wb") as fh:
        fh.write(bytes(out))


def write_leg(root, name, vb_list, gaps=None, with_gaps=True,
              ly_t=10.0, paired=False, log_vb=None, inject=True):
    """Manche : t croissants dans la fenêtre [ly_t+5.2, ly_t+62.2].

    vb_list : vb par image (log) ; gaps dérivés si non fournis (vb*VB_MS).
    """
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    n = len(vb_list)
    if gaps is None:
        gaps = [float(v) * VB_MS for v in vb_list]
    assert len(gaps) == n
    rows = [(ly_t + 6.0 + 0.05 * i, gaps[i], 100, vb_list[i]) for i in range(n)]
    write_frames_bin(os.path.join(leg, "frames.bin"), rows, paired=paired)
    log_vb = vb_list if log_vb is None else log_vb
    lines = []
    if inject:
        lines.append("I   %.6f [ 100] input: vpad file: ly- at 0.20s for 62.00s"
                     % ly_t)
    for i, vb in enumerate(log_vb):
        lines.append(
            "I   %.6f [ 200] wgpu: framebudget: f=%d draws=1 draw_ms=1.000 "
            "top1_ms=1.000 top5_ms=1.000 submit_ms=0.100 wait_ms=1.000 vb=%d "
            "total_ms=%.3f" % (rows[i][0], i, vb, gaps[i]))
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    return leg


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # --- Wilson pur : valeur connue (k=50, n=100 → IC95 ≈ [0.403,0.597])
        lo, hi = wilson_brut(50, 100)
        check("Wilson(50/100) ≈ [40,3 ; 59,7] %",
              abs(lo - 0.403) < 0.005 and abs(hi - 0.597) < 0.005,
              "%.4f/%.4f" % (lo, hi))

        # --- Session A/B log : A ≥3vb=60 %, B ≥3vb=30 % (n=200/bras) → amélioration
        root = os.path.join(tmp, "sess1")
        os.makedirs(root)
        va = [2] * 80 + [3] * 60 + [4] * 60          # ≥3 = 120/200 = 60 %
        vb = [1] * 20 + [2] * 120 + [3] * 40 + [4] * 20  # ≥3 = 60/200 = 30 %
        write_leg(root, "A", va)
        write_leg(root, "B", vb)
        rc, out = run_tool([root])
        check("A/B log nets -> amélioration (exit 0)",
              rc == 0 and "amélioration" in out, out)
        check("fractions affichées A 60,0 % / B 30,0 % (≥3 vb)",
              "60.0%" in out and "30.0%" in out, out)
        rc, out = run_tool([root, "--json"])
        try:
            doc = json.loads(out)
            comp = doc["comparaison"]
            ok = (doc["bras"]["A"]["dist"]["ge3vb"]["pct"] == 60.0
                  and doc["bras"]["B"]["dist"]["ge3vb"]["pct"] == 30.0
                  and comp["verdict"] == "amélioration"
                  and comp["diff"] is not None
                  and comp["diff"]["ic95_pct"][1] < 0
                  and comp["z"] is not None and comp["p_value"] is not None)
        except Exception:
            ok = False
        check("--json A/B cohérent (pct, verdict, IC Newcombe, z/p)", ok, out)

        # --- Bras identiques -> neutre
        root2 = os.path.join(tmp, "sess2")
        os.makedirs(root2)
        same = [2] * 100 + [3] * 100
        write_leg(root2, "A", same)
        write_leg(root2, "B", same)
        rc, out = run_tool([root2])
        check("bras identiques -> neutre (exit 0)",
              rc == 0 and "verdict : neutre" in out, out)

        # --- B pire -> dégradation
        root3 = os.path.join(tmp, "sess3")
        os.makedirs(root3)
        write_leg(root3, "A", [2] * 160 + [3] * 40)
        write_leg(root3, "B", [2] * 40 + [3] * 160)
        rc, out = run_tool([root3])
        check("B pire -> dégradation (exit 0)",
              rc == 0 and "dégradation" in out, out)

        # --- Source gap estimée seule : étiquetée, jamais « exact »
        leg = os.path.join(tmp, "gaponly")
        os.makedirs(leg)
        gap_list = [2 * VB_MS] * 50 + [3 * VB_MS] * 50
        rows = [(16.0 + 0.05 * i, gap_list[i], 100, None) for i in range(100)]
        write_frames_bin(os.path.join(leg, "frames.bin"), rows, paired=False)
        with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
            fh.write("I   10.000000 [ 100] input: vpad file: ly- at 0.20s "
                     "for 62.00s\n")
        rc, out = run_tool([leg, "--window", "all"])
        check("gap seul -> estimé étiqueté (pas « exact »)",
              rc == 0 and "estimé" in out, out)
        rc, out = run_tool([leg, "--window", "all", "--json"])
        try:
            doc = json.loads(out)
            dist = doc["legs"][os.path.basename(leg)]["dist"]
            ok = doc["legs"][os.path.basename(leg)]["source"] == "gap" \
                and dist["vb2"]["pct"] == 50.0 and dist["vb3"]["pct"] == 50.0
        except Exception:
            ok = False
        check("--json gap : source=gap, 2vb/3vb=50 %", ok, out)

        # --- Exact vs estimé : incomparable -> indéterminée (exit 3)
        root4 = os.path.join(tmp, "sess4")
        os.makedirs(root4)
        write_leg(root4, "A", [2] * 100 + [3] * 100)          # log exact
        legb = os.path.join(root4, "B")
        os.makedirs(legb)
        rows = [(16.0 + 0.05 * i, 2 * VB_MS, 100, None) for i in range(200)]
        write_frames_bin(os.path.join(legb, "frames.bin"), rows, paired=False)
        with open(os.path.join(legb, "ps3base.log"), "w", encoding="utf-8") as fh:
            fh.write("I   10.000000 [ 100] input: vpad file: ly- at 0.20s "
                     "for 62.00s\n")
        rc, out = run_tool([root4])
        check("exact vs estimé -> indéterminée (exit 3)",
              rc == 3 and "indéterminée" in out and "incomparables" in out, out)

        # --- GVBS1 apparié : source gvbs exacte prioritaire
        leg5 = os.path.join(tmp, "paired")
        vb5 = [2] * 60 + [4] * 40
        write_leg(tmp, "paired", vb5, gaps=[2 * VB_MS] * 100,
                  ly_t=10.0, paired=True)
        rc, out = run_tool([leg5, "--json"])
        try:
            doc = json.loads(out)
            lg = doc["legs"]["paired"]
            ok = lg["source"] == "gvbs" and lg["exact"] is True \
                and lg["dist"]["ge4vb"]["pct"] == 40.0
        except Exception:
            ok = False
        check("GVBS1 -> source=gvbs exact, ≥4vb=40 %", ok, out)

        # --- hist_* conforme puis écart signalé
        leg6 = os.path.join(tmp, "histok")
        gaps6 = [10.0] * 10 + [20.0] * 40 + [40.0] * 30 + [60.0] * 10 \
            + [80.0] * 10
        vb6 = [1] * 10 + [2] * 40 + [3] * 30 + [4] * 10 + [5] * 10
        write_leg(tmp, "histok", vb6, gaps=gaps6, ly_t=10.0)
        with open(os.path.join(leg6, "frametimeline-summary.txt"), "w",
                  encoding="utf-8") as fh:
            fh.write("frames=100 hist_lt16_7=10 hist_16_7_33_4=40 "
                     "hist_33_4_50=30 hist_50_66_7=10 hist_ge66_7=10 "
                     "hist_total=100\n")
        rc, out = run_tool([leg6])
        check("hist_* conforme signalée", "conforme" in out, out)
        with open(os.path.join(leg6, "frametimeline-summary.txt"), "w",
                  encoding="utf-8") as fh:
            fh.write("frames=100 hist_lt16_7=11 hist_16_7_33_4=40 "
                     "hist_33_4_50=30 hist_50_66_7=10 hist_ge66_7=10 "
                     "hist_total=100\n")
        rc, out = run_tool([leg6])
        check("hist_* écart signalé bucket par bucket",
              "ÉCARTS" in out and "lt16_7" in out, out)

        # --- Fenêtre marche : images hors fenêtre exclues (log)
        leg7 = os.path.join(tmp, "win")
        os.makedirs(leg7)
        rows7 = []
        lines7 = ["I   10.000000 [ 100] input: vpad file: ly- at 0.20s "
                  "for 62.00s"]
        # 10 images à vb=5 AVANT la fenêtre (t=12), 90 à vb=2 dedans (t>=15.2)
        for i in range(10):
            t = 12.0 + 0.05 * i
            rows7.append((t, 5 * VB_MS, 100, None))
            lines7.append("I   %.6f [ 200] wgpu: framebudget: f=%d draws=1 "
                          "draw_ms=1.000 top1_ms=1.000 top5_ms=1.000 "
                          "submit_ms=0.100 wait_ms=1.000 vb=5 total_ms=%.3f"
                          % (t, i, 5 * VB_MS))
        for i in range(90):
            t = 16.0 + 0.05 * i
            rows7.append((t, 2 * VB_MS, 100, None))
            lines7.append("I   %.6f [ 200] wgpu: framebudget: f=%d draws=1 "
                          "draw_ms=1.000 top1_ms=1.000 top5_ms=1.000 "
                          "submit_ms=0.100 wait_ms=1.000 vb=2 total_ms=%.3f"
                          % (t, 10 + i, 2 * VB_MS))
        write_frames_bin(os.path.join(leg7, "frames.bin"), rows7, paired=False)
        with open(os.path.join(leg7, "ps3base.log"), "w", encoding="utf-8") as fh:
            fh.write("\n".join(lines7) + "\n")
        rc, out = run_tool([leg7, "--json"])
        try:
            doc = json.loads(out)
            lg = doc["legs"]["win"]
            ok = lg["dist"]["n"] == 90 and lg["dist"]["vb2"]["pct"] == 100.0
        except Exception:
            ok = False
        check("fenêtre marche exclut le hors-fenêtre (n=90, 2vb=100 %)", ok, out)

        # --- CSV seul : source csv estimée, span complet
        leg8 = os.path.join(tmp, "csvonly")
        os.makedirs(leg8)
        with open(os.path.join(leg8, "frametimeline.csv"), "w",
                  encoding="utf-8", newline="") as fh:
            fh.write("frame,gap_ms\n")
            for i in range(100):
                fh.write("%d,%.3f\n" % (i, 2 * VB_MS if i < 70 else 3 * VB_MS))
        rc, out = run_tool([leg8, "--window", "all", "--json"])
        try:
            doc = json.loads(out)
            lg = doc["legs"]["csvonly"]
            ok = lg["source"] == "csv" and lg["dist"]["vb2"]["pct"] == 70.0
        except Exception:
            ok = False
        check("csv seul -> source=csv estimé, 2vb=70 %", ok, out)

        # --- Format standard en tête : ≥3 vb, ≥4 vb, verdict (VERDICT-VB.md)
        rc, out = run_tool([root])
        lines = out.splitlines()
        ok_head = (len(lines) >= 4 and lines[1].startswith("vb : ≥3 vb")
                   and lines[2].startswith("vb : ≥4 vb")
                   and lines[3].startswith("verdict :")
                   and "objectif final ≥3 vb ≈ 0" in lines[3]
                   and "jamais présenté comme objectif atteint" in lines[3])
        check("tête standard 3 lignes (≥3 vb / ≥4 vb / verdict)", ok_head, out)
        rc, out = run_tool([root, "--json"])
        try:
            doc = json.loads(out)
            ok_json = (len(doc["vb_lines"]) == 3
                       and doc["comparaison"]["diff_ge4"] is not None)
        except Exception:
            ok_json = False
        check("--json vb_lines (3 lignes) + diff_ge4", ok_json, out)
        rc, out = run_tool([root4])
        check("sources différentes -> Δ refusé sur les lignes vb",
              "Δ refusé" in out and "source=" in out, out)

        # --- Appariement draws (REGIMES) : composition pure, couverture,
        #     verdict non concluant, bras unique, draws absent
        def write_draws_leg(root, name, spec, ly_t=10.0):
            """spec : [(nb_images, draws, vb)] ; t croissants dès ly_t+6."""
            leg = os.path.join(root, name)
            os.makedirs(leg, exist_ok=True)
            rows, t = [], ly_t + 6.0
            for (cnt, draws, vb) in spec:
                for _i in range(cnt):
                    rows.append((t, float(vb) * VB_MS, draws, None))
                    t += 0.05
            write_frames_bin(os.path.join(leg, "frames.bin"), rows,
                             paired=False)
            with open(os.path.join(leg, "ps3base.log"), "w",
                      encoding="utf-8") as fh:
                fh.write("I   %.6f [ 100] input: vpad file: ly- at 0.20s "
                         "for 62.00s\n" % ly_t)
            return leg

        # composition pure : même taux ≥3vb (60 %) à draws=1000 des deux
        # côtés ; brut A=48 % (200×1000 + 50×2000@2vb) B=92 % (50×1000 +
        # 200×2000@3vb) ; bande commune [900..1100] → 60/60, couverture
        # B=20 % < 50 % ⇒ non concluant (charge non comparable), exit 3
        rootm = os.path.join(tmp, "match1")
        os.makedirs(rootm)
        ra = [(120, 1000, 3), (80, 1000, 2), (50, 2000, 2)]
        rb = [(30, 1000, 3), (20, 1000, 2), (200, 2000, 3)]
        write_draws_leg(rootm, "A", ra)
        write_draws_leg(rootm, "B", rb)
        rc, out = run_tool([rootm, "--match-draws"])
        check("apparié compositionnel 60/60 mais couverture B<50 % "
              "-> non concluant (exit 3)",
              rc == 3 and "non concluant (charge non comparable)" in out
              and "60.0%" in out and "92.0%" in out
              and "couverture" in out, out)
        rc, out = run_tool([rootm, "--match-draws", "--json"])
        try:
            doc = json.loads(out)
            m = doc["appariement_draws"]
            am, bm = m["arms"]["A"], m["arms"]["B"]
            ok = (m["median_commune"] == 1000.0
                  and am["dist"]["ge3vb"]["pct"] == 60.0
                  and bm["dist"]["ge3vb"]["pct"] == 60.0
                  and am["coverage_pct"] == 80.0
                  and bm["coverage_pct"] == 20.0
                  and m["verdict"] == "non concluant (charge non comparable)"
                  and len(doc["vb_lines"]) == 5
                  and doc["legs"]["A"]["late_draws"] is not None)
        except Exception:
            ok = False
        check("--json appariement : médiane/bande/couvertures/verdict",
              ok, out)
        # draws tardif toujours affiché (contrôle REGIMES) même sans flag
        rc, out = run_tool([rootm])
        check("draws/img tardif systématique (sans --match-draws)",
              "draws/img tardif=" in out and "verdict apparié" not in out,
              out)
        # bras unique + appariement (médiane du bras)
        leg_u = write_draws_leg(tmp, "uniq", [(120, 1000, 3), (80, 1000, 2),
                                              (50, 2000, 2)])
        rc, out = run_tool([leg_u, "--match-draws", "--json"])
        try:
            doc = json.loads(out)
            m = doc["appariement_draws"]
            ok = (doc["verdict"].startswith("indéterminée")
                  and len(doc["vb_lines"]) == 4
                  and "apparié" in doc["vb_lines"][2])
        except Exception:
            ok = False
        check("bras unique + appariement descriptif (pas de Δ)", ok, out)
        # draws absent (0) : appariement refusé, jamais inventé
        leg_z = write_draws_leg(tmp, "zero", [(120, 0, 2), (80, 0, 2)])
        rc, out = run_tool([leg_z, "--match-draws", "--json"])
        try:
            doc = json.loads(out)
            m = doc["appariement_draws"]
            ok = (m["verdict"] == "non concluant (charge non comparable)"
                  and "inexploitable" in m["raison"] and rc == 3)
        except Exception:
            ok = False
        check("draws=0 -> appariement refusé (non concluant, exit 3)",
              ok, out)

        # --- LATE-ALIGN : tardif = moitié de la fenêtre demandée
        # 20 s : records 0-9 s draws=800, 10-20 s draws=1200 → tardif=1200
        # (ancien LATE_S=20 : vide). 62 s : 0-30 s=800, 31-62 s=1200.
        def write_late_leg(root, name, ly_for, n1=120, n2=120):
            # fenêtre [15,2 ; 10,2+for] ; 1ʳᵉ moitié draws=800, 2ᵉ =1200
            leg = os.path.join(root, name)
            os.makedirs(leg, exist_ok=True)
            lo, hi = 15.2, 10.2 + ly_for
            mid = lo + (hi - lo) / 2.0
            rows = []
            for i in range(n1):
                rows.append((lo + (mid - lo) * i / n1, 2 * VB_MS, 800, None))
            for i in range(n2):
                rows.append((mid + (hi - mid) * i / n2, 2 * VB_MS, 1200, None))
            write_frames_bin(os.path.join(leg, "frames.bin"), rows, paired=False)
            with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
                fh.write("I   10.000000 [ 100] input: vpad file: ly- at 0.20s "
                         "for %.2fs\n" % ly_for)
            return leg

        leg20 = write_late_leg(tmp, "late20", 25.0)
        rc, out = run_tool([leg20, "--json"])
        try:
            ld = json.loads(out)["legs"]["late20"]["late_draws"]
            ok = ld["draws_per_image_tardif"] == 1200.0 \
                and ld["n_tardif"] == 120 and ld["n_late_suffisant"] is True \
                and ld["late_s"] == 10.0 and ld["req_span_s"] == 20.0
        except Exception:
            ok = False; ld = {}
        check("tardif 20 s = moitié (10 s, draws=1200, n≥100)", ok, str(ld))
        leg62 = write_late_leg(tmp, "late62", 62.0)
        rc, out = run_tool([leg62, "--json"])
        try:
            ld = json.loads(out)["legs"]["late62"]["late_draws"]
            ok = ld["draws_per_image_tardif"] == 1200.0 \
                and ld["late_s"] == 28.5 and ld["req_span_s"] == 57.0
        except Exception:
            ok = False; ld = {}
        check("tardif 62 s = moitié (28,5 s de fenêtre, draws=1200)", ok, str(ld))
        # span tronqué : fenêtre [15,2 ; 35,2] demandée, records jusqu'à
        # 27,2 s (20 tardives ≥25,2 s à 1200) → affichée, insuffisant signalé
        legt = os.path.join(tmp, "latetrunc")
        os.makedirs(legt)
        rows_t = [(15.2 + 0.1 * i, 2 * VB_MS,
                   800 if i < 100 else 1200, None) for i in range(120)]
        write_frames_bin(os.path.join(legt, "frames.bin"), rows_t, paired=False)
        with open(os.path.join(legt, "ps3base.log"), "w", encoding="utf-8") as fh:
            fh.write("I   10.000000 [ 100] input: vpad file: ly- at 0.20s "
                     "for 25.00s\n")
        rc, out = run_tool([legt, "--json"])
        try:
            ld = json.loads(out)["legs"]["latetrunc"]["late_draws"]
            ok = ld["draws_per_image_tardif"] == 1200.0 \
                and ld["n_tardif"] < 100 and ld["n_late_suffisant"] is False
        except Exception:
            ok = False; ld = {}
        check("span tronqué : tardif sur fenêtre demandée, n<100 signalé",
              ok and "INSUFFISANT" in run_tool([legt])[1], str(ld))

        # --- Usage / manche absente
        rc, out = run_tool([])
        check("aucun argument -> exit 1", rc == 1, out)
        rc, out = run_tool([os.path.join(tmp, "absente")])
        check("manche absente -> tolérante (pas de traceback)",
              "Traceback" not in out, out)

    print("%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    raise SystemExit(main())
