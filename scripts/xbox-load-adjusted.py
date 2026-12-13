#!/usr/bin/env python3
"""% >=3 vb et % >=4 vb ajustés à charge de référence — aucun run.

Contexte (AA-RESULT-0408) : `draws/image` tardif (2ᵉ moitié de la fenêtre
demandée, `--late-frac` défaut 0,5 : ≥10 s sur 20 s, ≥31 s sur 62 s ;
CHARGE-WINDOW-FIX, cf. xbox-regime-check.py) détermine `% ≥3 vb`
(35,9 % à 1058, 51,7 % à 1110, 66,9 % à 1250) ; à DLL
identique le bruit est compositionnel. La mesure se lit donc **à charge
fixée** : chaque manche/bras est projeté à une charge de référence
(défaut 1000 draws/image) par régression sur `draws/image`.

Usage :
  xbox-load-adjusted.py SESSION [--reference-load N] [--late-frac F] [--json]
  xbox-load-adjusted.py MANCHE [MANCHE2 ...] [--reference-load N] [--late-frac F] [--json]
  xbox-load-adjusted.py --table [--archives RACINE ...] [--late-frac F] [--json]

SESSION contient A1/ B1/ B2/ A2/ (ABBA) ou A/ B/. MANCHE est un dossier
de manche (frames.bin GFRM1 + ps3base.log [+ frametimeline.csv]) ou un
chemin frames.bin/frametimeline.csv direct. Deux bras implicites si les
manches sont A/B (ou A1+A2 / B1+B2 poolés) ; sinon bras unique.
`--legs A1 B1 B2` nomme explicitement les manches d'une session.

Modèle (par métrique ≥3 vb et ≥4 vb) : régression linéaire (points de %)
sur la charge tardive, pente **commune** estimée sur toutes les images
fenêtrées des manches fournies (intra-manche, parts fixes — jamais de
pente entre manches seule, dégénérée à N=2) ; ajusté =
brut + pente·(référence − charge_mean_window/late). La pente est
clippée à [−0,004 ; +0,40] pts/draw (garde-fou anti-extrapolation) et
chaque ajusté est clippé [0 ; 100]. Si la pente intra-manche est
inestimable (<2 manches, ≤5 images avec draws, variance nulle) : repli
sur la pente entre manches (≥2 points), sinon pente 0 signalée.
IC bootstrap (1000 rééchantillons, graine fixe) : resampling par image
dans chaque manche pour la pente, binomial séparé pour les taux bruts ;
IC = percentiles 2,5/97,5 de l'ajusté bootstrapé (pente + taux resamplés).
Verdict A/B **sur les valeurs ajustées** : Δ=B−A (≥3 vb) bootstrapé ;
`amélioration` si IC95 < 0, `dégradation` si IC95 > 0, sinon `neutre`
(≥4 vb = garde-fou, jamais objectif). Sources vb/convention de fenêtre
identiques à `xbox-vb-dist.py` (gvbs/log exacts, gap/csv estimés étiquetés,
fenêtre marche `ly-` [t+at+5,0 ; t+at+for], span sinon signalé) ; tardif =
fraction `--late-frac` (défaut 0,5) de la fenêtre demandée, sinon même
fraction du span observé (repli : span tronqué ⇒ tardif sur fenêtre
demandée, n réduit signalé) ; Δ refusé si sources incomparables, n poolé
<100/bras, n tardif poolé <100/bras, <2 manches ou pente non estimée —
verdict alors `indéterminée`, jamais d'invention.

`--table` : courbe de référence charge → vb attendu depuis les archives
(défaut racine `/root/Dev/ps3/xbox-proof`, manches `fair-session-*/A*|B*`
avec frames.bin exploitable). Régression entre manches (chaque manche =
un point : charge tardive, % ≥3/≥4 vb) + ajustement linéaire et table
700–1400 draws par pas de 50 (extrapolation signalée hors plage observée).
Tolérant : manche absente/illisible → `n/a` + note, jamais de traceback.

Exit : 0 = ajustés/verdict rendus, 1 = usage/IO, 3 = indéterminée.
Stdlib uniquement.
"""

from __future__ import annotations

import argparse
import bisect
import collections
import csv
import json
import math
import os
import re
import struct
import sys

NA = "n/a"
Z95 = 1.959963984540054
VB_MS = 1000.0 / 60.0
MIN_POOL = 100
N_LATE_MIN = 100               # images tardives min. par bras (poolé)
WALK_GUARD_S = 5.0
LATE_FRAC_DEFAULT = 0.5        # tardif = 2ᵉ moitié de la fenêtre demandée
                               # (CHARGE-WINDOW-FIX : ≥10 s sur 20 s,
                               #  ≥31 s sur 62 s) ; span : 2ᵉ moitié observée
