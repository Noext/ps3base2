#!/usr/bin/env python3
"""Tests synthétiques de xbox-verdict-all.py — aucune console, aucun run."""

from __future__ import annotations

import json
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-verdict-all.py")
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
                       capture_output=True, timeout=300)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def write_frames_bin(path, rows, paired=False):
    out = bytearray(MAGIC)
    for (t, gap, draw_ms, draws, nb) in rows:
        out += GFRM.pack(float(t), float(gap), float(draw_ms), 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, int(draws), 0, 0, 0, 0, 0)
        if paired:
            out += GVBS.pack(int(t * 1e9), 0, 0, int(t * 1e9), 0, 0, 0,
                             int(nb if nb is not None else 2), 1000, 0, 0)
    with open(path, "wb") as fh:
        fh.write(bytes(out))


def write_leg(root, name, vb_list, draws=1000, draw_ms=20.0, paired=True,
              ly_t=10.0, sonde=True, lost=0):
    """fenêtre : ly- [t+5,2 ; t+62,2] ; 0,28 s/img ; draws ±lot (pente estimable)."""
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    rows = []
    for i, vb in enumerate(vb_list):
        rows.append((ly_t + 6.0 + 0.28 * i, vb * VB_MS, draw_ms,
                     int(draws) + (i % 5) * 10, vb))
    write_frames_bin(os.path.join(leg, "frames.bin"), rows, paired=paired)
    lines = ["I   %.6f [ 100] input: vpad file: ly- at 0.20s for 62.00s" % ly_t]
    for i, vb in enumerate(vb_list):
        lines.append(
            "I   %.6f [ 200] wgpu: framebudget: f=%d draws=%d draw_ms=%.3f "
            "top1_ms=1.000 top5_ms=1.000 submit_ms=0.100 wait_ms=1.000 vb=%d "
            "total_ms=%.3f" % (rows[i][0], i, draws, draw_ms, vb, vb * VB_MS))
    if sonde:
        lines.append("I   20.000000 [ 300] rsx: vblank sonde 5s: n=300 flips=150 "
                     "vblanks/flip=2.00 intervalle ms min 16.00 moy 16.67 max 18.00")
    for _ in range(lost):
        lines.append("E   30.000000 [ 400] wgpu: DEVICE LOST")
    lines.append("I   40.000000 [ 500] rsx: phases: record 10.000 (bind 2.000) pipeline 0.010")
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    return leg


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # 1) Appairable → verdict sur Δ apparié, format imposé, charge/ajusté
        root = os.path.join(tmp, "s1")
        os.makedirs(root)
        write_leg(root, "A", [2] * 80 + [3] * 60 + [4] * 60)
        write_leg(root, "B", [1] * 20 + [2] * 120 + [3] * 40 + [4] * 20)
        rc, out = run_tool([root, "--no-pixels"])
        lines = out.splitlines()
        vb3 = [l for l in lines if l.startswith("vb : ≥3 vb")]
        vb4 = [l for l in lines if l.startswith("vb : ≥4 vb")]
        verd = [l for l in lines if l.startswith("verdict :")]
        check("appairable -> 3 lignes format imposé",
              rc == 0 and len(vb3) == 1 and len(vb4) == 1 and len(verd) == 1
              and "charge A/B=" in vb3[0] and "ajusté oui" in vb3[0]
              and "amélioration" in verd[0], out)
        check("Δ draw / Δ ms-draw / Δ gap affichés",
              "Δ draw =" in out and "Δ ms/draw =" in out and "Δ gap =" in out, out)
        check("pixel n/a + sonde présente + DEVICE_LOST 0",
              "pixel : n/a" in out and "sonde A=présente" in out
              and "DEVICE_LOST A=0 B=0" in out, out)
        rc, out = run_tool([root, "--no-pixels", "--json"])
        try:
            doc = json.loads(out)
            ok = (doc["verdict"] == "amélioration" and doc["base"] == "apparié"
                  and doc["ajuste"] == "oui" and doc["refus"] is None
                  and doc["bras"]["A"]["dist"]["ge3vb"]["pct"] == 60.0
                  and doc["bras"]["B"]["dist"]["ge3vb"]["pct"] == 30.0
                  and doc["delta_draw"]["delta"] is not None
                  and doc["delta_ms_per_draw"]["delta"] is not None
                  and doc["adj"]["A"]["adj_ge3"] is not None)
        except Exception:
            ok = False
        # vérifie aussi : pct bruts exacts retrouvés dans le JSON des manches
        try:
            ok = ok and doc["delta_draw"]["n_a"] == 200 and doc["delta_draw"]["n_b"] == 200
        except Exception:
            ok = False
        check("--json apparié cohérent (brut, ajusté, Δ)", ok, out[:2000])

        # 2) Bras identiques → neutre
        root2 = os.path.join(tmp, "s2")
        os.makedirs(root2)
        same = [2] * 100 + [3] * 100
        write_leg(root2, "A", same)
        write_leg(root2, "B", same)
        rc, out = run_tool([root2, "--no-pixels"])
        check("bras identiques -> neutre",
              rc == 0 and "verdict : neutre" in out, out)

        # 3) DEVICE_LOST compté, sonde absente signalée
        root3 = os.path.join(tmp, "s3")
        os.makedirs(root3)
        write_leg(root3, "A", [2] * 100 + [3] * 100, lost=2, sonde=False)
        write_leg(root3, "B", [2] * 100 + [3] * 100)
        rc, out = run_tool([root3, "--no-pixels"])
        check("DEVICE_LOST A=2, sonde A absente",
              "DEVICE_LOST A=2 B=0" in out and "sonde A=absente" in out, out)

        # 4) Sources différentes (exact vs estimé) → refus explicite
        root4 = os.path.join(tmp, "s4")
        os.makedirs(root4)
        write_leg(root4, "A", [2] * 80 + [3] * 120, paired=True)
        write_leg(root4, "B", [2] * 80 + [3] * 120, paired=False)
        # B sans GVBS1 : supprimer les lignes vb= pour forcer le gap estimé
        bdir = os.path.join(root4, "B")
        with open(os.path.join(bdir, "ps3base.log")) as fh:
            txt = fh.read()
        txt = txt.replace("vb=", "vbx=").replace("framebudget:", "framebudgetX:")
        with open(os.path.join(bdir, "ps3base.log"), "w") as fh:
            fh.write(txt)
        rc, out = run_tool([root4, "--no-pixels"])
        check("sources ≠ -> refus (exit 3, non concluant)",
              rc == 3 and "verdict : non concluant" in out
              and "sources" in out, out)
        rc, out = run_tool([root4, "--no-pixels", "--json"])
        try:
            doc = json.loads(out)
            ok = doc["verdict"] == "non concluant" and doc["refus"] is not None \
                and "sources" in doc["refus"]
        except Exception:
            ok = False
        check("--json refus sources ≠", ok, out[:2000])

        # 5) Données manquantes (manche sans frames.bin/log vb) → refus
        root5 = os.path.join(tmp, "s5")
        os.makedirs(root5)
        write_leg(root5, "A", [2] * 100 + [3] * 100)
        bdir5 = os.path.join(root5, "B")
        os.makedirs(bdir5, exist_ok=True)
        with open(os.path.join(bdir5, "ps3base.log"), "w") as fh:
            fh.write("I   10.000000 [ 100] input: vpad file: ly- at 0.20s for 62.00s\n")
        rc, out = run_tool([root5, "--no-pixels"])
        check("données manquantes -> refus charge/ajustement",
              rc == 3 and "non concluant" in out and "ajusté non" in out, out)

        # 6) Session absente → exit 1 sans traceback
        rc, out = run_tool([os.path.join(tmp, "absente")])
        check("session absente -> exit 1, pas de traceback",
              rc == 1 and "Traceback" not in out, out)

        # 7) ABBA synthétique (A1/B1/B2 présents, A2 absent) → verdict rendu
        root7 = os.path.join(tmp, "s7")
        os.makedirs(root7)
        write_leg(root7, "A1", [2] * 100 + [3] * 100)
        write_leg(root7, "B1", [2] * 160 + [3] * 40)
        write_leg(root7, "B2", [2] * 160 + [3] * 40)
        rc, out = run_tool([root7, "--no-pixels"])
        check("ABBA partiel -> verdict rendu, manches listées",
              rc == 0 and "A1" in out and "B1" in out and "B2" in out, out)

        # 8) Discordance brut/ajusté sans appariement → refus motivé.
        #    Charges disjointes (draws 1000±lot vs 1300±lot) : appariement
        #    ±10 % impossible ; vb suit la charge au sein de chaque manche
        #    (pente forte) → l'ajusté inverse le brut : ne pas conclure.
        root8 = os.path.join(tmp, "s8")
        os.makedirs(root8)
        va8 = ([2] * 50 + [3] * 50) * 2          # A léger, 50 % ≥3
        vb8 = ([2] * 40 + [3] * 60) * 2          # B lourd, 60 % ≥3
        write_leg(root8, "A", va8, draws=950)
        write_leg(root8, "B", vb8, draws=1250)
        # corréler vb↔draws intra-manche pour une pente estimable :
        # réécrire draws croissant avec les ≥3 regroupés en fin de liste.
        def _rewrite(legname, vb_list, base_draws):
            leg = os.path.join(root8, legname)
            rows = [(16.0 + 0.28 * i, vb * VB_MS, 20.0,
                     base_draws + (i % 7) * 12, vb)
                    for i, vb in enumerate(vb_list)]
            write_frames_bin(os.path.join(leg, "frames.bin"), rows, paired=True)
            lines = ["I   10.000000 [ 100] input: vpad file: ly- at 0.20s for 62.00s"]
            for i, vb in enumerate(vb_list):
                lines.append(
                    "I   %.6f [ 200] wgpu: framebudget: f=%d draws=%d draw_ms=20.000 "
                    "vb=%d total_ms=%.3f" % (rows[i][0], i, rows[i][3], vb, vb * VB_MS))
            lines.append("I   20.000000 [ 300] rsx: vblank sonde 5s: n=300 flips=150 "
                         "vblanks/flip=2.00 intervalle ms min 16.00 moy 16.67 max 18.00")
            with open(os.path.join(leg, "ps3base.log"), "w") as fh:
                fh.write("\n".join(lines) + "\n")
        va8s = sorted(va8)                       # 2 puis 3 : vb croît avec i
        vb8s = sorted(vb8)
        _rewrite("A", va8s, 950)
        _rewrite("B", vb8s, 1250)
        rc, out = run_tool([root8, "--no-pixels"])
        check("discordance brut/ajusté sans appariement -> refus",
              "discordance" in out and "non concluant" in out, out)

    print("test_xbox_verdict_all : %d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
