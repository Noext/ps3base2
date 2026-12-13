#!/usr/bin/env python3
"""Parts par tranche de taille/distance d'un log drawgroups-0152 — décision.

Usage :
  xbox-drawgroups.py LOG [--json] [--frames N] [--skip-windows N]

Lit les fenêtres `drawgroups:` d'un ps3base.log (sonde drawgroups-0152 :
une ligne par 60 present(), remis à zéro à chaque émission) :

  drawgroups: v1=… v2=… v3=… v4=… v5=… draws=…
              d_lt1=… d_1_10=… d_10_100=… d_gt100=… d_unk=…
              vus1=… … vus5=… dus_lt1=… … dus_unk=… total_us=…

Tailles : v1 <16, v2 16–63, v3 64–255, v4 256–1024, v5 >1024 sommets.
Distances (w clip-space du 1er sommet) : d_lt1 <1, d_1_10 1–10,
d_10_100 10–100, d_gt100 >100, d_unk inconnu.

Produit, sur les fenêtres retenues (agrégées) :
  (a) part de chaque tranche de TAILLE en nombre et en temps CPU (µs) ;
  (b) idem pour la DISTANCE ;
  (c) part des « petits lointains » (v1+v2 à distance >10 et >100) — la sonde
      n'émet que les marges taille et distance, pas la table croisée : la
      jonction rapporte les BORNES de Fréchet (max(0, a+b−N) ≤ x ≤ min(a, b))
      et l'estimation sous indépendance, explicitement étiquetées
      ESTIMATION, jamais lues comme un comptage ;
  (d) projection : supprimer une tranche supprime sa part du temps de draw
      CPU → gain en % du temps de draw et en ms/image (= part × total_us /
      1000 / images de la fenêtre) ;
  (e) candidats au retrait image identique : part des draws seuls
      (v1+v2, marge taille EXACTE, sans hypothèse) et des lointains seuls
      (d_gt100, marge distance EXACTE), en nombre et en temps CPU avec
      projection ms/image — plus la jonction « petit + lointain » (c) en
      estimation bornée. AVERTISSEMENT : « petit + lointain » est une
      ESTIMATION, pas une preuve d'invisibilité (un petit draw lointain
      peut rester visible ; la sonde ne prouve ni dégénéré, ni hors
      frustum, ni doublon). Seuil de décision (voir
      docs/perf/DRAWGROUPS-VERDICT.md) : ≥10 % de draws candidats →
      variante frustumcull proposée ; sinon aucun levier de ce côté.

Garde-fou : si d_unk > 50 % des draws (ou des fenêtres retenues en ont plus
de la moitié), la dimension distance est déclarée NON CONCLUANTE (proxy
clip-space non fiable) et ni (b) ni (c) ne concluent.

Piège connu de la sonde : le champ `draws=` reçoit le TOTAL en µs
(`g_drawgroups.total`, rsx_renderer.cpp:3361), pas un nombre de draws — le
nombre de draws est donc toujours recalculé depuis v1+…+v5 et l'écart est
signalé. La cohérence par fenêtre (draws recalculé vs d_* ; total_us vs
Σvus* et Σdus_*) est vérifiée et rapportée.

Fenêtres : par défaut --frames 60 (cadence de la sonde) ; --skip-windows N
écarte les N 1ères (boot). Tolérant : absent/corrompu → n/a, jamais de
traceback. Stdlib uniquement. Lecture seule, aucun run.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import sys

NA = "n/a"
VWIN = 60                      # presents par fenêtre drawgroups (sonde)
UNK_MAX_PCT = 50.0             # au-delà : distance non concluante
VSIZE = ("v1 (<16)", "v2 (16-63)", "v3 (64-255)", "v4 (256-1024)", "v5 (>1024)")
VDIST = ("d_lt1 (<1)", "d_1_10 (1-10)", "d_10_100 (10-100)", "d_gt100 (>100)",
         "d_unk (inconnu)")
FIELDS = ("v1", "v2", "v3", "v4", "v5", "draws",
          "d_lt1", "d_1_10", "d_10_100", "d_gt100", "d_unk",
          "vus1", "vus2", "vus3", "vus4", "vus5",
          "dus_lt1", "dus_1_10", "dus_10_100", "dus_gt100", "dus_unk",
          "total_us")
RE_FIELD = {f: re.compile(r"\b%s=(\d+)" % re.escape(f)) for f in FIELDS}
SMALL_V = (0, 1)               # v1+v2
FAR_D = (2, 3)                 # d_10_100 + d_gt100 (distance > 10)
FAR100_D = (3,)                # d_gt100 (> 100)
CAND_MIN_PCT = 10.0            # seuil ≥10 % de draws candidats (verdict §)
ESTIMATION_WARNING = (
    "AVERTISSEMENT : « petit + lointain » est une ESTIMATION, pas une "
    "preuve d'invisibilité — un petit draw lointain peut rester visible ; "
    "la sonde ne prouve ni dégénéré, ni hors frustum, ni doublon.")


def fmt(v, nd=1):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def pct(part, total):
    return None if (part is None or not total) else 100.0 * float(part) / float(total)


# ------------------------------------------------------------------- parsing

def parse_log(path):
    """Fenêtres drawgroups: d'un log, tolérant (ignorées si illisibles)."""
    r = {"exists": False, "lines_total": 0, "windows": [], "malformed": 0}
    if not path or not os.path.isfile(path):
        return r
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return r
    r["exists"] = True
    with fh:
        for line in fh:
            r["lines_total"] += 1
            i = line.find("drawgroups:")
            if i < 0:
                continue
            seg = line[i:]
            w = {}
            ok = True
            for f in FIELDS:
                m = RE_FIELD[f].search(seg)
                if not m:
                    ok = False
                    break
                w[f] = int(m.group(1))
            if not ok:
                r["malformed"] += 1
                continue
            w["n_draws"] = sum(w["v%d" % k] for k in range(1, 6))
            w["n_d"] = (w["d_lt1"] + w["d_1_10"] + w["d_10_100"]
                        + w["d_gt100"] + w["d_unk"])
            w["us_v"] = sum(w["vus%d" % k] for k in range(1, 6))
            w["us_d"] = (w["dus_lt1"] + w["dus_1_10"] + w["dus_10_100"]
                         + w["dus_gt100"] + w["dus_unk"])
            w["clean"] = (w["n_draws"] == w["n_d"] and w["us_v"] == w["total_us"]
                          and w["us_d"] == w["total_us"])
            r["windows"].append(w)
    return r