MATCH_JOIN_TOL_S = 0.05
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
ABBA = ("A1", "B1", "B2", "A2")
SIMPLE = ("A", "B")
DEFAULT_REF = 1000.0
N_BOOT = 1000
SEED = 20261213
SLOPE_MIN, SLOPE_MAX = -0.004, 0.40   # pts/draw, garde-fou
DEFAULT_ARCHIVES = ("/root/Dev/ps3/xbox-proof",)
REF_ARCHIVE_LEGS = (
    "fair-session-nopace-hist-0124/A",
    "fair-session-unifone-hist-2332/A",
    "fair-session-finishgate-fix-0038/A",
    "fair-session-framebudget-hist-0117/A",
    "fair-session-gridanchor-hist-0025/A",
    "fair-session-aa-abba-2332/A1",
    "fair-session-aa-abba-2332/B1",
    "fair-session-aa-abba-2332/B2",
)

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")
GVBS_REC = struct.Struct("<4q3q2Q2I")
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_VPAD = re.compile(
    r"vpad file:\s*(\S+)\s+at\s+([0-9]+(?:\.[0-9]+)?)s\s+for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FB_VB = re.compile(r"framebudget:\s*f=(\d+).*?\bvb=(\d+)\s+total_ms=")
RE_FB_DRAWS = re.compile(r"\bdraws=(\d+)")


def fmt(v, nd=2):
    return NA if v is None else ("%%.%df" % nd) % float(v)


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def pct(k, n):
    return round(100.0 * k / n, 4) if n else None


def clip(v, lo, hi):
    return None if v is None else max(lo, min(hi, v))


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


def rng_binomial(rng, n, p):
    """Binomial(n,p) sans numpy (somme de Bernoulli si n petit, normale si grand)."""
    if n <= 0 or p is None:
        return 0
    p = max(0.0, min(1.0, p))
    if p == 0.0:
        return 0
    if p == 1.0:
        return n
    if n * p * (1.0 - p) < 30.0 and n <= 4000:
        return sum(1 for _ in range(n) if rng.random() < p)
    mu = n * p
    sd = math.sqrt(n * p * (1.0 - p))
    v = int(round(rng.gauss(mu, sd)))
    return max(0, min(n, v))


# -------------------------------------------------------------- statistiques

def wilson(k, n, z=Z95):
    if not n:
        return None
    p = k / n
    denom = 1.0 + z * z / n
    centre = (p + z * z / (2.0 * n)) / denom
    half = z * math.sqrt(p * (1.0 - p) / n + z * z / (4.0 * n * n)) / denom
    return (max(0.0, centre - half), min(1.0, centre + half))


def frac_row(k, n):
    ci = wilson(k, n) if n else None
    return {"k": k, "n": n, "pct": pct(k, n) if n else None,
            "ic95_pct": [rnd(100.0 * ci[0]) if ci else None,
                         rnd(100.0 * ci[1]) if ci else None]}


def ols_slope(points):
    """Pente OLS (y sur x) de points (x,y) ; None si dégénérée."""
    pts = [(x, y) for x, y in points if x is not None and y is not None]
    n = len(pts)
    if n < 2:
        return None
    mx = sum(x for x, _y in pts) / n
    my = sum(y for _x, y in pts) / n
    sxx = sum((x - mx) ** 2 for x, _y in pts)
    if sxx <= 0:
        return None
    return sum((x - mx) * (y - my) for x, y in pts) / sxx


def ols_fit(points):
    """(intercept, pente) OLS ; (None, None) si <2 points ou variance nulle."""
    pts = [(x, y) for x, y in points if x is not None and y is not None]
    n = len(pts)
    if n < 2:
        return None, None
    mx = sum(x for x, _y in pts) / n
    my = sum(y for _x, y in pts) / n
    sxx = sum((x - mx) ** 2 for x, _y in pts)
    if sxx <= 0:
        return None, None
    b = sum((x - mx) * (y - my) for x, y in pts) / sxx
    return my - b * mx, b


def within_slope(per_leg_pairs3, per_leg_pairs4):
    """Pente commune intra-manche (parts fixes) : (b3, b4) en pts/draw.

    per_leg_pairs* : liste par manche de [(draws, y01)] fenêtrés, draws>0.
    """
    def _one(per_leg):
        num = den = 0.0
        used = 0
        for pairs in per_leg:
            if len(pairs) < 3:
                continue
            mx = sum(x for x, _y in pairs) / len(pairs)
            my = sum(y for _x, y in pairs) / len(pairs)
            d = sum((x - mx) ** 2 for x, _y in pairs)
            if d <= 0:
                continue
            used += 1
            num += sum((x - mx) * (y - my) for x, y in pairs)
            den += d
        if used == 0 or den <= 0:
            return None
        return 100.0 * num / den
    return _one(per_leg_pairs3), _one(per_leg_pairs4)


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié) → (records, info) ; records=[(t,gap,draws|None,nb|None)]."""
    info = {"paired": False, "holes": 0, "partial_bytes": 0, "bad": 0, "notes": []}
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        info["notes"].append("frames.bin illisible (%s)" % exc)
        return None, info
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        info["notes"].append("frames.bin sans en-tête GFRM1 (lu %r)" % data[:8])
        return None, info
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    info["partial_bytes"] = len(body) % REC_SIZE
    if info["partial_bytes"]:
        info["notes"].append("queue partielle de %d o ignorée" % info["partial_bytes"])
    if nblocks < 2:
        info["notes"].append("frames.bin tronqué (%d enregistrement(s))" % nblocks)
        return [], info
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired, gvbs = False, []
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append((nb_vb, vb_seq, t_flip))
        if ok and cand and all(cand[i][1] <= cand[i + 1][1] for i in range(len(cand) - 1)):
            paired, gvbs = True, cand
    info["paired"] = paired
    if paired:
        info["holes"] = sum(1 for c in gvbs if c[2] == -1)
        if info["holes"]:
            info["notes"].append("%d flip(s) GVBS1 sans flip_done (t=-1) exclus des vb" % info["holes"])
        g_blocks = blocks[0::2]
    else:
        g_blocks = blocks
    records, bad = [], 0
    for idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap = float(row[0]), float(row[1])
        draws = int(row[13])
        if not (math.isfinite(t) and math.isfinite(gap)) or gap < 0:
            bad += 1
            continue
        nb_vb = None
        if paired and idx < len(gvbs) and gvbs[idx][2] != -1:
            nb_vb = gvbs[idx][0]
        records.append((t, gap, draws if draws > 0 else None, nb_vb))
    info["bad"] = bad
    if bad:
        info["notes"].append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return records, info


def scan_log(path):
    s = {"vpads": [], "fb": []}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            m_ts = RE_TS.match(line)
            if not m_ts:
                continue
            t = float(m_ts.group(1))
            mv = RE_VPAD.search(line)
            if mv:
                s["vpads"].append((t, mv.group(1), float(mv.group(2)), float(mv.group(3))))
                continue
            mf = RE_FB_VB.search(line)
            if mf:
                md = RE_FB_DRAWS.search(line)
                s["fb"].append((t, int(mf.group(1)), int(mf.group(2)),
                                (int(md.group(1)) if md and int(md.group(1)) > 0 else None)))
    return s


def leg_window(injections, window_kind):
    if window_kind == "all":
        return None
    name, guard = (("ly-", WALK_GUARD_S) if window_kind == "marche" else ("r2", 5.2))
    cand = [v for v in injections if v[1] == name]
    if not cand:
        return None
    t_line, _n, at_s, for_s = cand[-1]
    return {"kind": window_kind,
            "lo": round(t_line + at_s + guard, 6),
            "hi": round(t_line + at_s + for_s, 6),
            "source": "%s t=%.3f at=%.2fs for=%.2fs" % (name, t_line, at_s, for_s)}


def in_window(t, window):
    return window is None or window["lo"] <= t <= window["hi"]


def draw_lookup(records, fb_rows):
    pairs = sorted((t, dr) for (t, _g, dr, _nb) in (records or []) if dr is not None)
    if not pairs and fb_rows:
        pairs = sorted((t, dr) for (t, _f, _vb, dr) in fb_rows if dr is not None)
    return [p[0] for p in pairs], [p[1] for p in pairs]


def nearest_draws(t, dates, values, tol=MATCH_JOIN_TOL_S):
    if t is None or not dates:
        return None
    j = bisect.bisect_left(dates, t)
    best = None
    for k in (j - 1, j):
        if 0 <= k < len(dates) and (best is None or abs(dates[k] - t) < abs(dates[best] - t)):
            best = k
    if best is not None and abs(dates[best] - t) <= tol:
        return values[best]
    return None


def pick_source(records, fb_rows, csv_gaps, window, want):
    """(source_id, exact_bool, [(t|None, vb, draws|None)], notes) — idem vb-dist."""
    notes = []
    order = ["gvbs", "log", "gap", "csv"] if want == "auto" else [want]
    dates, dvals = draw_lookup(records, fb_rows)
    for src in order:
        if src == "gvbs" and records:
            rows = [(t, nb, dr) for (t, _g, dr, nb) in records
                    if nb is not None and in_window(t, window)]
            if rows:
                return ("gvbs", True, rows, notes)
        elif src == "log" and fb_rows:
            rows = []
            for (t, _f, vb, dr_fb) in fb_rows:
                if not in_window(t, window):
                    continue
                dr = nearest_draws(t, dates, dvals)
                if dr is None:
                    dr = dr_fb
                rows.append((t, vb, dr))
            if rows:
                return ("log", True, rows, notes)
        elif src == "gap" and records:
            rows = [(t, int(round(g / VB_MS)), dr)
                    for (t, g, dr, _nb) in records if in_window(t, window)]
            if rows:
                notes.append("vb ESTIMÉ = round(gap/16,6667 ms) — jamais présenté comme exact")
                return ("gap", False, rows, notes)
        elif src == "csv" and csv_gaps:
            rows = [(None, int(round(g / VB_MS)), None) for g in csv_gaps]
            notes.append("csv : span complet, vb ESTIMÉ = round(gap_ms/16,6667 ms)")
            return ("csv", False, rows, notes)
    return (None, False, [], notes)


def late_threshold(records, window, late_frac=LATE_FRAC_DEFAULT):
    """Seuil tardif absolu (t ≥ seuil) + métadonnées (LATE-ALIGN).

    Avec fenêtre : `lo + late_frac·(hi−lo)` — moitié de la fenêtre
    demandée (défaut 0,5 : ≥10 s sur 20 s, ≥31 s sur 62 s). Sans
    fenêtre (span/`all`) : même fraction du span observé
    (`tmin + frac·(tmax−tmin)`), étiquetée « span ». Repli documenté :
    span tronqué avant la fin demandée ⇒ tardif calculé sur la fenêtre
    demandée, n réduit et signalé, jamais inventé.
    """
    recs = [(t, dr) for (t, _g, dr, _nb) in (records or []) if dr is not None]
    if not recs:
        return None, {"span": window is None, "req_span_s": None,
                      "frac": late_frac}
    if window is not None:
        lo, hi = float(window["lo"]), float(window["hi"])
        return lo + late_frac * (hi - lo), {"span": False,
                                            "req_span_s": round(hi - lo, 3),
                                            "frac": late_frac}
    tmin, tmax = recs[0][0], recs[-1][0]
    return tmin + late_frac * (tmax - tmin), {"span": True,
                                              "req_span_s": round(tmax - tmin, 3),
                                              "frac": late_frac}


def late_and_mean(records, window, late_frac=LATE_FRAC_DEFAULT):
    """(charge_tardive, n_tardif, charge_moy_fenetre, span_bool, inex) sur GFRM1."""
    recs = [(t, dr) for (t, _g, dr, _nb) in (records or []) if dr is not None]
    total = len(records or [])
    info = {"late": None, "n_late": 0, "mean_win": None, "span": False,
            "inexploitables": total - len(recs),
            "n_late_min": N_LATE_MIN, "n_late_suffisant": False}
    if not recs:
        return info
    seuil, meta = late_threshold(records, window, late_frac)
    info.update(meta)
    info["late_s"] = (rnd(seuil - float(window["lo"]), 3)
                      if window is not None and seuil is not None else None)
    if window is not None:
        lo, hi = float(window["lo"]), float(window["hi"])
        win = [dr for (t, dr) in recs if lo <= t <= hi]
        late = [dr for (t, dr) in recs if seuil <= t <= hi]
    else:
        win = [dr for (_t, dr) in recs]
        late = [dr for (t, dr) in recs if t >= seuil]
    info["n_late"] = len(late)
    info["n_late_suffisant"] = len(late) >= N_LATE_MIN
    if late:
        info["late"] = rnd(sum(late) / len(late), 1)
    if win:
        info["mean_win"] = rnd(sum(win) / len(win), 1)
    return info


def analyze_leg(legdir, window_kind, source_want, late_frac=LATE_FRAC_DEFAULT):
    label = os.path.basename(os.path.abspath(legdir)) or "manche"
    d = {"label": label, "path": os.path.abspath(legdir), "present": False,
         "source": None, "exact": False, "window": None, "notes": [],
         "images": [], "pairs3": [], "pairs4": [], "load": None,
         "load_info": None, "n": 0, "k_ge3": 0, "k_ge4": 0,
         "pct_ge3": None, "pct_ge4": None}
    if os.path.isfile(legdir) and os.path.basename(legdir) in ("frames.bin", "frametimeline.csv"):
        legdir = os.path.dirname(os.path.abspath(legdir))
        d["path"] = legdir
    if not os.path.isdir(legdir):
        d["notes"].append("manche absente : %s" % legdir)
        return d
    d["present"] = True
    injections, fb_by_file = [], {}
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if os.path.isfile(p):
            s = scan_log(p)
            injections.extend(s["vpads"])
            if s["fb"]:
                fb_by_file[name] = s["fb"]
    seen, uniq = set(), []
    for v in sorted(injections):
        if v not in seen:
            seen.add(v)
            uniq.append(v)
    injections = uniq
    fb_rows = []
    for name in LOG_CANDIDATES:
        if name in fb_by_file:
            fb_rows = fb_by_file[name]
            break
    window = leg_window(injections, window_kind)
    if window_kind != "all" and window is None:
        d["notes"].append("fenêtre %s indéterminée (aucune injection exploitable) : span complet" % window_kind)
    d["window"] = window
    records = None
    fpath = os.path.join(legdir, "frames.bin")
    if os.path.isfile(fpath):
        records, finfo = parse_frames_bin(fpath)
        d["notes"].extend(finfo["notes"])
    else:
        d["notes"].append("frames.bin absent")
    if records is None and os.path.isfile(fpath):
        records = []
        d["notes"].append("frames.bin illisible/sans en-tête GFRM1")
    csv_gaps = []
    cpath = os.path.join(legdir, "frametimeline.csv")
    if os.path.isfile(cpath):
        try:
            with open(cpath, encoding="utf-8", errors="replace", newline="") as fh:
                for row in csv.DictReader(fh):
                    try:
                        g = float(row.get("gap_ms"))
                    except (TypeError, ValueError):
                        continue
                    if math.isfinite(g) and g >= 0:
                        csv_gaps.append(g)
        except Exception as exc:
            d["notes"].append("frametimeline.csv illisible (%s)" % exc)
    src, exact, rows, src_notes = pick_source(records or [], fb_rows, csv_gaps, window, source_want)
    d["notes"].extend(src_notes)
    if src is None:
        d["notes"].append("aucun vb exploitable (ni GVBS1, ni log vb=, ni gap frames.bin/csv)")
        d["load_info"] = late_and_mean(records, window, late_frac)
        d["load"] = d["load_info"]["late"]
        return d
    d["source"], d["exact"] = src, exact
    d["images"] = rows
    d["n"] = len(rows)
    d["k_ge3"] = sum(1 for _t, vb, _dr in rows if vb >= 3)
    d["k_ge4"] = sum(1 for _t, vb, _dr in rows if vb >= 4)
    if d["n"]:
        d["pct_ge3"] = pct(d["k_ge3"], d["n"])
        d["pct_ge4"] = pct(d["k_ge4"], d["n"])
    d["pairs3"] = [(float(dr), 1.0 if vb >= 3 else 0.0) for (_t, vb, dr) in rows if dr]
    d["pairs4"] = [(float(dr), 1.0 if vb >= 4 else 0.0) for (_t, vb, dr) in rows if dr]
    d["load_info"] = late_and_mean(records, window, late_frac)
    d["load"] = d["load_info"]["late"]
    return d


# ------------------------------------------------------------------- bras

def arm_of_leg(name):
    u = (name or "").upper()
    if u.startswith("A"):
        return "A"
    if u.startswith("B"):
        return "B"
    return None


def resolve_legs(paths, explicit_legs, window_kind, source_want,
                 late_frac=LATE_FRAC_DEFAULT):
    """→ (legs dict {nom: leg}, arm_legs {A:[...], B:[...]}, mode, notes)."""
    notes = []
    if explicit_legs:
        base = paths[0] if paths else "."
        legs = {}
        for nm in explicit_legs:
            legs[nm] = analyze_leg(os.path.join(base, nm), window_kind,
                                   source_want, late_frac)
        arm_legs = {"A": [n for n in explicit_legs if arm_of_leg(n) == "A"],
                    "B": [n for n in explicit_legs if arm_of_leg(n) == "B"]}
        return legs, arm_legs, "explicit", notes
    if len(paths) == 1 and os.path.isdir(paths[0]):
        sub = {n: os.path.join(paths[0], n) for n in ABBA + SIMPLE
               if os.path.isdir(os.path.join(paths[0], n))}
        if sub:
            names = [n for n in ABBA if n in sub] or [n for n in SIMPLE if n in sub]
            if not names:
                names = sorted(sub)
            legs = {nm: analyze_leg(sub[nm], window_kind, source_want,
                                     late_frac) for nm in names}
            arm_legs = {"A": [n for n in names if arm_of_leg(n) == "A"],
                        "B": [n for n in names if arm_of_leg(n) == "B"]}
            return legs, arm_legs, "session", notes
    legs, arm_legs = {}, {"A": [], "B": []}
    for p in paths:
        nm = os.path.basename(os.path.abspath(p)) or "manche"
        if nm in legs:
            parent = os.path.basename(os.path.dirname(os.path.abspath(p)))
            nm = ("%s/%s" % (parent, nm)) if parent else (nm + "?")
        legs[nm] = analyze_leg(p, window_kind, source_want, late_frac)
        arm = arm_of_leg(nm.split("/")[-1])
        if arm:
            arm_legs[arm].append(nm)
    return legs, arm_legs, "legs", notes


def pool_stats(legs, names):
    """Pool (k,n) + charge tardive pondérée + pairs par manche."""
    k3 = k4 = n = 0
    used, srcs, exacts = [], [], []
    late_num = late_den = 0.0
    pairs3, pairs4 = [], []
    for nm in names:
        lg = legs.get(nm)
        if lg is None or lg["n"] == 0 or lg["source"] is None:
            continue
        used.append(nm)
        srcs.append(lg["source"])
        exacts.append(lg["exact"])
        k3 += lg["k_ge3"]
        k4 += lg["k_ge4"]
        n += lg["n"]
        li = lg.get("load_info") or {}
        if li.get("late") is not None and li.get("n_late"):
            late_num += li["late"] * li["n_late"]
            late_den += li["n_late"]
        pairs3.append(lg["pairs3"])
        pairs4.append(lg["pairs4"])
    load = rnd(late_num / late_den, 1) if late_den else None
    return {"legs_used": used, "k_ge3": k3, "k_ge4": k4, "n": n,
            "pct_ge3": pct(k3, n) if n else None,
            "pct_ge4": pct(k4, n) if n else None,
            "load_late": load, "n_late": int(late_den),
            "sources": srcs, "exact": all(exacts) if exacts else False,
            "source_id": (srcs[0] if srcs and len(set(srcs)) == 1 else
                          ("mixte-exact" if exacts and all(exacts) else ("mixte" if srcs else None))),
            "pairs3": pairs3, "pairs4": pairs4}


def comparable_pools(pa, pb):
    if pa["n"] == 0 or pb["n"] == 0:
        return False, "bras sans distribution vb exploitable"
    if pa["exact"] and pb["exact"]:
        return True, ""
    if pa["source_id"] is not None and pa["source_id"] == pb["source_id"]:
        return True, ""
    return False, ("sources incomparables (%s vs %s : exact vs estimé ou ids "
                   "différents) — verdict refusé plutôt qu'inventé" % (pa["source_id"], pb["source_id"]))


def boot_adjusted(legs, arm_names_map, ref, n_boot=N_BOOT):
    """Bootstrap par image (pente intra-manche + taux) → ajustés + IC.

    Retourne dict avec pentes (3/4), valeurs brutes/ajustées par bras et
    par manche (ajusté IC95, pente bootstrap), Δ ajustés B−A + IC95.
    """
    import random
    rng = random.Random(SEED)
    all_legs = list(legs.values())
    usable = [lg for lg in all_legs if lg["n"] > 0 and lg["source"] is not None]
    per3 = [lg["pairs3"] for lg in usable]
    per4 = [lg["pairs4"] for lg in usable]
    b3, b4 = within_slope(per3, per4)
    slope_kind = "intra-manche (parts fixes)"
    if b3 is None or b4 is None:
        # repli : pente entre manches sur (charge tardive, % brut)
        pts3 = [(lg["load"], lg["pct_ge3"]) for lg in usable if lg["load"] is not None]
        pts4 = [(lg["load"], lg["pct_ge4"]) for lg in usable if lg["load"] is not None]
        eb3, eb4 = ols_slope(pts3), ols_slope(pts4)
        if b3 is None and eb3 is not None:
            b3, slope_kind = eb3, "entre manches (repli)"
        if b4 is None and eb4 is not None:
            b4, slope_kind = eb4, slope_kind if eb3 is not None else "entre manches (repli)"
    if b3 is None and b4 is None:
        slope_kind = "non estimable"
    elif b3 is None or b4 is None:
        slope_kind = "partielle (%s)" % slope_kind
    raw_b3 = b3
    if b3 is not None:
        b3 = clip(b3, SLOPE_MIN, SLOPE_MAX)
    if b4 is not None:
        b4 = clip(b4, SLOPE_MIN, SLOPE_MAX)
    slope_clipped = (raw_b3 is not None and b3 is not None and abs(raw_b3 - b3) > 1e-12)

    def adjust(pct_raw, load, slope):
        if pct_raw is None or load is None or slope is None:
            return None
        return clip(pct_raw + slope * (ref - load), 0.0, 100.0)

    arms = {}
    for arm, names in arm_names_map.items():
        if not names:
            continue
        pool = pool_stats(legs, names)
        arms[arm] = {"pool": pool,
                     "adj_ge3": adjust(pool["pct_ge3"], pool["load_late"], b3),
                     "adj_ge4": adjust(pool["pct_ge4"], pool["load_late"], b4)}
    leg_adj = {}
    for nm, lg in legs.items():
        adj3 = adjust(lg["pct_ge3"], lg["load"], b3)
        adj4 = adjust(lg["pct_ge4"], lg["load"], b4)
        leg_adj[nm] = {"adj_ge3": adj3, "adj_ge4": adj4,
                       "load_late": lg["load"], "n": lg["n"]}

    # bootstrap : pentes resamplées par image + taux binomial bruts
    boots = {a: {"adj3": [], "adj4": []} for a in arms}
    boot_slopes3, boot_slopes4 = [], []
    # index des manches utilisables pour le resampling de pente
    idx3 = [i for i, pairs in enumerate(per3) if len(pairs) >= 3]
    idx4 = [i for i, pairs in enumerate(per4) if len(pairs) >= 3]
    # positions des paires par manche utilisable (ordre = usable)
    for _rep in range(n_boot):
        # pente bootstrapée (intra-manche resamplée par image)
        def boot_one(per, idxs):
            if not idxs:
                return None
            num = den = 0.0
            for i in idxs:
                pairs = per[i]
                m = len(pairs)
                if m == 0:
                    continue
                samp = [pairs[rng.randrange(m)] for _ in range(m)]
                mx = sum(x for x, _y in samp) / m
                my = sum(y for _x, y in samp) / m
                num += sum((x - mx) * (y - my) for x, y in samp)
                den += sum((x - mx) ** 2 for x, _y in samp)
            if den <= 0:
                return None
            return clip(100.0 * num / den, SLOPE_MIN, SLOPE_MAX)
        bb3 = boot_one(per3, idx3)
        bb4 = boot_one(per4, idx4)
        if bb3 is None:
            bb3 = b3
        if bb4 is None:
            bb4 = b4
        if bb3 is not None:
            boot_slopes3.append(bb3)
        if bb4 is not None:
            boot_slopes4.append(bb4)
        for arm, names in arm_names_map.items():
            if arm not in arms:
                continue
            pool = arms[arm]["pool"]
            if pool["n"] == 0 or pool["pct_ge3"] is None:
                continue
            # taux brut bootstrapé (binomial sur k/n poolés)
            p3 = pool["pct_ge3"] / 100.0
            p4 = pool["pct_ge4"] / 100.0 if pool["pct_ge4"] is not None else None
            k3b = rng_binomial(rng, pool["n"], p3)
            raw3b = 100.0 * k3b / pool["n"]
            a3 = adjust(raw3b, pool["load_late"], bb3)
            if a3 is not None:
                boots[arm]["adj3"].append(a3)
            if p4 is not None:
                k4b = rng_binomial(rng, pool["n"], p4)
                raw4b = 100.0 * k4b / pool["n"]
                a4 = adjust(raw4b, pool["load_late"], bb4)
                if a4 is not None:
                    boots[arm]["adj4"].append(a4)

    def ci(vals):
        if not vals:
            return [None, None]
        s = sorted(vals)
        return [rnd(quantile(s, 0.025)), rnd(quantile(s, 0.975))]

    for arm in arms:
        arms[arm]["adj_ge3_ic95"] = ci(boots[arm]["adj3"])
        arms[arm]["adj_ge4_ic95"] = ci(boots[arm]["adj4"])
        # pente commune bootstrapée (même IC pour les deux bras)
    slope_ci3 = ci(boot_slopes3)
    slope_ci4 = ci(boot_slopes4)

    # manches : IC bootstrapés individuels (taux seul, pente commune fixée
    # à l'estimée + bruit binomial) — rapide, borné.
    for nm, lg in legs.items():
        if lg["n"] == 0 or lg["pct_ge3"] is None:
            leg_adj[nm]["adj_ge3_ic95"] = [None, None]
            leg_adj[nm]["adj_ge4_ic95"] = [None, None]
            continue
        vals3, vals4 = [], []
        for _rep in range(n_boot):
            k3b = rng_binomial(rng, lg["n"], lg["pct_ge3"] / 100.0)
            a3 = adjust(100.0 * k3b / lg["n"], lg["load"], b3)
            if a3 is not None:
                vals3.append(a3)
            if lg["pct_ge4"] is not None:
                k4b = rng_binomial(rng, lg["n"], lg["pct_ge4"] / 100.0)
                a4 = adjust(100.0 * k4b / lg["n"], lg["load"], b4)
                if a4 is not None:
                    vals4.append(a4)
        leg_adj[nm]["adj_ge3_ic95"] = ci(vals3)
        leg_adj[nm]["adj_ge4_ic95"] = ci(vals4)

    return {"b3": b3, "b4": b4, "b3_raw": raw_b3, "slope_kind": slope_kind,
            "slope_clipped": slope_clipped,
            "slope_ic95_ge3": slope_ci3, "slope_ic95_ge4": slope_ci4,
            "arms": arms, "legs_adj": leg_adj,
            "boots": boots, "ci": ci}


def build_report(legs, arm_legs, mode, paths, ref, window_kind, source_want,
                 late_frac=LATE_FRAC_DEFAULT):
    arm_names = {a: [n for n in ns if n in legs] for a, ns in arm_legs.items()
                 if ns}
    # bras unique : étiquette = première manche dispo
    single = None
    if not arm_names:
        names = list(legs)
        single = names[0] if names else None
        if single:
            arm_names = {single: [single]}
    boot = boot_adjusted(legs, arm_names, ref)
    b3, b4 = boot["b3"], boot["b4"]
    notes = []
    if b3 is None and b4 is None:
        notes.append("pente non estimable (ni intra-manche ≥3 images avec draws, "
                     "ni ≥2 manches avec charge) : ajustés = bruts, verdict indéterminé")
    elif boot["slope_kind"].startswith("entre"):
        notes.append("pente de repli entre manches (intra-manche inestimable) : "
                     "à interpréter avec prudence")
    if boot["slope_clipped"]:
        notes.append("pente clippée au garde-fou [%s ; %s] pts/draw" % (SLOPE_MIN, SLOPE_MAX))

    rep = {"params": {"reference_load": ref, "window": window_kind,
                      "source": source_want, "late_frac": late_frac,
                      "n_boot": N_BOOT, "seed": SEED,
                      "mode": mode, "paths": [os.path.abspath(p) for p in paths]},
           "slope": {"ge3_pts_per_draw": rnd(b3, 6),
                     "ge3_pts_per_100_draws": rnd(100.0 * b3, 3) if b3 is not None else None,
                     "ge4_pts_per_draw": rnd(b4, 6),
                     "ge3_ic95": boot["slope_ic95_ge3"],
                     "ge4_ic95": boot["slope_ic95_ge4"],
                     "kind": boot["slope_kind"], "clipped": boot["slope_clipped"]},
           "legs": {}, "bras": {}, "comparaison": None, "notes": notes,
           "verdict": "indéterminée", "verdict_adj": None}
    for nm, lg in legs.items():
        la = boot["legs_adj"].get(nm, {})
        rep["legs"][nm] = {
            "label": lg["label"], "path": lg["path"], "present": lg["present"],
            "source": lg["source"], "exact": lg["exact"], "window": lg["window"],
            "notes": lg["notes"], "n": lg["n"], "k_ge3": lg["k_ge3"], "k_ge4": lg["k_ge4"],
            "pct_ge3_brut": lg["pct_ge3"], "pct_ge4_brut": lg["pct_ge4"],
            "load_late": lg["load"],
            "load_info": lg.get("load_info"),
            "adj_ge3": rnd(la.get("adj_ge3")), "adj_ge4": rnd(la.get("adj_ge4")),
            "adj_ge3_ic95": la.get("adj_ge3_ic95"), "adj_ge4_ic95": la.get("adj_ge4_ic95")}
    for arm, info in boot["arms"].items():
        pool = info["pool"]
        rep["bras"][arm] = {
            "legs_used": pool["legs_used"], "n": pool["n"],
            "k_ge3": pool["k_ge3"], "k_ge4": pool["k_ge4"],
            "pct_ge3_brut": pool["pct_ge3"], "pct_ge4_brut": pool["pct_ge4"],
            "load_late": pool["load_late"],
            "adj_ge3": rnd(info["adj_ge3"]), "adj_ge4": rnd(info["adj_ge4"]),
            "adj_ge3_ic95": info["adj_ge3_ic95"], "adj_ge4_ic95": info["adj_ge4_ic95"],
            "adj_ge3_brut_ic95_wilson": frac_row(pool["k_ge3"], pool["n"])["ic95_pct"] if pool["n"] else [None, None],
            "source": pool["source_id"], "exact": pool["exact"]}

    # verdict A/B sur valeurs ajustées (≥3 vb), si deux bras comparables
    pair = None
    if "A" in rep["bras"] and "B" in rep["bras"]:
        pair = ("A", "B")
    elif len(rep["bras"]) == 2:
        ks = sorted(rep["bras"])
        pair = (ks[0], ks[1])
    if pair is None:
        rep["verdict"] = "indéterminée (bras unique : pas de Δ)"
        rep["comparaison"] = {"comparable": False,
                              "raison": "bras unique (pas de Δ A/B)"}
        return rep
    a_arm, b_arm = pair
    pa = boot["arms"][a_arm]["pool"]
    pb = boot["arms"][b_arm]["pool"]
    ok, raison = comparable_pools(pa, pb)
    comp = {"comparable": ok, "raison": raison or None,
            "delta_brut_ge3": None, "delta_adj_ge3": None,
            "delta_adj_ge3_ic95": None, "delta_adj_ge4": None,
            "delta_adj_ge4_ic95": None}
    if not ok:
        rep["comparaison"] = comp
        rep["verdict"] = "indéterminée"
        rep["verdict_adj"] = "indéterminée"
        return rep
    if pa["n"] < MIN_POOL or pb["n"] < MIN_POOL:
        comp["raison"] = ("effectif poolé insuffisant (%d vs %d < %d/bras)"
                          % (pa["n"], pb["n"], MIN_POOL))
        rep["comparaison"] = comp
        rep["verdict"] = "indéterminée"
        rep["verdict_adj"] = "indéterminée"
        return rep
    if pa["n_late"] < N_LATE_MIN or pb["n_late"] < N_LATE_MIN:
        comp["raison"] = ("images tardives insuffisantes (%d vs %d < %d/bras "
                          "poolées) : Δ ajusté refusé"
                          % (pa["n_late"], pb["n_late"], N_LATE_MIN))
        rep["comparaison"] = comp
        rep["verdict"] = "indéterminée"
        rep["verdict_adj"] = "indéterminée"
        return rep
    if b3 is None or b4 is None or pa["load_late"] is None or pb["load_late"] is None:
        comp["raison"] = ("pente ou charge tardive inestimable (pente=%s/%s, "
                          "charges %s/%s) : Δ ajusté refusé"
                          % (fmt(b3), fmt(b4), fmt(pa["load_late"], 0), fmt(pb["load_late"], 0)))
        rep["comparaison"] = comp
        rep["verdict"] = "indéterminée"
        rep["verdict_adj"] = "indéterminée"
        return rep
    if pa["pct_ge3"] is not None and pb["pct_ge3"] is not None:
        comp["delta_brut_ge3"] = rnd(pb["pct_ge3"] - pa["pct_ge3"])
    adj_a3 = boot["arms"][a_arm]["adj_ge3"]
    adj_b3 = boot["arms"][b_arm]["adj_ge3"]
    adj_a4 = boot["arms"][a_arm]["adj_ge4"]
    adj_b4 = boot["arms"][b_arm]["adj_ge4"]
    if None not in (adj_a3, adj_b3):
        comp["delta_adj_ge3"] = rnd(adj_b3 - adj_a3)
    if None not in (adj_a4, adj_b4):
        comp["delta_adj_ge4"] = rnd(adj_b4 - adj_a4)
    # Δ bootstrapé : apparier les rééchantillons par position (même graine
    # de boucle, listes de même longueur si les deux bras bootent).
    ba3, bb3l = boot["boots"][a_arm]["adj3"], boot["boots"][b_arm]["adj3"]
    ba4, bb4l = boot["boots"][a_arm]["adj4"], boot["boots"][b_arm]["adj4"]
    diffs3 = [x - y for x, y in zip(bb3l, ba3)] if ba3 and bb3l else []
    diffs4 = [x - y for x, y in zip(bb4l, ba4)] if ba4 and bb4l else []
    if diffs3:
        s = sorted(diffs3)
        comp["delta_adj_ge3_ic95"] = [rnd(quantile(s, 0.025)), rnd(quantile(s, 0.975))]
        lo, hi = comp["delta_adj_ge3_ic95"]
        if lo is not None and hi is not None:
            if hi < 0:
                comp["verdict_adj"] = "amélioration"
            elif lo > 0:
                comp["verdict_adj"] = "dégradation"
            else:
                comp["verdict_adj"] = "neutre"
    if diffs4:
        s = sorted(diffs4)
        comp["delta_adj_ge4_ic95"] = [rnd(quantile(s, 0.025)), rnd(quantile(s, 0.975))]
    comp["comparable"] = True
    rep["comparaison"] = comp
    rep["verdict"] = comp.get("verdict_adj") or "indéterminée"
    rep["verdict_adj"] = rep["verdict"]
    return rep


# --------------------------------------------------------------------- table

def build_table(archives, ref, window_kind, source_want,
                late_frac=LATE_FRAC_DEFAULT):
    """Courbe de référence charge→vb depuis les archives (manches = points)."""
    points = []
    seen = set()
    notes = []
    for root in archives:
        if not root or not os.path.isdir(root):
            notes.append("archive absente : %s" % root)
            continue
        # manches connues d'abord (ordre stable), puis tout fair-session-*/* découvert
        cands = []
        for rel in REF_ARCHIVE_LEGS:
            p = os.path.join(root, rel)
            if os.path.isdir(p):
                cands.append(p)
        try:
            for name in sorted(os.listdir(root)):
                if not name.startswith("fair-session-"):
                    continue
                sdir = os.path.join(root, name)
                if not os.path.isdir(sdir):
                    continue
                for sub in sorted(os.listdir(sdir)):
                    # courbe de référence = bras A (DLL témoin) des archives ;
                    # les B1/B2 A/A (même DLL) sont déjà dans REF_ARCHIVE_LEGS.
                    if sub[:1] == "A" and arm_of_leg(sub):
                        p = os.path.join(sdir, sub)
                        if os.path.isdir(p) and p not in cands:
                            cands.append(p)
        except Exception as exc:
            notes.append("découverte archives illisible (%s) : %s" % (root, exc))
        for p in cands:
            if p in seen:
                continue
            seen.add(p)
            lg = analyze_leg(p, window_kind, source_want, late_frac)
            if lg["n"] == 0 or lg["load"] is None or lg["pct_ge3"] is None:
                continue
            pts3 = None
            points.append({"leg": os.path.join(os.path.basename(os.path.dirname(p)),
                                                os.path.basename(p)),
                           "path": p, "load_late": lg["load"], "n": lg["n"],
                           "pct_ge3": lg["pct_ge3"], "pct_ge4": lg["pct_ge4"],
                           "source": lg["source"], "exact": lg["exact"]})
    points.sort(key=lambda d: d["load_late"])
    fit3 = [(d["load_late"], d["pct_ge3"]) for d in points]
    fit4 = [(d["load_late"], d["pct_ge4"]) for d in points if d["pct_ge4"] is not None]
    a3, b3 = ols_fit(fit3)
    a4, b4 = ols_fit(fit4)
    lo_obs = points[0]["load_late"] if points else None
    hi_obs = points[-1]["load_late"] if points else None
    table = []
    for load in range(700, 1450, 50):
        def pred(a, b):
            return rnd(clip(a + b * load, 0.0, 100.0)) if (a is not None and b is not None) else None
        table.append({"load": load, "pct_ge3_pred": pred(a3, b3),
                      "pct_ge4_pred": pred(a4, b4),
                      "extrapolation": (lo_obs is not None and (load < lo_obs or load > hi_obs))})
    # r gé3
    r3 = None
    if len(fit3) >= 3 and a3 is not None:
        mx = sum(x for x, _y in fit3) / len(fit3)
        my = sum(y for _x, y in fit3) / len(fit3)
        sxx = sum((x - mx) ** 2 for x, _y in fit3)
        syy = sum((y - my) ** 2 for _x, y in fit3)
        if sxx > 0 and syy > 0:
            r3 = rnd(sum((x - mx) * (y - my) for x, y in fit3) / math.sqrt(sxx * syy))
    return {"params": {"archives": list(archives), "reference_load": ref,
                       "window": window_kind, "source": source_want,
                       "late_frac": late_frac},
            "notes": notes, "n_points": len(points), "points": points,
            "fit_ge3": {"intercept": rnd(a3), "slope_pts_per_draw": rnd(b3, 6),
                        "pred_at_reference": rnd(clip(a3 + b3 * ref, 0.0, 100.0)) if (a3 is not None and b3 is not None) else None,
                        "r": r3},
            "fit_ge4": {"intercept": rnd(a4), "slope_pts_per_draw": rnd(b4, 6),
                        "pred_at_reference": rnd(clip(a4 + b4 * ref, 0.0, 100.0)) if (a4 is not None and b4 is not None) else None},
            "observed_load_range": [lo_obs, hi_obs], "table": table}


# --------------------------------------------------------------------- rendu

def _src_tag_arm(bras):
    if bras is None:
        return "source=n/a"
    return "source=estimée" if not bras.get("exact") else "source=%s" % (bras.get("source") or "exacte")


def _load_txt(load):
    return fmt(load, 0)


def text_report(rep):
    p = rep["params"]
    lines = ["xbox-load-adjusted — %% ≥3/≥4 vb ajustés à charge de référence %.0f draws/image"
             % p["reference_load"]]
    lines.append("pente (intra-manche, pts/100 draws) : ≥3 vb=%s IC95 [%s ; %s] ; ≥4 vb=%s [%s ; %s] (%s%s)"
                 % (fmt(rep["slope"]["ge3_pts_per_100_draws"], 2),
                    fmt(rep["slope"]["ge3_ic95"][0], 2), fmt(rep["slope"]["ge3_ic95"][1], 2),
                    fmt(rep["slope"]["ge4_pts_per_draw"] is not None and 100.0 * rep["slope"]["ge4_pts_per_draw"] or None, 2),
                    fmt(rep["slope"]["ge4_ic95"][0] is not None and 100.0 * rep["slope"]["ge4_ic95"][0] or None, 2),
                    fmt(rep["slope"]["ge4_ic95"][1] is not None and 100.0 * rep["slope"]["ge4_ic95"][1] or None, 2),
                    rep["slope"]["kind"], ", clippée" if rep["slope"]["clipped"] else ""))
    for nm, lg in rep["legs"].items():
        lines.append("  %s [%s, %s] n=%s charge tardive=%s brute ≥3 vb=%s%% ≥4 vb=%s%% → ajustée@%.0f ≥3 vb=%s%% IC95 [%s ; %s] ≥4 vb=%s%% IC95 [%s ; %s]"
                     % (nm, lg["source"] or NA, "exact" if lg["exact"] else "estimé",
                        lg["n"] if lg["n"] else NA, _load_txt(lg["load_late"]),
                        fmt(lg["pct_ge3_brut"], 1), fmt(lg["pct_ge4_brut"], 1),
                        p["reference_load"], fmt(lg["adj_ge3"], 1),
                        fmt((lg["adj_ge3_ic95"] or [None, None])[0], 1),
                        fmt((lg["adj_ge3_ic95"] or [None, None])[1], 1),
                        fmt(lg["adj_ge4"], 1),
                        fmt((lg["adj_ge4_ic95"] or [None, None])[0], 1),
                        fmt((lg["adj_ge4_ic95"] or [None, None])[1], 1)))
        for note in (lg["notes"] or [])[:4]:
            lines.append("    note : " + note)
    for arm, b in rep["bras"].items():
        lines.append("bras %s [src=%s] n=%s (%s) charge tardive=%s brute ≥3 vb=%s%% ≥4 vb=%s%% → ajustée@%.0f ≥3 vb=%s%% IC95 [%s ; %s] ≥4 vb=%s%% IC95 [%s ; %s]"
                     % (arm, b["source"] or NA, b["n"], "+".join(b["legs_used"]),
                        _load_txt(b["load_late"]), fmt(b["pct_ge3_brut"], 1),
                        fmt(b["pct_ge4_brut"], 1), p["reference_load"],
                        fmt(b["adj_ge3"], 1), fmt(b["adj_ge3_ic95"][0], 1),
                        fmt(b["adj_ge3_ic95"][1], 1), fmt(b["adj_ge4"], 1),
                        fmt(b["adj_ge4_ic95"][0], 1), fmt(b["adj_ge4_ic95"][1], 1)))
    comp = rep.get("comparaison") or {}
    if comp.get("comparable"):
        lines.append("Δ ajusté@%.0f (B−A) ≥3 vb=%s pts IC95 [%s ; %s] (brut Δ=%s pts) ; ≥4 vb=%s pts IC95 [%s ; %s]"
                     % (p["reference_load"], fmt(comp["delta_adj_ge3"], 1),
                        fmt((comp["delta_adj_ge3_ic95"] or [None, None])[0], 1),
                        fmt((comp["delta_adj_ge3_ic95"] or [None, None])[1], 1),
                        fmt(comp["delta_brut_ge3"], 1), fmt(comp["delta_adj_ge4"], 1),
                        fmt((comp["delta_adj_ge4_ic95"] or [None, None])[0], 1),
                        fmt((comp["delta_adj_ge4_ic95"] or [None, None])[1], 1)))
    elif comp.get("raison"):
        lines.append("Δ ajusté refusé : %s" % comp["raison"])
    for note in rep["notes"]:
        lines.append("note : " + note)
    lines.append("verdict (sur valeurs ajustées) : %s — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme objectif atteint"
                 % rep["verdict"])
    return "\n".join(lines)


def text_table(rep):
    p = rep["params"]
    lines = ["xbox-load-adjusted --table — courbe de référence (archives, fenêtre %s, source %s)"
             % (p["window"], p["source"])]
    if rep["notes"]:
        for note in rep["notes"]:
            lines.append("note : " + note)
    lines.append("points (manche : charge tardive -> %% >=3 vb / %% >=4 vb) :")
    for d in rep["points"]:
        lines.append("  %-40s charge=%s n=%s ≥3 vb=%s%% ≥4 vb=%s%% [%s]"
                     % (d["leg"], _load_txt(d["load_late"]), d["n"],
                        fmt(d["pct_ge3"], 1), fmt(d["pct_ge4"], 1),
                        d["source"] or NA))
    f3, f4 = rep["fit_ge3"], rep["fit_ge4"]
    lines.append("fit ≥3 vb : y=%s + %s×charge (r=%s), prédit@%.0f=%s%% ; fit ≥4 vb : y=%s + %s×charge, prédit@%.0f=%s%%"
                 % (fmt(f3["intercept"], 2), fmt(f3["slope_pts_per_draw"], 5), fmt(f3["r"], 3),
                    p["reference_load"], fmt(f3["pred_at_reference"], 1),
                    fmt(f4["intercept"], 2), fmt(f4["slope_pts_per_draw"], 5),
                    p["reference_load"], fmt(f4["pred_at_reference"], 1)))
    lo, hi = rep["observed_load_range"]
    lines.append("charge observée [%s ; %s] ; table (extrapolation=*) :"
                 % (_load_txt(lo), _load_txt(hi)))
    lines.append("  charge | %% >=3 vb attendu | %% >=4 vb attendu")
    for row in rep["table"]:
        lines.append("  %5d%s | %s%% | %s%%" % (row["load"], "*" if row["extrapolation"] else " ",
                                                fmt(row["pct_ge3_pred"], 1), fmt(row["pct_ge4_pred"], 1)))
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="%% ≥3/≥4 vb ajustés à charge de référence (aucun run).")
    ap.add_argument("paths", nargs="*", help="session ou manches (dossiers ou frames.bin)")
    ap.add_argument("--legs", nargs="+", metavar="LEG",
                    help="manches d'une session (sous-dossiers de la session[, 1er chemin])")
    ap.add_argument("--window", choices=("marche", "all"), default="marche")
    ap.add_argument("--source", choices=("auto", "gvbs", "log", "gap", "csv"), default="auto")
    ap.add_argument("--reference-load", type=float, default=DEFAULT_REF,
                    help="charge de référence draws/image (défaut 1000)")
    ap.add_argument("--late-frac", type=float, default=LATE_FRAC_DEFAULT,
                    metavar="FRAC",
                    help="fraction tardive de la fenêtre demandée "
                         "(défaut 0,5 = 2ᵉ moitié : ≥10 s sur 20 s, "
                         "≥31 s sur 62 s ; span : fraction du span observé)")
    ap.add_argument("--table", action="store_true",
                    help="courbe de référence depuis les archives (mode --table)")
    ap.add_argument("--archives", nargs="+", metavar="RACINE",
                    help="racines d'archives pour --table (défaut %s)" % " ".join(DEFAULT_ARCHIVES))
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    try:
        if args.table:
            rep = build_table(args.archives or list(DEFAULT_ARCHIVES),
                              args.reference_load, args.window, args.source,
                              args.late_frac)
            print(json.dumps(rep, indent=2, ensure_ascii=False) if args.json
                  else text_table(rep))
            return 0 if rep["n_points"] >= 2 else 3
        if not args.paths and not args.legs:
            ap.print_help(sys.stderr)
            return 1
        if args.reference_load is None or not math.isfinite(args.reference_load) or args.reference_load < 0:
            print("erreur : --reference-load doit être un nombre ≥ 0", file=sys.stderr)
            return 1
        if args.late_frac is None or not math.isfinite(args.late_frac) \
                or not (0.0 < args.late_frac < 1.0):
            print("erreur : --late-frac invalide (%s, 0 < FRAC < 1 attendu)"
                  % args.late_frac, file=sys.stderr)
            return 1
        legs, arm_legs, mode, _notes = resolve_legs(
            args.paths, args.legs, args.window, args.source, args.late_frac)
        if not legs:
            print("erreur : aucune manche exploitable", file=sys.stderr)
            return 1
        # explicite : étiquettes par nom de manche si collision
        rep = build_report(legs, arm_legs, mode, args.paths,
                           args.reference_load, args.window, args.source,
                           args.late_frac)
        print(json.dumps(rep, indent=2, ensure_ascii=False) if args.json
              else text_report(rep))
        if rep["verdict"].startswith("indéterminée"):
            return 3
        return 0
    except Exception as exc:  # jamais de traceback
        err = {"erreur": "%s : %s" % (type(exc).__name__, exc)}
        print(json.dumps(err, ensure_ascii=False) if args.json
              else "erreur : %s" % err["erreur"], file=sys.stderr if not args.json else sys.stdout)
        return 1


if __name__ == "__main__":
    sys.exit(main())
