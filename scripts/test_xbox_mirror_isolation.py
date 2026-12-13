#!/usr/bin/env python3
"""Tests synthétiques de xbox-mirror-isolation.py — aucune console, aucun run.

Fabrique des logs `mirrorlite:` (fenêtres 5000 draws, cumulatifs comme
`ml_emit_window`) : chaîne H0→H4 additive cohérente (transfère/partiel/nul),
interaction (alone/drop-one divergents), compteurs absents => n/a sans
estimation, archives réelles sans ablation => n/a propre (lecture seule).

Sortie style des tests du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-mirror-isolation.py")
ARCH_SESSION = "/root/Dev/ps3/xbox-proof/sessions/20261213-0016-pipecache-abba"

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
                       capture_output=True, text=True, timeout=600)
    return p.returncode, p.stdout + p.stderr


def write_leg(root, name, incr_us, hit_pct=0.6, memo_frac=0.3, cand_frac=1.0):
    """Manche synthétique : avg cumulatif recomposé depuis les incréments."""
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    lines = []
    total_us, draws, hits, memo, cand = 0.0, 0, 0, 0, 0
    for k, inc in enumerate(incr_us):
        total_us += float(inc) * 5000
        draws += 5000
        hits += int(round(5000 * hit_pct))
        memo += int(round(5000 * memo_frac))
        cand += int(round(5000 * cand_frac))
        avg = int(round(total_us / draws))
        miss = draws - hits
        pct = int(100 * hits / draws) if draws else 0
        lines.append(
            "I  %.3f [ 100] wgpu: mirrorlite: us_per_draw p50=%d avg=%d "
            "candidates=%d hash_hits=%d hash_miss=%d hash_hit_pct=%d "
            "memo_hits=%d draws=%d" % (10.0 + k, int(round(float(inc) * 0.95)),
                                       avg, cand, hits, miss, pct, memo, draws))
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    return leg


def leg_us(value, n=8, jitter=0.1):
    return [value + (jitter if k % 2 else -jitter) for k in range(n)]


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # --- 1. chaîne additive cohérente : 16 → 14 → 14 → 13 → 13
        #        _BGKEY -2 (transfère), _BE 0 (nul), _STAGEU -1 (transfère),
        #        _PROBES 0 (nul) ; Σ = total. (valeurs entières : l'arrondi
        #        cumulatif entier des logs `mirrorlite:` les conserve)
        root = os.path.join(tmp, "chain")
        H0 = write_leg(root, "H0", leg_us(16.0), hit_pct=0.0, memo_frac=0.0)
        H1 = write_leg(root, "H1", leg_us(14.0))
        H2 = write_leg(root, "H2", leg_us(14.0))
        H3 = write_leg(root, "H3", leg_us(13.0))
        H4 = write_leg(root, "H4", leg_us(13.0))
        rc, out = run_tool([H0, H1, H2, H3, H4])
        ok = rc == 0 and "transfère" in out and "nul" in out \
            and "cohérent" in out and "1111" in out
        check("chaîne-additive(cohérente, Σ=total)", ok,
              "rc=%s\n%s" % (rc, out[:2000]))

        # --- 2. --json : contributions et Δ vs 0000
        rc, out = run_tool([H0, H1, H2, H3, H4, "--json"])
        ok = rc == 0
        try:
            d = json.loads(out[out.index("{"):])
            by_lot = {c["lot"]: c for c in d["contributions"]}
            ok = ok and d["total"]["delta_us"] is not None \
                and abs(d["total"]["delta_us"] - (-3.0)) < 0.3 \
                and by_lot["_BGKEY"]["verdict"] == "transfère" \
                and by_lot["_BE"]["verdict"] == "nul" \
                and by_lot["_STAGEU"]["verdict"] == "transfère" \
                and by_lot["_PROBES"]["verdict"] == "nul" \
                and d["ecart_somme_total"] is not None \
                and abs(d["ecart_somme_total"]) < 0.3
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("json(contributions par lot)", ok, "rc=%s\n%s" % (rc, out[:3000]))

        # --- 3. manches via --combo (noms neutres)
        root2 = os.path.join(tmp, "combo")
        C0 = write_leg(root2, "m0", leg_us(16.0), hit_pct=0.0, memo_frac=0.0)
        C1 = write_leg(root2, "m1", leg_us(14.0))
        rc, out = run_tool(["--combo", "0000=" + C0, "--combo", "1000=" + C1,
                            "--json"])
        ok = rc == 3
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and any(r["combo"] == "1000" for r in d["combinaisons"]) \
                and d["contributions"][0]["lot"] == "_BGKEY"
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("combo(--combo explicite)", ok, "rc=%s\n%s" % (rc, out[:2000]))

        # --- 4. interaction : chaîne complète 16→14→13→12→11 (pas _BE = -1)
        #        mais singleton _BE seul (0100) à 13 : alone -3 vs chaîne -1.
        root3 = os.path.join(tmp, "interact")
        J0 = write_leg(root3, "H0", leg_us(16.0), hit_pct=0.0, memo_frac=0.0)
        J1 = write_leg(root3, "H1", leg_us(14.0))
        J2 = write_leg(root3, "H2", leg_us(13.0))
        J3 = write_leg(root3, "H3", leg_us(12.0))
        J4 = write_leg(root3, "H4", leg_us(11.0))
        JS = write_leg(root3, "S0100", leg_us(13.0))  # alone _BE plus fort
        rc, out = run_tool([J0, J1, J2, J3, J4,
                            "--combo", "0100=" + JS, "--json"])
        ok = rc == 3 and "interaction" in out
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and any("alone" in it["detail"]
                            for it in d["interactions"])
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("interaction(alone vs chaîne)", ok,
              "rc=%s\n%s" % (rc, out[:2000]))

        # --- 5. compteurs absents : n/a, aucune estimation, exit 2
        E = os.path.join(tmp, "H0")
        os.makedirs(E, exist_ok=True)
        with open(os.path.join(E, "ps3base.log"), "w", encoding="utf-8") as fh:
            fh.write("I   1.000 [ 100] wgpu: draw normal, aucun compteur\n")
        rc, out = run_tool([E, H1, "--json"])
        ok = rc == 2 and "n/a" in out
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and d["total"] is None \
                and d["contributions"][0]["delta_us"] is None \
                and d["contributions"][0]["verdict"] == "n/a"
        except Exception as exc:
            ok, out = False, out + "\nJSON: %s" % exc
        check("absent=>n/a (pas d'estimation)", ok,
              "rc=%s\n%s" % (rc, out[:2000]))

        # --- 6. archives réelles sans ablation : n/a propre, lecture seule
        if os.path.isdir(ARCH_SESSION):
            rc, out = run_tool([ARCH_SESSION])
            ok = rc == 2 and "n/a" in out and "Traceback" not in out \
                and "interaction" not in out
            try:
                rc2, out2 = run_tool([ARCH_SESSION, "--json"])
                d = json.loads(out2[out2.index("{"):])
                ok = ok and rc2 == 2 and d["total"] is None \
                    and all(c["verdict"] == "n/a"
                            for c in d["contributions"])
            except Exception as exc:
                ok, out = False, (out + "\nJSON: %s" % exc)
            check("archives-sans-ablation=>n/a", ok,
                  "rc=%s\n%s" % (rc, out[:2000]))
        else:
            print("SKIP archives (session absente)")

    print("\n%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