# ------------------------------------------------------------------ analyse

def frechet(a, b, n):
    """Bornes de Fréchet de |A∩B| (a, b, total=n) : [max(0,a+b−n), min(a,b)]."""
    if a is None or b is None or n is None:
        return (None, None)
    return (max(0, a + b - n), min(a, b))


def independence(a, b, n):
    if a is None or b is None or not n:
        return None
    return a * b / float(n)


def analyze(path, frames_per_window, skip_windows):
    p = parse_log(path)
    wins = p["windows"][max(0, skip_windows):]
    win_n = len(wins)
    agg = {f: sum(w[f] for w in wins) for f in FIELDS}
    n_draws = sum(agg["v%d" % k] for k in range(1, 6))
    n_d = agg["d_lt1"] + agg["d_1_10"] + agg["d_10_100"] + agg["d_gt100"] + agg["d_unk"]
    us_v = sum(agg["vus%d" % k] for k in range(1, 6))
    us_d = (agg["dus_lt1"] + agg["dus_1_10"] + agg["dus_10_100"]
            + agg["dus_gt100"] + agg["dus_unk"])
    images = win_n * frames_per_window
    total_us = agg["total_us"]

    def slice_block(labels, keys_n, keys_us):
        rows = []
        for lab, kn, ku in zip(labels, keys_n, keys_us):
            n, us = agg[kn], agg[ku]
            rows.append({
                "tranche": lab, "n": n, "n_pct": rnd(pct(n, n_draws)),
                "us": us, "us_pct": rnd(pct(us, total_us)),
                "gain_ms_par_image": rnd(us / 1000.0 / images) if images else None,
                "us_par_draw": rnd(us * 1.0 / n, 2) if n else None,
            })
        return rows

    by_size = slice_block(VSIZE, ["v%d" % k for k in range(1, 6)],
                          ["vus%d" % k for k in range(1, 6)])
    by_dist = slice_block(VDIST,
                          ["d_lt1", "d_1_10", "d_10_100", "d_gt100", "d_unk"],
                          ["dus_lt1", "dus_1_10", "dus_10_100", "dus_gt100",
                           "dus_unk"])

    # Petits lointains : marges seules -> bornes de Fréchet + indépendance.
    def small_far(d_keys, d_us_keys):
        a = sum(agg["v%d" % k] for k in (1, 2))
        b = sum(agg[k] for k in d_keys)
        a_us = agg["vus1"] + agg["vus2"]
        b_us = sum(agg[k] for k in d_us_keys)
        lo, hi = frechet(a, b, n_draws)
        lo_us, hi_us = frechet(a_us, b_us, total_us)
        ind = independence(a, b, n_draws)
        ind_us = independence(a_us, b_us, total_us)
        return {
            "petits_n": a, "lointains_n": b,
            "bornes_n": [lo, hi], "indep_n": rnd(ind),
            "bornes_n_pct": [rnd(pct(lo, n_draws)), rnd(pct(hi, n_draws))],
            "indep_n_pct": rnd(pct(ind, n_draws)),
            "petits_us": a_us, "lointains_us": b_us,
            "bornes_us": [lo_us, hi_us], "indep_us": rnd(ind_us),
            "bornes_us_pct": [rnd(pct(lo_us, total_us)), rnd(pct(hi_us, total_us))],
            "indep_us_pct": rnd(pct(ind_us, total_us)),
            "gain_ms_par_image": {
                "borne_basse": rnd(lo_us / 1000.0 / images) if images else None,
                "indep": rnd(ind_us / 1000.0 / images) if images else None,
                "borne_haute": rnd(hi_us / 1000.0 / images) if images else None,
            },
        }

    sf10 = small_far(["d_10_100", "d_gt100"], ["dus_10_100", "dus_gt100"])
    sf100 = small_far(["d_gt100"], ["dus_gt100"])

    # Candidats au retrait image identique : marges EXACTES + jonction estimée.
    # v1+v2 et d_gt100 seuls sont des agrégats de la sonde (sans hypothèse) ;
    # leur jonction reste une estimation (marges seules, cf. small_far).
    def margin(n, us):
        return {
            "n": n, "n_pct": rnd(pct(n, n_draws)),
            "us": us, "us_pct": rnd(pct(us, total_us)),
            "gain_ms_par_image": rnd(us / 1000.0 / images) if images else None,
        }

    candidats = {
        "petits_v1v2": margin(agg["v1"] + agg["v2"],
                              agg["vus1"] + agg["vus2"]),
        "lointains_d_gt100": margin(agg["d_gt100"], agg["dus_gt100"]),
        "petit_lointain_gt100": sf100,
        "avertissement": ESTIMATION_WARNING,
        "seuil_pct": CAND_MIN_PCT,
    }

    # Garde-fou distance : part agrégée ET fenêtres à >50 % d_unk.
    unk_pct = pct(agg["d_unk"], n_d)
    win_unk_bad = sum(1 for w in wins
                      if w["n_d"] and 100.0 * w["d_unk"] / w["n_d"] > UNK_MAX_PCT)
    dist_inconclusive = bool(
        (unk_pct is not None and unk_pct > UNK_MAX_PCT)
        or (win_n and 2 * win_unk_bad > win_n))

    # Cohérence : champ draws= de la sonde = total µs (pas un nombre).
    draws_field = agg["draws"]
    draws_field_note = (
        "champ draws= (%d) = total_us (%d) mais ≠ nombre de draws recalculé "
        "(%d) : la sonde y écrit le total en µs (rsx_renderer.cpp:3361), "
        "l'outil recalcule toujours depuis v1+…+v5"
        % (draws_field, total_us, n_draws)) if draws_field != n_draws else NA

    # Verdict lisible : tranche dominante en temps, projection chiffrée.
    verdicts = []
    if win_n == 0 or n_draws == 0 or total_us == 0:
        verdict = NA + " (aucune fenêtre drawgroups exploitable)"
    else:
        top = max(by_size, key=lambda r: (r["us"] or 0))
        txt = ("la tranche %s pèse %s %% du temps de draw ; la supprimer "
               "ferait gagner %s ms/image (%s %% des draws)"
               % (top["tranche"], fmt(top["us_pct"]),
                  fmt(top["gain_ms_par_image"], 3), fmt(top["n_pct"])))
        verdicts.append(txt)
        # Candidats : marges exactes (v1+v2 ; d_gt100 si distance concluante).
        cp = candidats["petits_v1v2"]
        txt_c = ("candidats au retrait image identique : petits v1+v2 "
                 "(marge exacte) = %s %% des draws, %s %% du temps, "
                 "gain %s ms/image si supprimés"
                 % (fmt(cp["n_pct"]), fmt(cp["us_pct"]),
                    fmt(cp["gain_ms_par_image"], 3)))
        if dist_inconclusive:
            txt_c += (" ; lointains d_gt100 NON CONCLUANTS (%s)"
                      % ESTIMATION_WARNING)
        else:
            cl = candidats["lointains_d_gt100"]
            txt_c += (" ; lointains d_gt100 (marge exacte) = %s %% des draws, "
                      "%s %% du temps, gain %s ms/image si supprimés"
                      % (fmt(cl["n_pct"]), fmt(cl["us_pct"]),
                         fmt(cl["gain_ms_par_image"], 3)))
            txt_c += (" ; jonction petit+lointain >100 ESTIMATION : %s %% des "
                      "draws (bornes %s–%s %%)"
                      % (fmt(sf100["indep_n_pct"]),
                         fmt(sf100["bornes_n_pct"][0]),
                         fmt(sf100["bornes_n_pct"][1])))
        cand_n = cp["n_pct"]
        if cand_n is not None and cand_n >= CAND_MIN_PCT:
            if dist_inconclusive:
                txt_c += (" ; seuil ≥%.0f %% franchi sur la marge taille "
                          "seule (distance non concluante) → frustumcull "
                          "proposée à prouver par mesure hors-frustum, pas "
                          "par proxy distance (cf. DRAWGROUPS-VERDICT)"
                          % CAND_MIN_PCT)
            else:
                txt_c += (" ; ≥%.0f %% de draws candidats → variante "
                          "frustumcull proposée (cf. DRAWGROUPS-VERDICT)"
                          % CAND_MIN_PCT)
        else:
            txt_c += (" ; <%.0f %% de draws candidats → aucun levier "
                      "image identique de ce côté" % CAND_MIN_PCT)
        verdicts.append(txt_c)
        if dist_inconclusive:
            txt_d = ("distance NON CONCLUANTE : d_unk = %s %% des draws "
                     "(seuil %.0f %%) — le proxy clip-space n'est pas fiable, "
                     "aucune conclusion par distance"
                     % (fmt(unk_pct), UNK_MAX_PCT))
        else:
            est = sf10["indep_us"]
            gain = sf10["gain_ms_par_image"]["indep"]
            txt_d = ("petits lointains (>10) ESTIMATION (marges seules) : "
                     "%s %% des draws (bornes %s–%s %%), %s %% du temps "
                     "(bornes %s–%s %%) ; les supprimer ferait gagner "
                     "%s ms/image (estimation indépendance)"
                     % (fmt(sf10["indep_n_pct"]),
                        fmt(sf10["bornes_n_pct"][0]), fmt(sf10["bornes_n_pct"][1]),
                        fmt(sf10["indep_us_pct"]),
                        fmt(sf10["bornes_us_pct"][0]), fmt(sf10["bornes_us_pct"][1]),
                        fmt(gain, 3)))
            if est is not None:
                verdicts.append(txt_d)
            else:
                txt_d = NA
        verdict = (" ; ".join(verdicts)
                   + (" ; " + txt_d if dist_inconclusive else ""))

    return {
        "source": os.path.basename(os.path.abspath(path)) if path else NA,
        "exists": p["exists"], "lines_total": p["lines_total"],
        "malformed": p["malformed"],
        "n_windows_total": len(p["windows"]), "n_windows": win_n,
        "skip_windows": skip_windows,
        "frames_par_fenetre": frames_per_window, "images": images,
        "n_draws": n_draws, "n_d": n_d,
        "total_us": total_us, "us_v": us_v, "us_d": us_d,
        "draw_ms_par_image": rnd(total_us / 1000.0 / images) if images else None,
        "draws_par_image": rnd(n_draws * 1.0 / images, 2) if images else None,
        "par_taille": by_size, "par_distance": by_dist,
        "petits_lointains_gt10": sf10, "petits_lointains_gt100": sf100,
        "petits_lointains": "estimation (marges seules, bornes de Fréchet)",
        "candidats_retrait_image_identique": candidats,
        "d_unk_pct": rnd(unk_pct), "d_unk_windows_gt50": win_unk_bad,
        "distance_non_concluante": dist_inconclusive,
        "draws_field_note": draws_field_note,
        "fenetres_non_coherentes": sum(1 for w in wins if not w["clean"]),
        "verdict": verdict,
    }


