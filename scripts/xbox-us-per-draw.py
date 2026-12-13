#!/usr/bin/env python3
"""µs/draw incrémental par levier (compteurs cumulés) — aucun run, lecture seule.

Usage :
  xbox-us-per-draw.py SESSION [--json] [--bootstrap N] [--block L] [--seed S]
                              [--draws-per-image F]
  xbox-us-per-draw.py DIR_A DIR_B | --arms DIR_A DIR_B ...

Session : sous-dossiers A1/A2/B1/B2 (ou A/B) poolés par bras. Manche : log
direct, ou répertoire (un seul log choisi : le candidat portant le plus de
lignes reconnues parmi ps3base.log/ps3base-session.log/nav.log — jamais de
concaténation, ces logs se recopient).

Sources reconnues, une ligne = une source (priorité dans cet ordre) :
  mirrorlite:  `us_per_draw p50=… avg=… … draws=…` — avg cumulatif entier
               (ml_draw_us_sum/draws, fenêtre 5000), p50 = médiane d'un
               anneau de 64 échantillons.
  stageulite:  `writes=… bytes=… zero_fill_saved=… undef=… draws=…` —
               compteurs cumulés, AUCUN µs : reported en compteurs, jamais
               converti en coût.
  drawprof2:   `before mirror B us, mirror M us (per draw, N draws)` —
               moyennes cumulées depuis le boot (rsx_renderer.cpp).
  drawprof:    `drawprof N draws: pipeline P ms, bind+vert …, index …,
               tail-after-index … (per draw)` — moyennes PAR FENÊTRE
               (compteurs remis à zéro après émission) : valeur directe.
  générique:   tout format `us_per_draw=…`/`avg=…`/`before … us`/
               `mirror … us`/`… µs/draw` avec `draws=…` : cumulatif.

Règle non négociable (leçon mirror-lite) : seul l'`avg`/cumulatif compte.
Le µs/draw incrémental d'une fenêtre = Δ(cumul×draws)/Δdraws entre lignes
consécutives (1re fenêtre = avg lui-même ; drawprof déjà par fenêtre).
Le `p50` (médiane de 64 tirages) est rapporté à titre informatif et marqué
NON FIABLE : l'outil REFUSE explicitement de conclure sur p50 seul — aucun
verdict, Δ ni IC ne l'utilise.

Par bras/série : µs/draw incrémental pondéré par les draws (IC95 bootstrap
par blocs circulaires sur les fenêtres, L=3 défaut), σ, draws, cumul final.
Δ B−A par série commune + IC95. Taille requise pour détecter 0,5 et 1 µs/draw
(puissance 80 %, α=5 %, σ poolée × DEFF blocs) en fenêtres, draws et images
(images via frametimeline.csv `draws` médian, ou --draws-per-image).
Exits : 0 concluant (IC95 Δ primaire exclut 0), 3 non concluant, 2 n/a.
Granularité (miroir du piège p50) : les cumulatifs émis sont entiers ;
différencier des fenêtres courtes (drawprof2 toutes les 1200 draws) sur
valeurs entières amplifie le bruit d'arrondi (±1 µs × draws/Δdraws).
L'outil signale « fen. courte » quand σ(fenêtres) >> |moyenne pondérée| :
dans ce cas, seuls les totaux cumulés (Δ cum. final, pondération draws)
sont lisibles ; les fenêtres ne servent qu'à l'IC par blocs.
Stdlib uniquement.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import random
import re
import sys

NA = "n/a"
SEED = 20261213
DEFAULT_BLOCK = 3
DEFAULT_BOOTSTRAP = 2000
DETECT_US = (0.5, 1.0)
Z_ALPHA = 1.959963984540054
Z_POWER80 = 0.8416212335729143
LOG_CANDIDATES = ("ps3base.log", "ps3base-session.log", "nav.log")
LEG_NAMES = ("A1", "A2", "B1", "B2", "A", "B")

P50_REFUS = ("p50 NON FIABLE (médiane d'un anneau de 64 échantillons) : "
              "signalé à titre informatif seulement — REFUS de conclure sur "
              "p50 seul ; seul l'avg/cumulatif incrémental compte.")

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_ML = re.compile(r"mirrorlite:\s*(.*)$")
RE_SUL = re.compile(r"stageulite:\s*(.*)$")
RE_KV = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)\s*[=:]\s*([0-9]+(?:\.[0-9]+)?)")
RE_DP2 = re.compile(
    r"before mirror\s+([0-9]+(?:\.[0-9]+)?)\s*us,\s*mirror\s+"
    r"([0-9]+(?:\.[0-9]+)?)\s*us\s*\(per draw,\s*(\d+)\s*draws\)")
RE_DP = re.compile(
    r"drawprof\s+(\d+)\s+draws:\s*pipeline\s+([0-9]+(?:\.[0-9]+)?)\s*ms,"
    r"\s*bind\+vert\s+([0-9]+(?:\.[0-9]+)?)\s*ms,"
    r"\s*index\s+([0-9]+(?:\.[0-9]+)?)\s*ms,"
    r"\s*tail-after-index\s+([0-9]+(?:\.[0-9]+)?)\s*ms")
RE_US_WORD = re.compile(
    r"\b(before|mirror|avg|us_per_draw)\b\s*[=: ]\s*([0-9]+(?:\.[0-9]+)?)\s*us\b")
ML_FIELDS = ("p50", "avg", "candidates", "hash_hits", "hash_miss",
             "hash_hit_pct", "memo_hits", "draws")
SUL_FIELDS = ("writes", "bytes", "zero_fill_saved", "undef", "draws")
DP_COMPONENTS = ("pipeline", "bind+vert", "index", "tail-after-index")
def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def fmt_n(v):
    return NA if v is None else ("{:,}".format(int(round(float(v))))).replace(",", " ")


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def quantile(sorted_vals, q):
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def mean_of(vals):
    return sum(vals) / len(vals) if vals else None


def sd_of(vals, mean=None):
    n = len(vals)
    if n < 2:
        return None
    m = mean if mean is not None else mean_of(vals)
    return math.sqrt(sum((v - m) ** 2 for v in vals) / (n - 1))


def median_of(vals):
    return quantile(sorted(vals), 0.50) if vals else None


# ------------------------------------------------------------ parsing log

def _ts_of(line):
    m = RE_TS.match(line)
    return float(m.group(1)) if m else None


def _kv_ints(text, fields):
    out = {}
    for name, val in RE_KV.findall(text):
        if name in fields:
            try:
                out[name] = int(float(val))
            except ValueError:
                pass
    return out


def scan_log(path):
    """Lignes reconnues → événements bruts par série (ordre log)."""
    ev = {"mirrorlite": [], "stageulite": [], "drawprof2.before": [],
          "drawprof2.mirror": [], "drawprof.pipeline": [],
          "drawprof.bind+vert": [], "drawprof.index": [],
          "drawprof.tail-after-index": [], "generic": []}
    if not path or not os.path.isfile(path):
        return ev
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return ev
    with fh:
        for line in fh:
            t = _ts_of(line)
            m = RE_ML.search(line)
            if m:
                f = _kv_ints(m.group(1), ML_FIELDS)
                if f.get("avg") is not None and f.get("draws") is not None:
                    ev["mirrorlite"].append({"t": t, "cumul": float(f["avg"]),
                                             "draws": int(f["draws"]),
                                             "p50": f.get("p50"),
                                             "extra": {k: f.get(k) for k in ML_FIELDS
                                                       if k not in ("avg", "draws", "p50")}})
                continue
            m = RE_SUL.search(line)
            if m:
                f = _kv_ints(m.group(1), SUL_FIELDS)
                if f.get("draws") is not None:
                    ev["stageulite"].append({"t": t, "draws": int(f["draws"]),
                                             "extra": f})
                continue
            m = RE_DP2.search(line)
            if m and "drawprof2" in line:
                n = int(m.group(3))
                ev["drawprof2.before"].append({"t": t, "cumul": float(m.group(1)),
                                               "draws": n})
                ev["drawprof2.mirror"].append({"t": t, "cumul": float(m.group(2)),
                                               "draws": n})
                continue
            m = RE_DP.search(line)
            if m:
                n = int(m.group(1))
                for name, g in zip(DP_COMPONENTS, (2, 3, 4, 5)):
                    ev["drawprof." + name].append(
                        {"t": t, "fenetre": float(m.group(g)) * 1000.0,
                         "draws_cumul": n})
                continue
            if "us_per_draw" in line or "µs/draw" in line or "us/draw" in line:
                kv = dict(RE_KV.findall(line))
                draws = None
                for cand in ("draws", "n", "count"):
                    if cand in kv:
                        try:
                            draws = int(float(kv[cand]))
                        except ValueError:
                            pass
                if draws is not None:
                    for key in ("avg", "us_per_draw", "mean_us",
                                "us_per_draw_avg"):
                        if key in kv:
                            try:
                                val = float(kv[key])
                            except ValueError:
                                continue
                            ev["generic"].append({"t": t, "cumul": val,
                                                  "draws": draws,
                                                  "name": "generic.avg"})
                            break
                    else:
                        m2 = RE_US_WORD.search(line)
                        if m2:
                            ev["generic"].append(
                                {"t": t, "cumul": float(m2.group(2)),
                                 "draws": draws,
                                 "name": "generic." + m2.group(1)})
    return ev


def incremental(events, kind):
    """Événements cumulés → fenêtres {us, ddraws} ; drawprof déjà par fenêtre."""
    wins = []
    if kind == "fenetre":
        for e in events:
            wins.append({"us": float(e["fenetre"]), "ddraws": None,
                         "draws_cumul": e.get("draws_cumul")})
        return wins
    prev = None
    for e in events:
        if prev is None:
            if e["draws"] > 0:
                wins.append({"us": float(e["cumul"]), "ddraws": e["draws"],
                             "draws_cumul": e["draws"]})
        elif e["draws"] > prev["draws"]:
            dd = e["draws"] - prev["draws"]
            us = (e["cumul"] * e["draws"] - prev["cumul"] * prev["draws"]) / dd
            wins.append({"us": float(us), "ddraws": dd,
                         "draws_cumul": e["draws"]})
        prev = e
    return wins


def dedup_events(events):
    """Drop draws égaux/décroissants (doublons inter-logs, redémarrages)."""
    out, last = [], None
    for e in events:
        if last is not None and e["draws"] <= last:
            continue
        out.append(e)
        last = e["draws"]
    return out


def pick_log(leg_dir):
    """1er candidat portant le plus de lignes reconnues (jamais concaténé)."""
    cands = [os.path.join(leg_dir, n) for n in LOG_CANDIDATES
             if os.path.isfile(os.path.join(leg_dir, n))]
    if not cands and os.path.isdir(leg_dir):
        try:
            cands = sorted(os.path.join(leg_dir, f)
                           for f in os.listdir(leg_dir) if f.endswith(".log"))
        except Exception:
            cands = []
    best, best_n = None, -1
    for p in cands:
        ev = scan_log(p)
        n = sum(len(v) for v in ev.values())
        if n > best_n:
            best, best_n = p, n
    return best


def resolve_leg(path):
    if os.path.isfile(path):
        log, label = path, os.path.basename(path)
    elif os.path.isdir(path):
        log = pick_log(path)
        label = os.path.basename(os.path.normpath(path)) or path
    else:
        log, label = None, str(path)
    ev = scan_log(log) if log else {k: [] for k in
                                    ("mirrorlite", "stageulite",
                                     "drawprof2.before", "drawprof2.mirror",
                                     "drawprof.pipeline", "drawprof.bind+vert",
                                     "drawprof.index",
                                     "drawprof.tail-after-index", "generic")}
    series = {}
    for name in ("mirrorlite", "drawprof2.before", "drawprof2.mirror"):
        events = dedup_events(ev.get(name, []))
        if events:
            series[name] = {"kind": "cumulatif", "events": events,
                            "windows": incremental(events, "cumulatif")}
    for name in DP_COMPONENTS:
        key = "drawprof." + name
        events = ev.get(key, [])
        if events:
            series[key] = {"kind": "fenetre", "events": events,
                           "windows": incremental(events, "fenetre")}
    gen = {}
    for e in ev.get("generic", []):
        gen.setdefault(e["name"], []).append(e)
    for name, events in gen.items():
        events = dedup_events(events)
        if events:
            series[name] = {"kind": "cumulatif", "events": events,
                            "windows": incremental(events, "cumulatif")}
    sul = ev.get("stageulite", [])
    sul_events = dedup_events(sul)
    p50s = [e["p50"] for e in ev.get("mirrorlite", []) if e.get("p50") is not None]
    return {"path": path, "label": label, "log": log, "series": series,
            "stageulite_events": sul_events, "p50": p50s,
            "n_lignes": sum(len(v) for v in ev.values())}


def letter_legs(root, letter):
    out = []
    for name in (letter + "1", letter + "2", letter):
        p = os.path.join(root, name)
        if os.path.isdir(p):
            out.append((name, p))
    return out


def resolve_arm(path, letter=None):
    if os.path.isfile(path):
        leg = resolve_leg(path)
        return {"label": leg["label"], "kind": "file", "path": path,
                "legs": [leg]}
    if os.path.isdir(path):
        legs = letter_legs(path, letter) if letter else \
            [(n, os.path.join(path, n)) for n in LEG_NAMES
             if os.path.isdir(os.path.join(path, n))]
        if not legs:
            legs = [(os.path.basename(os.path.normpath(path)) or "manche", path)]
        return {"label": os.path.basename(os.path.normpath(path)) or path,
                "kind": "dir", "path": path,
                "legs": [resolve_leg(d) for _n, d in legs]}
    return {"label": str(path), "kind": "absent", "path": path, "legs": []}


def draws_per_image_of(legs):
    """Médiane des `draws` par image (frametimeline.csv), ou None."""
    vals = []
    for leg in legs:
        p = os.path.join(leg["path"], "frametimeline.csv") \
            if os.path.isdir(leg["path"]) else None
        if not p or not os.path.isfile(p):
            continue
        try:
            with open(p, encoding="utf-8", errors="replace", newline="") as fh:
                for row in csv.DictReader(fh):
                    try:
                        v = float(row.get("draws"))
                    except (TypeError, ValueError):
                        continue
                    if math.isfinite(v) and v > 0:
                        vals.append(v)
        except Exception:
            continue
    return median_of(vals)


# ------------------------------------------------------------ statistiques

def _block_prefix(vals, block):
    ext = vals + vals[:block - 1] if block > 1 else vals
    pref = [0.0]
    for v in ext:
        pref.append(pref[-1] + v)
    return pref


def _resample_mean(pref, n, block, rng):
    total, remaining = 0.0, n
    while remaining > 0:
        ln = block if remaining >= block else remaining
        s = rng.randrange(n)
        total += pref[s + ln] - pref[s]
        remaining -= ln
    return total / n


def bootstrap_ci(vals, n_iter, seed, block=DEFAULT_BLOCK):
    if not vals or len(vals) < 2 or n_iter < 20:
        return None
    blk = max(1, min(block, len(vals)))
    pref = _block_prefix(vals, blk)
    rng = random.Random(seed)
    ests = sorted(_resample_mean(pref, len(vals), blk, rng) for _ in range(n_iter))
    return [round(quantile(ests, 0.025), 4), round(quantile(ests, 0.975), 4)]


def bootstrap_delta_ci(a_vals, b_vals, n_iter, seed, block=DEFAULT_BLOCK):
    """IC95 de Δ = moy(B) − moy(A), blocs circulaires indépendants."""
    if len(a_vals) < 2 or len(b_vals) < 2 or n_iter < 20:
        return None
    ba = max(1, min(block, len(a_vals)))
    bb = max(1, min(block, len(b_vals)))
    pa, pb = _block_prefix(a_vals, ba), _block_prefix(b_vals, bb)
    rng = random.Random(seed)
    diffs = sorted(_resample_mean(pb, len(b_vals), bb, rng)
                   - _resample_mean(pa, len(a_vals), ba, rng)
                   for _ in range(n_iter))
    return [round(quantile(diffs, 0.025), 4), round(quantile(diffs, 0.975), 4)]


def bootstrap_weighted_ci(wins, n_iter, seed, block=DEFAULT_BLOCK):
    """IC95 de la moyenne pondérée par draws (blocs sur (us,dd) appariés).

    Chaque fenêtre contribue us*dd ; le rééchantillonnage par blocs tire des
    blocs de paires (us, ddraws) et recalcule Σus·dd/Σdd. Fenêtres sans
    ddraws (drawprof par fenêtre) → moyenne simple.
    """
    pairs = [(w["us"], w["ddraws"]) for w in wins]
    if len(pairs) < 2 or n_iter < 20:
        return None
    if any(d is None for _u, d in pairs):
        return bootstrap_ci([u for u, _d in pairs], n_iter, seed, block)
    blk = max(1, min(block, len(pairs)))
    n = len(pairs)
    ext = pairs + pairs[:blk - 1] if blk > 1 else pairs
    pu, pd = [0.0], [0.0]
    for u, d in ext:
        pu.append(pu[-1] + u * d)
        pd.append(pd[-1] + d)
    rng = random.Random(seed)
    ests = []
    for _ in range(n_iter):
        su = sd = 0.0
        remaining = n
        while remaining > 0:
            ln = blk if remaining >= blk else remaining
            s = rng.randrange(n)
            su += pu[s + ln] - pu[s]
            sd += pd[s + ln] - pd[s]
            remaining -= ln
        ests.append(su / sd if sd else 0.0)
    ests.sort()
    return [round(quantile(ests, 0.025), 4), round(quantile(ests, 0.975), 4)]


def design_effect(series_list, max_lag=9):
    num, den = 0.0, 0.0
    for vals in series_list:
        n = len(vals)
        if n < 3:
            continue
        m = mean_of(vals)
        var = sum((v - m) ** 2 for v in vals)
        if var <= 0:
            continue
        for lag in range(1, min(max_lag, n - 1) + 1):
            num += sum((vals[i] - m) * (vals[i + lag] - m)
                       for i in range(n - lag))
            den += var
    if den <= 0:
        return 1.0
    return max(1.0, 1.0 + 2.0 * (num / den))


def n_required(sigma, delta_us, deff):
    """Fenêtres/bras pour détecter δ (α=5 % bilatéral, puissance 80 %)."""
    if sigma is None or sigma <= 0 or delta_us <= 0:
        return None
    n = 2.0 * (Z_ALPHA + Z_POWER80) ** 2 * sigma ** 2 / delta_us ** 2
    return {"naif": int(math.ceil(n)), "blocs": int(math.ceil(n * deff))}


def weighted_mean(windows):
    num = den = 0.0
    for w in windows:
        if w["ddraws"]:
            num += w["us"] * w["ddraws"]
            den += w["ddraws"]
    if den:
        return num / den
    return mean_of([w["us"] for w in windows])


def series_summary(leg_series_list, n_iter, seed, block):
    """Résumé d'une série poolée sur les manches d'un bras."""
    windows = [w for s in leg_series_list for w in s["windows"]]
    us_vals = [w["us"] for w in windows]
    ddraws = [w["ddraws"] for w in windows if w["ddraws"]]
    cumul = None
    draws_total = None
    if leg_series_list and all(s["kind"] == "cumulatif"
                                for s in leg_series_list):
        td = tu = 0
        ok = True
        for s in leg_series_list:
            if not s["events"]:
                ok = False
                break
            last = s["events"][-1]
            td += last["draws"]
            tu += last["cumul"] * last["draws"]
        if ok and td:
            cumul = tu / td
            draws_total = td
    if draws_total is None and ddraws:
        draws_total = sum(ddraws)
    us_w = weighted_mean(windows)
    sd_w = sd_of(us_vals)
    return {"n_fenetres": len(windows),
            "us_per_draw": us_w,
            "fenetre_courte": bool(
                sd_w is not None and us_w is not None
                and abs(sd_w) > 3.0 * max(1.0, abs(us_w))),
            "us_simple": mean_of(us_vals),
            "sd": sd_of(us_vals),
            "ci95": bootstrap_weighted_ci(windows, n_iter, seed, block),
            "draws": draws_total,
            "draws_par_fenetre": (mean_of([float(d) for d in ddraws])
                                  if ddraws else None),
            "cumulatif_final": cumul,
            "fenetres_us": us_vals}


PRIMARY_SERIES = ("mirrorlite", "drawprof2.mirror", "drawprof2.before")
PRIMARY_ORDER = {name: i for i, name in enumerate(PRIMARY_SERIES)}


def primary_order(name):
    return PRIMARY_ORDER.get(name, len(PRIMARY_ORDER))


# ------------------------------------------------------------ analyse

def arm_summary(arm, n_iter, seed, block):
    names = []
    for leg in arm["legs"]:
        for name in leg["series"]:
            if name not in names:
                names.append(name)
    series = {}
    for name in names:
        lst = [leg["series"][name] for leg in arm["legs"]
               if name in leg["series"]]
        series[name] = series_summary(lst, n_iter, seed, block)
    p50s = [float(v) for leg in arm["legs"] for v in leg["p50"]]
    sul_lines = sum(len(leg["stageulite_events"]) for leg in arm["legs"])
    sul_totals = {}
    for f in SUL_FIELDS:
        if f != "draws":
            vals = [leg["stageulite_events"][-1]["extra"].get(f)
                    for leg in arm["legs"] if leg["stageulite_events"]]
            vals = [v for v in vals if v is not None]
            sul_totals[f] = sum(vals) if vals else None
    sul_draws = sum(leg["stageulite_events"][-1]["draws"]
                    for leg in arm["legs"] if leg["stageulite_events"]) or None
    ml_totals = {}
    for f in ("candidates", "hash_hits", "hash_miss", "hash_hit_pct",
              "memo_hits"):
        vals = []
        for leg in arm["legs"]:
            evs = leg["series"].get("mirrorlite", {}).get("events", [])
            if evs and evs[-1]["extra"].get(f) is not None:
                vals.append(evs[-1]["extra"][f])
        ml_totals[f] = sum(vals) if vals else None
    return {"label": arm["label"], "legs": [leg["label"] for leg in arm["legs"]],
            "logs": [leg["log"] for leg in arm["legs"] if leg["log"]],
            "n_leg": len(arm["legs"]),
            "n_lignes_reconnues": sum(leg["n_lignes"] for leg in arm["legs"]),
            "series": series,
            "p50_n": len(p50s), "p50_moy": mean_of(p50s),
            "p50_min": min(p50s) if p50s else None,
            "p50_max": max(p50s) if p50s else None,
            "stageulite": {"lignes": sul_lines, "draws": sul_draws,
                           **sul_totals},
            "mirrorlite_compteurs": ml_totals}


def compare_series(sa, sb, n_iter, seed, block, dpi):
    common = sorted(set(sa["series"]) & set(sb["series"]),
                    key=primary_order)
    rows = {}
    for si, name in enumerate(common):
        a, b = sa["series"][name], sb["series"][name]
        delta = (b["us_per_draw"] - a["us_per_draw"]) \
            if (a["us_per_draw"] is not None
                and b["us_per_draw"] is not None) else None
        ci = bootstrap_delta_ci(a["fenetres_us"], b["fenetres_us"],
                                n_iter, seed + si * 31, block)
        # IC95 Δ pondéré déduit des IC95 pondérés des deux bras (SE ≈ largeur/3,92)
        wci = None
        if a["ci95"] and b["ci95"] and delta is not None:
            sea = (a["ci95"][1] - a["ci95"][0]) / 3.92
            seb = (b["ci95"][1] - b["ci95"][0]) / 3.92
            half = 1.96 * math.sqrt(sea * sea + seb * seb)
            wci = [round(delta - half, 4), round(delta + half, 4)]
        sa_sd, sb_sd = a["sd"], b["sd"]
        na, nb = a["n_fenetres"], b["n_fenetres"]
        sigma = None
        if sa_sd is not None and sb_sd is not None and na + nb > 2:
            sigma = math.sqrt(((na - 1) * sa_sd ** 2 + (nb - 1) * sb_sd ** 2)
                              / (na + nb - 2))
        deff = design_effect([a["fenetres_us"], b["fenetres_us"]])
        dpf = None
        for s in (a, b):
            if s["draws_par_fenetre"]:
                dpf = s["draws_par_fenetre"]
                break
        req = {}
        for d_us in DETECT_US:
            r = n_required(sigma, d_us, deff)
            if r is None:
                req["%g" % d_us] = None
            else:
                entry = {"fenetres_naif": r["naif"], "fenetres_blocs": r["blocs"]}
                if dpf:
                    entry["draws_blocs"] = int(math.ceil(r["blocs"] * dpf))
                if dpi:
                    entry["images_naif"] = int(math.ceil(r["naif"] * (dpf or 0) / dpi)) \
                        if dpf else None
                    entry["images_blocs"] = int(math.ceil(r["blocs"] * (dpf or 0) / dpi)) \
                        if dpf else None
                req["%g" % d_us] = entry
        mde = None
        if sigma is not None and na and nb:
            mde = (Z_ALPHA + Z_POWER80) * sigma * math.sqrt(1.0 / na + 1.0 / nb) \
                * math.sqrt(deff)
        rows[name] = {"delta_us": delta, "ic95": ci, "ic95_pondere": wci,
                      "sigma_pooled": sigma, "deff": deff,
                      "n_required": req, "mde_actuel": mde,
                      "draws_par_fenetre": dpf,
                      "draws_par_image": dpi}
    return rows


def pick_primary(rows):
    for name in PRIMARY_SERIES:
        if name in rows and rows[name]["delta_us"] is not None:
            return name
    return None


def verdict_of(rows, primary, sa, sb):
    if primary is None:
        return "n/a", ["aucune série µs/draw commune aux deux bras : Δ n/a, aucune estimation"]
    r = rows[primary]
    delta, ci = r["delta_us"], r["ic95"]
    if ci is None:
        return "non concluant", [
            "IC95 Δ n/a (fenêtres <2 d'un côté) : Δ ponctuel seulement (%s)" % primary]
    if ci[1] < 0:
        return "concluant : baisse", [
            "Δ %s exclut 0 par le bas (borne haute < 0) sur %s" % (primary, primary)]
    if ci[0] > 0:
        return "concluant : hausse", [
            "Δ %s exclut 0 par le haut (borne basse > 0) sur %s" % (primary, primary)]
    req = r["n_required"].get("0.5") or {}
    need = req.get("fenetres_blocs")
    return "non concluant", [
        ("IC95 Δ inclut 0 sur %s ; il faut env. %s fenetres/bras "
         "(env. %s draws) pour detecter 0,5 us/draw (puissance 80 pct)") % (
            primary, fmt_n(need) if need else NA,
            fmt_n(req.get("draws_blocs")) if req.get("draws_blocs") else NA)]


def build(arm_a, arm_b, n_iter, seed, block, dpi_arg):
    sa = arm_summary(arm_a, n_iter, seed, block)
    sb = arm_summary(arm_b, n_iter, seed + 7919, block)
    dpi = dpi_arg or draws_per_image_of(
        arm_a["legs"] + arm_b["legs"])
    rows = compare_series(sa, sb, n_iter, seed, block, dpi)
    primary = pick_primary(rows)
    verdict, raisons = verdict_of(rows, primary, sa, sb)
    notes = []
    if primary is None:
        notes.append("pas de série commune : tableau par bras seulement")
    else:
        notes.append("série primaire : %s (avg/cumulatif incrémental)" % primary)
    if sa["p50_n"] or sb["p50_n"]:
        notes.append(P50_REFUS)
    else:
        notes.append("p50 absent (aucune ligne mirrorlite:) : " + P50_REFUS)
    if sa["stageulite"]["lignes"] or sb["stageulite"]["lignes"]:
        notes.append("stageulite: compteurs sans µs (writes/bytes/zero_fill_saved/"
                     "undef) — jamais convertis en coût ; draws=%s (A) / %s (B)"
                     % (sa["stageulite"]["draws"], sb["stageulite"]["draws"]))
    only_a = sorted(set(sa["series"]) - set(sb["series"]))
    only_b = sorted(set(sb["series"]) - set(sa["series"]))
    if only_a:
        notes.append("séries seulement en A : %s" % ",".join(only_a))
    if only_b:
        notes.append("séries seulement en B : %s" % ",".join(only_b))
    if dpi is None:
        notes.append("images requises n/a (pas de frametimeline draws ni "
                     "--draws-per-image) : fenêtres/draws seulement")
    code = 0 if verdict.startswith("concluant") else \
        (3 if primary is not None else 2)
    return {"a": sa, "b": sb, "delta_par_serie": rows,
            "serie_primaire": primary, "verdict": verdict,
            "verdict_reasons": raisons, "notes": notes,
            "draws_per_image": dpi, "bootstrap": n_iter,
            "block": block, "seed": seed, "exit_code": code,
            "p50_refus": P50_REFUS}


def fmt_ci(ci):
    if not ci:
        return NA
    return "[%s ; %s]" % (fmt(ci[0]), fmt(ci[1]))


def render_text(rep):
    out = []
    for key, title in (("a", "bras A"), ("b", "bras B")):
        s = rep[key]
        out.append("%s : %s (manches %s)" % (title, s["label"],
                                             ",".join(s["legs"]) or NA))
        out.append("  log           : %s" % (", ".join(s["logs"]) or NA))
        for name in sorted(s["series"], key=primary_order):
            r = s["series"][name]
            out.append("  %-24s µs/draw incr. (pond.) %s  IC95 %s  σ %s  "
                       "fen. %d  draws %s  cum. final %s%s"
                       % (name, fmt(r["us_per_draw"]), fmt_ci(r["ci95"]),
                          fmt(r["sd"]), r["n_fenetres"],
                          fmt_n(r["draws"]) if r["draws"] else NA,
                          fmt(r["cumulatif_final"]),
                          " [fen. courte : σ>>moy, totaux cum. seuls lisibles]"
                          if r.get("fenetre_courte") else ""))
        out.append("  p50 (NON FIABLE, info seule) : moy %s (n=%d, min %s, max %s)"
                   % (fmt(s["p50_moy"]), s["p50_n"],
                      s["p50_min"] if s["p50_min"] is not None else NA,
                      s["p50_max"] if s["p50_max"] is not None else NA))
        su = s["stageulite"]
        if su["lignes"]:
            out.append("  stageulite (sans µs)  : %d lignes, draws %s, writes %s, "
                       "bytes %s" % (su["lignes"], fmt_n(su["draws"]) or NA,
                                     su["writes"] if su["writes"] is not None else NA,
                                     su["bytes"] if su["bytes"] is not None else NA))
    out.append("")
    out.append("Δ B−A par série (µs/draw incrémental) :")
    for name in sorted(rep["delta_par_serie"], key=primary_order):
        r = rep["delta_par_serie"][name]
        req = r["n_required"]
        def _need(k, f):
            e = req.get(k) or {}
            return fmt_n(e.get(f)) if e.get(f) else NA
        # (helper local au rendu)
        out.append("  %-24s Δ %s  IC95 %s  σ %s DEFF %s  MDE %s | "
                   "0,5 µs : %s fen. (~%s draws, ~%s img.) | "
                   "1 µs : %s fen. (~%s draws, ~%s img.)"
                   % (name, fmt_signed(r["delta_us"]), fmt_ci(r["ic95"]),
                      fmt(r["sigma_pooled"]), fmt(r["deff"], 2),
                      fmt(r["mde_actuel"]),
                      _need("0.5", "fenetres_blocs"), _need("0.5", "draws_blocs"),
                      _need("0.5", "images_blocs"),
                      _need("1", "fenetres_blocs"), _need("1", "draws_blocs"),
                      _need("1", "images_blocs")))
    out.append("verdict : %s" % rep["verdict"])
    for note in rep["verdict_reasons"]:
        out.append("  raison : %s" % note)
    out.append("REFUS p50 : %s" % P50_REFUS)
    for note in rep["notes"]:
        if note != P50_REFUS:
            out.append("note : %s" % note)
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="µs/draw incrémental par levier (mirrorlite/stageulite/"
                    "drawprof/drawprof2/générique), Δ B−A + IC bootstrap, "
                    "images/draws requis pour 0,5 et 1 µs/draw. p50 : refus "
                    "explicite de conclure.")
    ap.add_argument("paths", nargs="*", help="SESSION, ou DIR_A DIR_B")
    ap.add_argument("--arms", nargs=2, dest="arms_opt",
                    metavar=("DIR_A", "DIR_B"), default=None)
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--bootstrap", type=int, default=DEFAULT_BOOTSTRAP)
    ap.add_argument("--block", type=int, default=DEFAULT_BLOCK)
    ap.add_argument("--seed", type=int, default=SEED)
    ap.add_argument("--draws-per-image", type=float, default=None,
                    help="draws/image pour convertir en images (défaut : "
                         "médiane frametimeline.csv)")
    args = ap.parse_args(argv)
    if args.paths and args.arms_opt is not None:
        ap.error("--arms et positionnels exclusifs")
    if args.arms_opt is not None:
        arm_a = resolve_arm(args.arms_opt[0])
        arm_b = resolve_arm(args.arms_opt[1])
    elif len(args.paths) == 1:
        root = args.paths[0]
        arm_a = resolve_arm(root, "A")
        arm_b = resolve_arm(root, "B")
    elif len(args.paths) == 2:
        arm_a = resolve_arm(args.paths[0])
        arm_b = resolve_arm(args.paths[1])
    else:
        ap.error("il faut SESSION, DIR_A DIR_B ou --arms DIR_A DIR_B")
    n_iter = max(0, args.bootstrap)
    block = max(1, args.block)
    try:
        rep = build(arm_a, arm_b, n_iter, args.seed, block,
                    args.draws_per_image)
    except Exception as exc:  # jamais de traceback
        if args.json:
            print(json.dumps({"tool": "xbox-us-per-draw", "verdict": NA,
                              "error": str(exc), "arms": {}, "delta_par_serie": {},
                              "p50_refus": P50_REFUS}, indent=2,
                             ensure_ascii=False))
        else:
            print("verdict : n/a (%s)" % exc)
            print("REFUS p50 : %s" % P50_REFUS)
        return 2
    if args.json:
        def clean_arm(s):
            out = {k: v for k, v in s.items() if k != "series"}
            out["draws_per_image"] = rep["draws_per_image"]
            out["series"] = {}
            for name, r in s["series"].items():
                out["series"][name] = {
                    k: (rnd(v) if isinstance(v, float) else v)
                    for k, v in r.items() if k != "fenetres_us"}
                out["series"][name]["fenetres_us"] = [rnd(v) for v in r["fenetres_us"]]
            out["p50_moy"] = rnd(s["p50_moy"])
            return out
        payload = {"tool": "xbox-us-per-draw", "a": clean_arm(rep["a"]),
                   "b": clean_arm(rep["b"]),
                   "delta_par_serie": rep["delta_par_serie"],
                   "serie_primaire": rep["serie_primaire"],
                   "verdict": rep["verdict"],
                   "verdict_reasons": rep["verdict_reasons"],
                   "notes": rep["notes"], "p50_refus": P50_REFUS,
                   "draws_per_image": rep["draws_per_image"],
                   "bootstrap": rep["bootstrap"], "block": rep["block"],
                   "seed": rep["seed"],
                   "text": render_text(rep)}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
    else:
        print(render_text(rep))
    return rep["exit_code"]


if __name__ == "__main__":
    sys.exit(main())
