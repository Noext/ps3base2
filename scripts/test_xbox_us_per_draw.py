#!/usr/bin/env python3
"""Tests synthétiques de xbox-us-per-draw.py — aucune console, aucun run.

Fabrique des logs aux 4 formats (mirrorlite cumulatif /5000 draws,
drawprof2 cumulatif /1200 draws, drawprof par fenêtre ms, stageulite sans
µs, générique us_per_draw) et vérifie : incrémental Δ(cumul×draws)/Δdraws
reconstitué (≈ valeur injectée), Δ B−A + IC bootstrap, refus explicite p50
(p50 piégé qui bouge à l'envers : aucun verdict ne s'appuie dessus),
drawprof ms→µs direct, stageulite jamais converti en µs, absents => n/a,
session réelle fair-session-mirror-lite-hist-0452 (B1/B2) en lecture seule.

Sortie style des tests du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-us-per-draw.py")
REAL = "/root/Dev/ps3/xbox-proof/fair-session-mirror-lite-hist-0452"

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
                       capture_output=True, text=True, timeout=900)
    return p.returncode, p.stdout + p.stderr


def write_leg(root, name, lines):
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + ("\n" if lines else ""))
    return leg


def ml_lines(incr, p50_mode="suit", step=5000):
    """mirrorlite: avg cumulatif recomposé ; p50 piégeable indépendamment."""
    lines, total, draws = [], 0.0, 0
    for k, inc in enumerate(incr):
        total += float(inc) * step
        draws += step
        avg = int(round(total / draws))
        if p50_mode == "suit":
            p50 = int(round(float(inc) * 0.95))
        elif p50_mode == "inverse":
            p50 = int(round(40.0 - float(inc)))  # bouge à l'envers de avg
        else:
            p50 = 2  # constant : piège (avg bouge, p50 non)
        lines.append(
            "I  %.3f [ 100] wgpu: mirrorlite: us_per_draw p50=%d avg=%d "
            "candidates=%d hash_hits=%d hash_miss=%d hash_hit_pct=%d "
            "memo_hits=%d draws=%d"
            % (10.0 + k, p50, avg, draws, draws, 0, 0, draws // 2, draws))
    return lines


def leg_us(value, n=10, jitter=0.15):
    return [value + (jitter if k % 2 else -jitter) for k in range(n)]


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # --- 1. concluant baisse : avg 16,5 -> 8,4 µs, p50 suit
        A = write_leg(tmp, "A", ml_lines(leg_us(16.5)))
        B = write_leg(tmp, "B", ml_lines(leg_us(8.4)))
        rc, out = run_tool([A, B, "--json"])
        ok = rc == 0
        try:
            d = json.loads(out[out.index("{"):])
            delta = d["delta_par_serie"]["mirrorlite"]["delta_us"]
            ic = d["delta_par_serie"]["mirrorlite"]["ic95"]
            ok = ok and abs(delta - (-8.0)) < 0.6 and ic is not None \
                and ic[1] < 0 and d["serie_primaire"] == "mirrorlite" \
                and "REFUS" in d["p50_refus"] \
                and abs(d["b"]["series"]["mirrorlite"]["us_per_draw"] - 8.0) < 0.3
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("concluant-baisse(avg incr. + p50 refus)", ok,
              "rc=%s\n%s" % (rc, out[:2500]))

        # --- 2. piège p50 : avg identiques, p50 inversés => NON concluant
        #        (le verdict ne peut pas suivre p50, seul avg compte)
        P1 = write_leg(tmp, "P1", ml_lines(leg_us(16.5), p50_mode="suit"))
        P2 = write_leg(tmp, "P2", ml_lines(leg_us(16.5), p50_mode="inverse"))
        rc, out = run_tool([P1, P2, "--json"])
        ok = rc == 3
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and d["verdict"] == "non concluant" \
                and abs(d["delta_par_serie"]["mirrorlite"]["delta_us"]) < 0.6 \
                and d["p50_refus"]
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("piege-p50(avg egal, p50 inverse => non concluant)", ok,
              "rc=%s\n%s" % (rc, out[:2000]))

        # --- 3. drawprof2 + drawprof + stageulite + générique dans un log
        def multi_leg(name, before_us, mirror_us, pipe_ms):
            lines, tb, tm, draws = [], 0.0, 0.0, 0
            for k in range(12):
                draws += 1200
                tb += before_us * 1200
                tm += mirror_us * 1200
                lines.append(
                    "I  %.3f [ 100] drawprof2: renderer draw: before mirror "
                    "%d us, mirror %d us (per draw, %d draws)"
                    % (20.0 + k, int(round(tb / draws)),
                       int(round(tm / draws)), draws))
                lines.append(
                    "I  %.3f [ 100] wgpu: drawprof %d draws: pipeline %.3f ms, "
                    "bind+vert 0.010 ms, index 0.004 ms, "
                    "tail-after-index 0.002 ms (per draw)"
                    % (20.1 + k, draws, pipe_ms))
            for k in range(3):
                lines.append(
                    "I  %.3f [ 100] wgpu: stageulite: writes=%d bytes=%d "
                    "zero_fill_saved=%d undef=%d draws=%d"
                    % (30.0 + k, 1000 * (k + 1), 8000 * (k + 1), 100 * (k + 1),
                       0, 5000 * (k + 1)))
            # format générique cumulatif
            gdraws, gtotal = 0, 0.0
            for k in range(10):
                gdraws += 5000
                gtotal += mirror_us * 5000
                lines.append(
                    "I  %.3f [ 100] wgpu: levierX: us_per_draw avg=%d draws=%d"
                    % (40.0 + k, int(round(gtotal / gdraws)), gdraws))
            return write_leg(tmp, name, lines)

        M1 = multi_leg("M1", 7.0, 15.0, 0.012)
        M2 = multi_leg("M2", 7.0, 15.0, 0.020)
        rc, out = run_tool([M1, M2, "--json"])
        ok = rc in (0, 3)
        try:
            d = json.loads(out[out.index("{"):])
            sa, sb = d["a"]["series"], d["b"]["series"]
            ok = ok and "drawprof2.mirror" in sa and "drawprof.pipeline" in sa \
                and "generic.avg" in sa \
                and abs(sb["drawprof.pipeline"]["us_per_draw"] - 20.0) < 0.5 \
                and abs(sa["drawprof.pipeline"]["us_per_draw"] - 12.0) < 0.5 \
                and abs(d["delta_par_serie"]["drawprof.pipeline"]["delta_us"]
                        - 8.0) < 0.5 \
                and d["a"]["stageulite"]["lignes"] == 3 \
                and d["a"]["stageulite"]["writes"] == 3000 \
                and "stageulite (sans µs)" in d["text"]
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("multi-formats(dp2/dp-ms->us/stageulite/generique)", ok,
              "rc=%s\n%s" % (rc, out[:3000]))

        # --- 4. absents : n/a propre, exit 2, jamais d'estimation
        E = write_leg(tmp, "E", ["I   1.000 [ 100] wgpu: draw normal"])
        rc, out = run_tool([A, E, "--json"])
        ok = rc == 2
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and d["verdict"] == "n/a" \
                and d["delta_par_serie"] == {} and d["serie_primaire"] is None
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("absent=>n/a (pas d'estimation)", ok,
              "rc=%s\n%s" % (rc, out[:1500]))

        # --- 5. session synthétique poolée A1/A2 vs B1/B2
        sroot = os.path.join(tmp, "sess")
        os.makedirs(sroot)
        for leg_name, val in (("A1", 16.5), ("A2", 16.5),
                              ("B1", 8.4), ("B2", 8.4)):
            write_leg(sroot, leg_name, ml_lines(leg_us(val)))
        rc, out = run_tool([sroot])
        ok = rc == 0 and "concluant" in out and "REFUS p50" in out
        check("session-poolee(A1/A2-B1/B2)", ok,
              "rc=%s\n%s" % (rc, out[:2000]))

        # --- 6. session réelle fair-session-mirror-lite-hist-0452 (lecture seule)
        if os.path.isdir(os.path.join(REAL, "B1")) \
                and os.path.isdir(os.path.join(REAL, "B2")):
            rc, out = run_tool([REAL, "--json"])
            ok = rc in (0, 3) and "REFUS" in out and "Traceback" not in out
            try:
                d = json.loads(out[out.index("{"):])
                ok = ok and "drawprof2.mirror" in d["delta_par_serie"] \
                    and "mirrorlite" in d["b"]["series"] \
                    and abs(d["b"]["series"]["mirrorlite"]["us_per_draw"]
                            - 15.5) < 1.0
            except Exception as exc:
                ok, out = False, out + "\nJSON: %s" % exc
            check("reelle-0452(A vs B poolés, B mirrorlite ~15,5)", ok,
                  "rc=%s\n%s" % (rc, out[:2500]))
            b1 = os.path.join(REAL, "B1")
            b2 = os.path.join(REAL, "B2")
            rc, out = run_tool([b1, b2])
            ok = rc in (0, 3) and "mirrorlite" in out and "Traceback" not in out
            check("reelle-0452(B1 vs B2)", ok,
                  "rc=%s\n%s" % (rc, out[:2000]))
        else:
            print("SKIP reelle-0452 (session absente)")

    print("\n%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