# -------------------------------------------------------------------- rendu

def rows_md(title, rows):
    lines = ["", "## %s" % title, "",
             "| tranche | draws | % draws | µs | % temps | µs/draw | gain si supprimée (ms/img) |",
             "|---|---:|---:|---:|---:|---:|---:|"]
    for r in rows:
        lines.append("| %s | %d | %s | %d | %s | %s | %s |" % (
            r["tranche"], r["n"], fmt(r["n_pct"]), r["us"], fmt(r["us_pct"]),
            fmt(r["us_par_draw"], 2), fmt(r["gain_ms_par_image"], 3)))
    return lines


def small_far_md(title, sf):
    lines = ["", "## %s — ESTIMATION (marges seules)" % title, ""]
    lines.append("- v1+v2 = %d draws ; lointains = %d draws" % (
        sf["petits_n"], sf["lointains_n"]))
    lines.append("- draws petits∩lointains : bornes [%s ; %s] (%s–%s %%), "
                 "estimation indépendance %s (%s %%)"
                 % (fmt(sf["bornes_n"][0], 0), fmt(sf["bornes_n"][1], 0),
                    fmt(sf["bornes_n_pct"][0]), fmt(sf["bornes_n_pct"][1]),
                    fmt(sf["indep_n"], 0), fmt(sf["indep_n_pct"])))
    lines.append("- temps petits∩lointains : bornes [%s ; %s] µs (%s–%s %%), "
                 "estimation indépendance %s µs (%s %%)"
                 % (fmt(sf["bornes_us"][0], 0), fmt(sf["bornes_us"][1], 0),
                    fmt(sf["bornes_us_pct"][0]), fmt(sf["bornes_us_pct"][1]),
                    fmt(sf["indep_us"], 0), fmt(sf["indep_us_pct"])))
    g = sf["gain_ms_par_image"]
    lines.append("- gain si supprimés : %s ms/image (borne basse) / %s "
                 "(estimation) / %s (borne haute)"
                 % (fmt(g["borne_basse"], 3), fmt(g["indep"], 3),
                    fmt(g["borne_haute"], 3)))
    lines.append("- %s" % ESTIMATION_WARNING)
    return lines


