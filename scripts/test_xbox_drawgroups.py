#!/usr/bin/env python3
"""Tests synthétiques de xbox-drawgroups.py — aucune console, aucun run.

Fabrique des profils de logs drawgroups: (fenêtre 60 present() × 10) :

Nouveau format drawgroups-fix (sans distance) :
  A' petits dominants à temps par classe cohérent (Σvus = total_us,
     draws = Σv, done+skipped = Σv, done_us+skipped_us = total_us) ;
  B' gros dominants : v5 ≈ 71 % du temps, v1+v2 = 3 % des draws (< seuil) ;
  C' incohérence volontaire (Σvus ≠ total_us) : fenêtres non cohérentes.

Ancien format 0152 (compatibilité de lecture) :
  A petits lointains dominants (concluant, jonction bornée) ;
  B gros proches dominants (v5 ≈ 78 % du temps) ;
  C mélange avec d_unk = 70 % (distance non concluante).

Vérifie parts par taille, cohérence Σvus/done/skipped, distance retirée sur
le format nouveau, garde-fou et jonction bornée sur l'ancien, sortie
« candidats au retrait image identique » et tolérance aux logs absents.
Sortie style des tests du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-drawgroups.py")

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


def line_new(v, vus, done, done_us, skipped, skipped_us):
    """Une fenêtre drawgroups-fix cohérente (draws = nombre de draws)."""
    total = sum(vus)
    assert done + skipped == sum(v), (done, skipped, v)
    assert done_us + skipped_us == total, (done_us, skipped_us, vus)
    keys = (["v1", "v2", "v3", "v4", "v5"] + ["draws"]
            + ["vus1", "vus2", "vus3", "vus4", "vus5"]
            + ["done", "done_us", "skipped", "skipped_us"] + ["total_us"])
    vals = (list(v) + [sum(v)] + list(vus)
            + [done, done_us, skipped, skipped_us] + [total])
    return ("I 1.000 [drawgroups] drawgroups: "
            + " ".join("%s=%d" % kv for kv in zip(keys, vals)))


def line_bad(v, vus, total_us_wrong):
    """Fenêtre incohérente : Σvus ≠ total_us (doit être signalée, pas plantée)."""
    keys = (["v1", "v2", "v3", "v4", "v5"] + ["draws"]
            + ["vus1", "vus2", "vus3", "vus4", "vus5"]
            + ["done", "done_us", "skipped", "skipped_us"] + ["total_us"])
    vals = (list(v) + [sum(v)] + list(vus)
            + [sum(v), sum(vus), 0, 0] + [total_us_wrong])
    return ("I 1.000 [drawgroups] drawgroups: "
            + " ".join("%s=%d" % kv for kv in zip(keys, vals)))


def line_old(v, d, vus, dus):
    """Une fenêtre drawgroups: ancienne (0152), cohérente (draws= = total µs, comme la sonde)."""
    total = sum(vus)
    assert total == sum(dus) and sum(v) == sum(d)
    keys = (["v1", "v2", "v3", "v4", "v5"] + ["draws"]
            + ["d_lt1", "d_1_10", "d_10_100", "d_gt100", "d_unk"]
            + ["vus1", "vus2", "vus3", "vus4", "vus5"]
            + ["dus_lt1", "dus_1_10", "dus_10_100", "dus_gt100", "dus_unk"]
            + ["total_us"])
    vals = (list(v) + [total] + list(d) + list(vus) + list(dus) + [total])
    return ("I 1.000 [drawgroups] drawgroups: "
            + " ".join("%s=%d" % kv for kv in zip(keys, vals)))


def make_log(root, name, lines, n_win=10):
    p = os.path.join(root, name)
    with open(p, "w") as fh:
        fh.write("I 0.500 [boot] build: id fixture\n")
        for _ in range(n_win):
            fh.write(lines + "\n")
    return p


def run_tool(path, *extra):
    p = subprocess.run([sys.executable, TOOL, path] + list(extra),
                       capture_output=True, text=True, timeout=120)
    return p.returncode, p.stdout + p.stderr


def profile_checks(tag, path, expect):
    rc, out = run_tool(path, "--json")
    data = None
    try:
        data = json.loads(out)
    except Exception:
        pass
    check("%s : exit 0 + JSON" % tag, rc == 0 and data is not None, out[:400])
    if data is None:
        return None
    check("%s : fenêtres/images" % tag,
          data["n_windows"] == 10 and data["images"] == 600, str(data)[:400])
    for key, want in expect.items():
        got = data
        for k in key.split("."):
            got = got.get(k) if isinstance(got, dict) else None
        check("%s : %s = %r" % (tag, key, want), got == want,
              "obtenu %r" % got)
    rc, txt = run_tool(path)
    check("%s : markdown + verdict lisible" % tag,
          rc == 0 and "## Verdict" in txt and "ms/image" in txt, txt[:400])
    return data


def main():
    base = tempfile.mkdtemp(prefix="drawgroups-test-")
    try:
        # --- Nouveau format (drawgroups-fix) ---
        # A' — petits dominants : v1+v2 = 90 % draws, temps par classe cohérent.
        a2 = make_log(base, "fix-petits.log", line_new(
            [800, 100, 80, 15, 5], [4800, 800, 1600, 600, 400],
            done=900, done_us=7000, skipped=100, skipped_us=1200))
        da2 = profile_checks("A' fix petits", a2, {
            "coherence.format": "fix",
            "coherence.us_v_equals_total": True,
            "coherence.done_us_plus_skipped_us_equals_total": True,
            "coherence.draws_field_equals_n_draws": True,
            "distance_retiree": True,
        })
        if da2:
            check("A' : Σvus = done_us+skipped_us = total_us",
                  da2["us_v"] == 82000
                  and da2["done_us"] + da2["skipped_us"] == da2["total_us"]
                  and da2["fenetres_non_coherentes"] == 0,
                  str(da2)[:400])
            cand = da2.get("candidats_retrait_image_identique") or {}
            check("A' : candidats v1+v2 = 90 % draws, 68,2927 % temps",
                  cand.get("petits_v1v2", {}).get("n_pct") == 90.0
                  and cand.get("petits_v1v2", {}).get("us_pct") == 68.2927,
                  str(cand.get("petits_v1v2")))
            check("A' : par_distance vide (distance retirée)",
                  da2.get("par_distance") == [], str(da2.get("par_distance")))
            check("A' : par_sortie done 90 % draws",
                  da2["par_sortie"][0]["n_pct"] == 90.0,
                  str(da2.get("par_sortie")))

        # B' — gros dominants : v5 ≈ 71,4 % du temps, v1+v2 = 3 % (< seuil).
        b2 = make_log(base, "fix-gros.log", line_new(
            [10, 20, 70, 300, 600], [50, 120, 1050, 12000, 33000],
            done=990, done_us=44220, skipped=10, skipped_us=2000))
        db2 = profile_checks("B' fix gros", b2, {
            "coherence.format": "fix",
            "distance_retiree": True,
        })
        if db2:
            check("B' : v5 %/gain par tranches (liste)",
                  db2["par_taille"][4]["us_pct"] == 71.3977
                  and db2["par_taille"][4]["gain_ms_par_image"] == 0.55,
                  str(db2["par_taille"][4]))
            cand = db2.get("candidats_retrait_image_identique") or {}
            check("B' : candidats v1+v2 = 3 % draws (< seuil 10 %)",
                  cand.get("petits_v1v2", {}).get("n_pct") == 3.0,
                  str(cand.get("petits_v1v2")))

        # C' — incohérente : Σvus (8200) ≠ total_us (9999) → signalée.
        c2 = make_log(base, "fix-incoherent.log", line_bad(
            [800, 100, 80, 15, 5], [4800, 800, 1600, 600, 400], 9999))
        dc2 = profile_checks("C' fix incohérent", c2, {
            "coherence.us_v_equals_total": False,
            "fenetres_non_coherentes": 10,
        })
        if dc2:
            check("C' : cohérence done_us+skipped_us ≠ total_us signalée",
                  dc2["coherence"]["done_us_plus_skipped_us_equals_total"] is False,
                  str(dc2["coherence"]))

        # --- Ancien format (0152) : compatibilité de lecture ---
        # A — beaucoup de petits lointains (cohérent, concluant).
        a = make_log(base, "petits-lointains.log", line_old(
            v=[800, 100, 80, 15, 5],
            d=[20, 80, 600, 250, 50],
            vus=[4800, 800, 1600, 600, 400],
            dus=[300, 800, 4800, 2000, 300]))
        da = profile_checks("A ancien petits lointains", a, {
            "coherence.format": "0152",
            "d_unk_pct": 5.0, "distance_non_concluante": False,
            "distance_retiree": False,
            "petits_lointains_gt10.indep_n_pct": 76.5,
            "petits_lointains_gt10.bornes_n_pct": [75.0, 85.0],
            "petits_lointains_gt100.indep_n_pct": 22.5,
        })
        if da:
            check("A : estimation ≤ borne haute (temps)",
                  da["petits_lointains_gt10"]["indep_us"]
                  <= da["petits_lointains_gt10"]["bornes_us"][1],
                  str(da["petits_lointains_gt10"]))
            check("A : draws recalculés ≠ champ draws= (bug 0152 signalé)",
                  da["n_draws"] == 10000
                  and da.get("draws_field_note") != "n/a",
                  da.get("draws_field_note", ""))
            cand = da.get("candidats_retrait_image_identique") or {}
            check("A : candidats marge v1+v2 = 90 % draws, 68,2927 % temps",
                  cand.get("petits_v1v2", {}).get("n_pct") == 90.0
                  and cand.get("petits_v1v2", {}).get("us_pct") == 68.2927,
                  str(cand.get("petits_v1v2")))
            check("A : candidats marge d_gt100 = 25 % draws, 24,3902 % temps",
                  cand.get("lointains_d_gt100", {}).get("n_pct") == 25.0
                  and cand.get("lointains_d_gt100", {}).get("us_pct") == 24.3902,
                  str(cand.get("lointains_d_gt100")))
            check("A : candidats avertissement estimation ≠ preuve",
                  "ESTIMATION" in cand.get("avertissement", "")
                  and "pas une preuve" in cand.get("avertissement", ""),
                  str(cand.get("avertissement")))

        # B — beaucoup de gros proches : v5 ≈ 71,4 % du temps.
        b = make_log(base, "gros-proches.log", line_old(
            v=[10, 20, 70, 300, 600],
            d=[400, 500, 80, 10, 10],
            vus=[50, 120, 1050, 12000, 33000],
            dus=[13500, 22000, 7200, 1400, 2120]))
        db = profile_checks("B ancien gros proches", b, {
            "d_unk_pct": 1.0, "distance_non_concluante": False,
            "petits_lointains_gt10.indep_n_pct": 0.27,
        })
        if db:
            check("B : v5 %/gain par tranches (liste)",
                  db["par_taille"][4]["us_pct"] == 71.3977
                  and db["par_taille"][4]["gain_ms_par_image"] == 0.55,
                  str(db["par_taille"][4]))
            cand = db.get("candidats_retrait_image_identique") or {}
            check("B : candidats marge v1+v2 = 3 % draws (< seuil 10 %)",
                  cand.get("petits_v1v2", {}).get("n_pct") == 3.0,
                  str(cand.get("petits_v1v2")))

        # C — mélange + d_unk 70 % : distance non concluante.
        c = make_log(base, "melange-unk.log", line_old(
            v=[200, 200, 200, 200, 200],
            d=[50, 50, 100, 100, 700],
            vus=[1000, 2000, 3000, 4000, 6000],
            dus=[1500, 1500, 3000, 3000, 7000]))
        profile_checks("C ancien mélange d_unk", c, {
            "d_unk_pct": 70.0, "distance_non_concluante": True,
        })
        rc, txt = run_tool(c)
        check("C : verdict NON CONCLUANTE",
              "NON CONCLUANTE" in txt, txt[:400])
        check("C : candidats présents malgré distance non concluante",
              "## Candidats au retrait image identique" in txt
              and "pas une preuve d'invisibilité" in txt, txt[:400])

        # Absent → n/a, jamais de traceback, exit 0.
        rc, out = run_tool(os.path.join(base, "absent.log"))
        check("absent : exit 0 + n/a",
              rc == 0 and "n/a" in out and "Traceback" not in out, out[:400])
    finally:
        import shutil
        shutil.rmtree(base, ignore_errors=True)

    print("tests drawgroups: %s cas, %s échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
