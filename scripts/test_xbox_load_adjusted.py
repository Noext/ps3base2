#!/usr/bin/env python3
"""Tests synthétiques de xbox-load-adjusted.py — aucune console, aucun run.

Fabrique des manches synthétiques (frames.bin GFRM1 avec draws par image,
log ly- pour la fenêtre marche) dont % >=3 vb croît avec la charge, puis
vérifie : bruts conservés, ajustés à charge de référence qui se rejoignent,
verdict A/B sur les ajustés, --reference-load, --table, tolérance aux
données manquantes (jamais de traceback), --json.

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
TOOL = os.path.join(HERE, "xbox-load-adjusted.py")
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
        print("FAIL %s - %s %s" % (CASES, name, detail), file=sys.stderr)


def run_tool(args):
    p = subprocess.run([sys.executable, TOOL] + list(args),
                       capture_output=True)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def write_frames_bin(path, rows):
    """rows : [(t, gap_ms, draws)] — GFRM1 seul (vb estimé par gap)."""
    out = bytearray(MAGIC)
    for (t, gap, draws) in rows:
        out += GFRM.pack(float(t), float(gap), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, int(draws), 0, 0, 0, 0, 0)
    with open(path, "wb") as fh:
        fh.write(bytes(out))


def write_leg(root, name, rows, ly_t=10.0):
    """Manche : injection ly- + frames.bin ; rows dans la fenêtre marche."""
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    write_frames_bin(os.path.join(leg, "frames.bin"), rows)
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("I   %.6f [ 100] input: vpad file: ly- at 0.20s for 62.00s\n" % ly_t)
    return leg


def leg_rows(draws_lo, n_lo, frac3_lo, draws_hi, n_hi, frac3_hi, t0=16.0, dt=0.20):
    """Images : bloc bas (draws_lo, frac3_lo >=3vb) + bloc haut idem.

    Fenêtre marche [15,2 ; 72,2] (ly_t=10, +5,0 -> +62,0) ; tardif =
    moitié = >=43,7 (LATE-ALIGN ; ancien >=35,2).
    Les deux blocs sont mélangés en temps pour que tardif et fenêtre
    partagent la même composition draws/vb. dt=0,20 s/image.
    """
    rows = []
    k_lo = int(round(n_lo * frac3_lo))
    k_hi = int(round(n_hi * frac3_hi))
    seq = ([3] * k_lo + [2] * (n_lo - k_lo)) + ([3] * k_hi + [2] * (n_hi - k_hi))
    dseq = [draws_lo] * n_lo + [draws_hi] * n_hi
    # mélange proportionnel dans le temps (composition fenêtre ~= tardive) :
    # à chaque pas, émet le bloc le plus en retard de sa part cible.
    pairs = list(zip(dseq, seq))
    lo = pairs[:n_lo]
    hi = pairs[n_lo:]
    mixed = []
    i = j = 0
    n_tot = n_lo + n_hi
    while i < len(lo) or j < len(hi):
        take_lo = True
        if j < len(hi) and i < len(lo):
            take_lo = (i / max(1, n_lo)) <= (j / max(1, n_hi))
        elif j >= len(hi):
            take_lo = True
        elif i >= len(lo):
            take_lo = False
        if take_lo:
            mixed.append(lo[i])
            i += 1
        else:
            mixed.append(hi[j])
            j += 1
    gap3 = 3.0 * VB_MS
    gap2 = 2.0 * VB_MS
    for i, (dr, vb) in enumerate(mixed):
        rows.append((t0 + dt * i, gap3 if vb >= 3 else gap2, dr))
    return rows


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # --- A vs B : compositions différentes, même loi draws->vb.
        # B a plus d'images hautes charges -> brut B pire ; ajustés égaux.
        root = os.path.join(tmp, "sess")
        os.makedirs(root)
        # A : 80 % bas (900 draws, 20 % >=3vb) + 20 % haut (1300, 80 %)
        # (400 images/manche : ≥100 tardives à la moitié de la fenêtre 62 s)
        write_leg(root, "A", leg_rows(900, 320, 0.20, 1300, 80, 0.80))
        # B : 20 % bas + 80 % haut, même loi par bloc
        write_leg(root, "B", leg_rows(900, 80, 0.20, 1300, 320, 0.80))
        rc, out = run_tool([root, "--reference-load", "1000", "--json"])
        try:
            doc = json.loads(out)
            a3 = doc["bras"]["A"]["pct_ge3_brut"]
            b3 = doc["bras"]["B"]["pct_ge3_brut"]
            aa3 = doc["bras"]["A"]["adj_ge3"]
            bb3 = doc["bras"]["B"]["adj_ge3"]
            ok = (a3 is not None and b3 is not None and b3 > a3 + 10
                  and aa3 is not None and bb3 is not None
                  and abs(bb3 - aa3) < 6.0
                  and doc["slope"]["ge3_pts_per_draw"] is not None
                  and doc["slope"]["ge3_ic95"][0] is not None
                  and doc["bras"]["A"]["adj_ge3_ic95"][0] is not None)
        except Exception:
            ok = False
            aa3 = bb3 = a3 = b3 = None
        check("A/B compositions : bruts écartés, ajustés@1000 se rejoignent (±6 pts)",
              ok, "bruts A=%s B=%s ajustés A=%s B=%s" % (a3, b3, aa3, bb3))
        check("verdict rendu sur ajustés (neutre si Δ ajusté contient 0)",
              rc == 0 and doc.get("verdict") in ("neutre", "amélioration", "dégradation")
              and doc["comparaison"]["delta_adj_ge3_ic95"] is not None, out[:400])

        # --- --reference-load déplace les ajustés, pas le Δ
        rc2, out2 = run_tool([root, "--reference-load", "1150", "--json"])
        try:
            doc2 = json.loads(out2)
            ok = (rc2 == 0
                  and doc2["bras"]["A"]["adj_ge3"] > doc["bras"]["A"]["adj_ge3"] + 5
                  and abs(doc2["comparaison"]["delta_adj_ge3"]
                          - doc["comparaison"]["delta_adj_ge3"]) < 2.0)
        except Exception:
            ok = False
        check("--reference-load 1150 : ajustés ↑, Δ ajusté inchangé", ok, out2[:300])

        # --- Bras unique : descriptif, verdict indéterminée exit 3
        rc3, out3 = run_tool([os.path.join(root, "A"), "--json"])
        try:
            doc3 = json.loads(out3)
            ok = rc3 == 3 and doc3["verdict"].startswith("indéterminée") \
                and "adj_ge3" in str(doc3["bras"])
        except Exception:
            ok = False
        check("bras unique -> indéterminée (exit 3), ajustés présents", ok, out3[:300])

        # --- Manche absente / vide : tolérant, jamais de traceback
        rc4, out4 = run_tool([os.path.join(tmp, "absente")])
        check("manche absente -> tolérante (pas de traceback)",
              "Traceback" not in out4 and rc4 == 3, "rc=%d %s" % (rc4, out4[:200]))
        vide = os.path.join(tmp, "vide")
        os.makedirs(vide)
        rc5, out5 = run_tool([vide])
        check("dossier vide -> tolérant (pas de traceback)",
              "Traceback" not in out5 and rc5 == 3, "rc=%d %s" % (rc5, out5[:200]))

        # --- --table : courbe depuis une archive synthétique
        arch = os.path.join(tmp, "archives")
        sdir = os.path.join(arch, "fair-session-demo-0001")
        os.makedirs(sdir)
        write_leg(sdir, "A", leg_rows(900, 100, 0.20, 1100, 100, 0.50))
        rc6, out6 = run_tool(["--table", "--archives", arch, "--json"])
        try:
            doc6 = json.loads(out6)
            ok = (rc6 >= 0 and doc6["n_points"] >= 1
                  and len(doc6["table"]) == 15
                  and doc6["table"][6]["load"] == 1000)
        except Exception:
            ok = False
        check("--table --json : points + table 700..1400", ok, out6[:300])
        rc7, out7 = run_tool(["--table", "--archives", arch])
        check("--table texte sans traceback", "Traceback" not in out7, out7[:200])

        # --- LATE-ALIGN : tardif = moitié de la fenêtre demandée
        # Manche synthétique : 0-10 s draws=800, 10-20 s draws=1200.
        def write_late_leg(root, name, ly_for, rows):
            leg = os.path.join(root, name)
            os.makedirs(leg, exist_ok=True)
            write_frames_bin(os.path.join(leg, "frames.bin"), rows)
            with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
                fh.write("I   %.6f [ 100] input: vpad file: ly- at 0.20s "
                         "for %.2fs\n" % (10.0, ly_for))
            return leg

        def late_rows(ly_for, n1=120, gap2_ms=2.0 * VB_MS):
            lo, hi = 15.2, 10.2 + ly_for
            mid = lo + (hi - lo) / 2.0
            rows = []
            for i in range(n1):
                rows.append((lo + (mid - lo) * i / n1, gap2_ms, 800))
            for i in range(n1):
                rows.append((mid + (hi - mid) * i / n1, gap2_ms, 1200))
            return rows

        leg20 = write_late_leg(os.path.join(tmp, "late20sess"), "A",
                               25.0, late_rows(25.0))
        rc, out = run_tool([leg20, "--json"])
        try:
            li = json.loads(out)["legs"]["A"]["load_info"]
            ok = li["late"] == 1200.0 and li["late_s"] == 10.0 \
                and li["n_late"] == 120 and li["n_late_suffisant"] is True
        except Exception:
            ok = False; li = {}
        check("charge tardive 20 s = moitié (≥10 s, 1200 draws)", ok, str(li))
        leg62 = write_late_leg(os.path.join(tmp, "late62sess"), "A",
                               62.0, late_rows(62.0))
        rc, out = run_tool([leg62, "--json"])
        try:
            li = json.loads(out)["legs"]["A"]["load_info"]
            ok = li["late"] == 1200.0 and li["late_s"] == 28.5 \
                and li["req_span_s"] == 57.0
        except Exception:
            ok = False; li = {}
        check("charge tardive fenêtre 62 s = moitié (28,5 s de fenêtre vb-dist)",
              ok, str(li))
        # span tronqué : records jusqu'à 27,2 s, 50 tardives ≥25,2 s
        leg_t_rows = [(15.2 + 0.1 * i, 2.0 * VB_MS,
                       800 if i < 100 else 1200) for i in range(150)]
        leg_t = write_late_leg(os.path.join(tmp, "latetruncsess"), "A",
                               25.0, leg_t_rows)
        rc, out = run_tool([leg_t, "--json"])
        try:
            doc_t = json.loads(out)
            li = doc_t["legs"]["A"]["load_info"]
            ok = li["late"] == 1200.0 and li["n_late"] < 100 \
                and li["n_late_suffisant"] is False
        except Exception:
            ok = False; li = {}
        check("span tronqué : tardif fenêtre demandée, n<100 signalé",
              ok, str(li))

        # --- Usage
        rc8, out8 = run_tool([])
        check("aucun argument -> exit 1 (pas de traceback)",
              rc8 == 1 and "Traceback" not in out8, out8[:200])

    print("%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    raise SystemExit(main())