def candidats_md(c):
    lines = ["", "## Candidats au retrait image identique", ""]
    p = c["petits_v1v2"]
    lines.append("- petits v1+v2 (marge exacte) : %s draws (%s %%), %s µs "
                 "(%s %%), gain %s ms/image si supprimés"
                 % (fmt(p["n"], 0), fmt(p["n_pct"]), fmt(p["us"], 0),
                    fmt(p["us_pct"]), fmt(p["gain_ms_par_image"], 3)))
    l = c["lointains_d_gt100"]
    lines.append("- lointains d_gt100 (marge exacte) : %s draws (%s %%), "
                 "%s µs (%s %%), gain %s ms/image si supprimés"
                 % (fmt(l["n"], 0), fmt(l["n_pct"]), fmt(l["us"], 0),
                    fmt(l["us_pct"]), fmt(l["gain_ms_par_image"], 3)))
    sf = c["petit_lointain_gt100"]
    lines.append("- jonction petit+lointain >100 (v1+v2 ∩ d_gt100, marges "
                 "seules) : bornes [%s ; %s] draws (%s–%s %%), estimation "
                 "indépendance %s (%s %%) — ESTIMATION"
                 % (fmt(sf["bornes_n"][0], 0), fmt(sf["bornes_n"][1], 0),
                    fmt(sf["bornes_n_pct"][0]), fmt(sf["bornes_n_pct"][1]),
                    fmt(sf["indep_n"], 0), fmt(sf["indep_n_pct"])))
    lines.append("- temps jonction : bornes [%s ; %s] µs (%s–%s %%), "
                 "estimation indépendance %s µs (%s %%) ; gain ms/image : "
                 "%s (borne basse) / %s (estimation) / %s (borne haute)"
                 % (fmt(sf["bornes_us"][0], 0), fmt(sf["bornes_us"][1], 0),
                    fmt(sf["bornes_us_pct"][0]), fmt(sf["bornes_us_pct"][1]),
                    fmt(sf["indep_us"], 0), fmt(sf["indep_us_pct"]),
                    fmt(sf["gain_ms_par_image"]["borne_basse"], 3),
                    fmt(sf["gain_ms_par_image"]["indep"], 3),
                    fmt(sf["gain_ms_par_image"]["borne_haute"], 3)))
    lines.append("- %s" % c["avertissement"])
    lines.append("- seuil de décision : ≥%.0f %% de draws candidats → "
                 "variante frustumcull proposée ; sinon aucun levier image "
                 "identique de ce côté (docs/perf/DRAWGROUPS-VERDICT.md)"
                 % c["seuil_pct"])
    return lines


def to_markdown(r):
    lines = ["# Drawgroups — parts par tranche — `%s`" % r["source"], ""]
    lines.append("- log : %s (%s lignes) ; fenêtres retenues : %s/%s "
                 "(%d 1ères écartées) ; lignes illisibles : %s"
                 % ("oui" if r["exists"] else "absent/n/a",
                    fmt(r["lines_total"], 0), fmt(r["n_windows"], 0),
                    fmt(r["n_windows_total"], 0), r["skip_windows"],
                    fmt(r["malformed"], 0)))
    lines.append("- images couvertes : %s (%s par fenêtre) ; draws : %s "
                 "(%s/image) ; temps de draw : %s ms/image"
                 % (fmt(r["images"], 0), fmt(r["frames_par_fenetre"], 0),
                    fmt(r["n_draws"], 0), fmt(r["draws_par_image"], 2),
                    fmt(r["draw_ms_par_image"], 3)))
    lines.append("- cohérence : total_us=%d, Σvus=%d, Σdus=%d ; fenêtres non "
                 "cohérentes : %d"
                 % (r["total_us"], r["us_v"], r["us_d"],
                    r["fenetres_non_coherentes"]))
    if r["draws_field_note"] != NA:
        lines.append("- %s" % r["draws_field_note"])
    lines.extend(rows_md("Par taille (sommets)", r["par_taille"]))
    lines.extend(rows_md("Par distance clip-space", r["par_distance"]))
    if r["distance_non_concluante"]:
        lines.append("")
        lines.append("**Distance NON CONCLUANTE** : d_unk = %s %% des draws "
                     "(fenêtres >50 %% : %d/%s) — proxy clip-space non fiable."
                     % (fmt(r["d_unk_pct"]), r["d_unk_windows_gt50"],
                        fmt(r["n_windows"], 0)))
        lines.append("- lointains d_gt100 non concluants : marge %s draws "
                     "(%s %%) non interprétable ; jonction petit+lointain "
                     "non conclue. %s"
                     % (fmt(r["candidats_retrait_image_identique"]
                            ["lointains_d_gt100"]["n"], 0),
                        fmt(r["candidats_retrait_image_identique"]
                            ["lointains_d_gt100"]["us_pct"]),
                        ESTIMATION_WARNING))
    else:
        lines.extend(small_far_md("Petits lointains (v1+v2, distance >10)",
                                  r["petits_lointains_gt10"]))
        lines.extend(small_far_md("Petits très loin (v1+v2, distance >100)",
                                  r["petits_lointains_gt100"]))
    lines.extend(candidats_md(r["candidats_retrait_image_identique"]))
    lines.append("")
    lines.append("## Verdict")
    lines.append("")
    lines.append("- %s" % r["verdict"])
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Parts par tranche taille/distance d'un log drawgroups-0152 : "
                    "projection ms/image si une tranche est supprimée.")
    ap.add_argument("log", help="ps3base.log d'une session drawgroups-0152")
    ap.add_argument("--json", action="store_true",
                    help="sortie JSON au lieu du markdown")
    ap.add_argument("--frames", type=int, default=VWIN,
                    help="presents par fenêtre (défaut 60, cadence sonde)")
    ap.add_argument("--skip-windows", type=int, default=0,
                    help="1ères fenêtres écartées (boot, défaut 0)")
    args = ap.parse_args(argv)
    frames = max(1, args.frames)
    skip = max(0, args.skip_windows)
    try:
        result = analyze(args.log, frames, skip)
    except Exception as exc:  # jamais de traceback
        if args.json:
            print(json.dumps({"verdict": NA, "error": str(exc),
                              "par_taille": [], "par_distance": [],
                              "candidats_retrait_image_identique": None},
                             indent=2, ensure_ascii=False))
        else:
            print("# Drawgroups — n/a (%s)" % exc)
            print("")
            print("## Verdict")
            print("")
            print("- %s (erreur : %s)" % (NA, exc))
        return 0
    if args.json:
        print(json.dumps(result, indent=2, ensure_ascii=False))
    else:
        print(to_markdown(result))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : n/a, jamais de traceback
        print("drawgroups : n/a (%s)" % exc)
        print("verdict : %s" % NA)
        sys.exit(0)
