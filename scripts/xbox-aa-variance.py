#!/usr/bin/env python3
"""Variance A/A entre sessions, même DLL — protocole AA-VARIANCE, aucun run.

Usage :
  xbox-aa-variance.py MANCHE [MANCHE2 ...] [--window marche|all]
      [--source auto|gvbs|log|gap] [--target PTS] [--strict-md5] [--json]

Chaque MANCHE est un dossier de manche `frames-hist` (bras A : frames.bin
GFRM1 [+GVBS1], ps3base.log/nav.log, share-md5.txt). On agrège N manches
supposées issues de la **même DLL** (md5 relu par manche dans
`share-md5.txt`, homogénéité signalée, refusée avec --strict-md5) et l'on
produit, pour `% ≥3 vb`, `% ≥4 vb`, `gap` moyen et `draw` moyen par manche :

  - distribution des N valeurs (moyenne, écart-type échantillon s,
    CV = s/moyenne, médiane, min/max) ;
  - IC95 de la moyenne (t de Student, df = N−1) ;
  - intervalle de prédiction à 95 % pour une **nouvelle** session :
    moy ± t·s·√(1+1/N) (tronqué à [0 ; 100] pour les %) ;
  - bruit binomial intra-manche (racine de p(1−p)/n) moyenné et écart-type
    « effet session » en excès : √(s² − var_binomiale_moy) — la part du
    bruit qui ne vient pas de l'échantillonnage des images ;
  - MDE (effet minimal détectable, α = 5 % bilatéral, puissance 80 %) pour
    m = 1, 2, 3, 4, 6 sessions par bras **non appariées** :
    (z.975+z.80)·s·√(2/m), et variante t à df = N−1 (s de calibrage) ;
  - nombre de sessions/bras requis pour un effet cible (--target, défaut
    5,8 pts sur ≥3 vb) : ⌈2·((z.975+z.80)·s/cible)²⌉.

Fenêtre `marche` : dernière injection `ly-` du log, [t+at+5,0 ; t+at+for]
(même convention que xbox-vb-dist.py), sinon span complet signalé par
manche. Sources vb par priorité auto (jamais mélangées en silence, légende
par manche) : `gvbs` (nb_vb exact GVBS1 apparié), `log` (`framebudget: vb=`
exact), `gap` (`round(gap/16,6667 ms)` estimé, ~26 % d'images mal classées
vs tick exact sur la référence). `gap`/`draw` moyens viennent de
frames.bin fenêtré.

Interprétation (docs/perf/AA-VARIANCE.md) : s est le bruit **entre
sessions**. Un levier ne peut être détecté entre sessions indépendantes
que s'il dépasse le MDE du design choisi ; en session appariée ABBA, le
levier de comparaison pertinent est l'écart-type des Δ intra-session
(Σ annule la dérive), à estimer sur les paires A1/A2 — hors de ce script.

Exit : 0 = distribution/MDE rendus, 1 = usage/IO, 3 = indéterminée
(< 2 manches exploitables, ou md5 hétérogènes avec --strict-md5).
Stdlib uniquement, lecture seule.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import struct
import sys

NA = "n/a"
Z975 = 1.959963984540054           # quantile 97,5 % loi normale
Z80 = 0.8416212335729143           # quantile 80 % loi normale
ZSUM = Z975 + Z80                  # α=5 % bilatéral, puissance 80 %
VB_MS = 1000.0 / 60.0              # période vblank (60 Hz)
WALK_GUARD_S = 5.0                 # ly- : +at+5,0 (comme xbox-vb-dist.py)
DEFAULT_TARGET_PTS = 5.8           # cible MDE80 session simple (ABBA-SESSIONS)
MDE_M = (1, 2, 3, 4, 6)            # sessions/bras du tableau MDE

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ..., draws@13 (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")  # ... nb_vb@7, vb_seq@8 (80 o)
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s+for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_BUILD = re.compile(r"\bbuild:\s*id\s+(\S+)")
RE_FB_VB = re.compile(r"framebudget:\s*f=(\d+).*?\bvb=(\d+)\s+total_ms=")
RE_MD5 = re.compile(r"\b[0-9a-f]{32}\b")
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


# ------------------------------------------------------- loi de Student (t)

def _betacf(a, b, x):
    """Fraction continue de la bêta incomplète (Numerical Recipes)."""
    qab, qap, qam = a + b, a + 1.0, a - 1.0
    c = 1.0
    d = 1.0 - qab * x / (a + 1.0)
    if abs(d) < 1e-300:
        d = 1e-300
    d = 1.0 / d
    h = d
    for m in range(1, 201):
        m2 = 2 * m
        aa = m * (b - m) * x / ((qam + m2) * (a + m2))
        d = 1.0 + aa * d
        if abs(d) < 1e-300:
            d = 1e-300
        c = 1.0 + aa / c
        if abs(c) < 1e-300:
            c = 1e-300
        d = 1.0 / d
        h *= d * c
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2))
        d = 1.0 + aa * d
        if abs(d) < 1e-300:
            d = 1e-300
        c = 1.0 + aa / c
        if abs(c) < 1e-300:
            c = 1e-300
        d = 1.0 / d
        delta = d * c
        h *= delta
        if abs(delta - 1.0) < 3e-14:
            break
    return h


def _betainc(a, b, x):
    """Bêta incomplète régularisée I_x(a, b)."""
    if x <= 0.0:
        return 0.0
    if x >= 1.0:
        return 1.0
    lbeta = math.lgamma(a + b) - math.lgamma(a) - math.lgamma(b)
    front = math.exp(lbeta + a * math.log(x) + b * math.log(1.0 - x))
    if x < (a + 1.0) / (a + b + 2.0):
        return front * _betacf(a, b, x) / a
    return 1.0 - front * _betacf(b, a, 1.0 - x) / b


def t_cdf(t, df):
    if df <= 0:
        return None
    x = df / (df + t * t)
    ib = _betainc(0.5 * df, 0.5, x)
    return 1.0 - 0.5 * ib if t >= 0 else 0.5 * ib


def t_ppf(p, df):
    """Quantile de Student par dichotomie sur t_cdf. None si df ≤ 0."""
    if df is None or df <= 0:
        return None
    if p <= 0.0 or p >= 1.0:
        return None
    if p == 0.5:
        return 0.0
    if p < 0.5:
        v = t_ppf(1.0 - p, df)
        return -v if v is not None else None
    lo, hi = 0.0, 1.0
    for _ in range(100):
        c = t_cdf(hi, df)
        if c is None or c >= p:
            break
        hi *= 2.0
    for _ in range(200):
        mid = 0.5 * (lo + hi)
        c = t_cdf(mid, df)
        if c is None:
            return None
        if c < p:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


# ---------------------------------------------------------------- lecture

def read_text(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            return fh.read()
    except Exception:
        return ""


def scan_log(path):
    """Injection ly- (dernière), lignes framebudget vb=, build-id."""
    s = {"ly": [], "fb": [], "build_id": None}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            if s["build_id"] is None:
                m = RE_BUILD.search(line)
                if m:
                    s["build_id"] = m.group(1).strip()
            mts = RE_TS.match(line)
            if not mts:
                continue
            t = float(mts.group(1))
            ml = RE_LY.search(line)
            if ml:
                s["ly"].append((t, float(ml.group(1)), float(ml.group(2))))
                continue
            mf = RE_FB_VB.search(line)
            if mf:
                s["fb"].append((t, int(mf.group(2))))
    return s


def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → (records, paired, notes).

    records = [(t, gap_ms, draw_ms, draws, nb_vb|None)]. Même logique
    d'appariement que xbox-vb-dist.py / xbox-vb-saving-sim.py.
    """
    notes = []
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        return None, False, ["frames.bin illisible (%s)" % exc]
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        return None, False, ["frames.bin sans en-tête GFRM1 (lu %r)" % data[:8]]
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if len(body) % REC_SIZE:
        notes.append("queue partielle de %d o ignorée" % (len(body) % REC_SIZE))
    if nblocks < 2:
        return [], False, notes + ["frames.bin tronqué (%d bloc(s))" % nblocks]
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired, gvbs = False, []
    ok, cand, seqs = True, [], []
    for i in range(0, nblocks - 1, 2):
        v = GVBS_REC.unpack(blocks[i + 1])
        t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
        if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
            ok = False
            break
        cand.append((nb_vb, vb_seq, t_flip))
        seqs.append(vb_seq)
    if ok and cand and all(seqs[i] <= seqs[i + 1] for i in range(len(seqs) - 1)):
        paired, gvbs = True, cand
    notes.append("frames.bin GFRM1%s" % ("+GVBS1 apparié" if paired else " (sans GVBS1)"))
    g_blocks = blocks[0::2] if paired else blocks
    recs = []
    for idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap = float(row[0]), float(row[1])
        draw, draws = float(row[2]), int(row[13])
        if not (math.isfinite(t) and math.isfinite(gap) and math.isfinite(draw)) \
                or gap < 0:
            continue
        nb_vb = None
        if paired and idx < len(gvbs) and gvbs[idx][2] != -1:
            nb_vb = gvbs[idx][0]
        recs.append((t, gap, draw, draws, nb_vb))
    return recs, paired, notes


def leg_window(injections, window_kind):
    """Fenêtre marche : dernière injection ly- → (lo, hi)|None (span)."""
    if window_kind != "marche" or not injections:
        return None
    t_line, at_s, for_s = injections[-1]
    return (round(t_line + at_s + WALK_GUARD_S, 6),
            round(t_line + at_s + for_s, 6))


def in_window(t, window):
    return window is None or (window[0] <= t <= window[1])


def analyze_leg(legdir, window_kind, source_want):
    """Métriques d'une manche A : vb ≥3/≥4, gap/draw moyens, md5, build-id."""
    label = os.path.basename(os.path.abspath(legdir)) or "manche"
    d = {"label": label, "path": os.path.abspath(legdir), "present": False,
         "md5": None, "build_id": None, "source": None, "exact": False,
         "window": None, "window_note": None, "n": None, "k_ge3": None,
         "k_ge4": None, "pct_ge3": None, "pct_ge4": None,
         "within_sd_ge3": None, "within_sd_ge4": None,
         "mean_gap_ms": None, "mean_draw_ms": None, "mean_draws": None,
         "notes": []}
    if os.path.isfile(legdir) and os.path.basename(legdir) == "frames.bin":
        legdir = os.path.dirname(os.path.abspath(legdir))
        d["path"] = legdir
    if not os.path.isdir(legdir):
        d["notes"].append("manche absente : %s" % legdir)
        return d
    d["present"] = True
    d["label"] = os.path.basename(os.path.abspath(legdir)) or label

    m = RE_MD5.search(read_text(os.path.join(legdir, "share-md5.txt")))
    if m:
        d["md5"] = m.group(0)

    injections, fb_rows = [], []
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if not os.path.isfile(p):
            continue
        s = scan_log(p)
        injections.extend(s["ly"])
        if d["build_id"] is None:
            d["build_id"] = s["build_id"]
        if s["fb"] and not fb_rows:      # un seul fichier log (prioritaire)
            fb_rows = s["fb"]

    window = leg_window(injections, window_kind)
    if window_kind != "all" and window is None:
        d["window_note"] = "fenêtre %s indéterminée (pas de ly-) : span complet" % window_kind
    d["window"] = ({"kind": window_kind, "lo": window[0], "hi": window[1]}
                   if window else {"kind": "span", "lo": None, "hi": None})

    records = None
    fpath = os.path.join(legdir, "frames.bin")
    if os.path.isfile(fpath):
        records, _paired, notes = parse_frames_bin(fpath)
        d["notes"].extend(notes)
    else:
        d["notes"].append("frames.bin absent")
    if records:
        win_recs = [r for r in records if in_window(r[0], window)]
        if win_recs:
            d["mean_gap_ms"] = sum(r[1] for r in win_recs) / len(win_recs)
            d["mean_draw_ms"] = sum(r[2] for r in win_recs) / len(win_recs)
            d["mean_draws"] = sum(r[3] for r in win_recs) / len(win_recs)

    order = ["gvbs", "log", "gap"] if source_want == "auto" else [source_want]
    rows, src, exact = [], None, False
    for cand in order:
        if cand == "gvbs" and records:
            rows = [(r[0], r[4]) for r in records
                    if r[4] is not None and in_window(r[0], window)]
            if rows:
                src, exact = "gvbs", True
                break
        elif cand == "log" and fb_rows:
            rows = [(t, vb) for (t, vb) in fb_rows if in_window(t, window)]
            if rows:
                src, exact = "log", True
                break
        elif cand == "gap" and records:
            rows = [(r[0], int(round(r[1] / VB_MS))) for r in records
                    if in_window(r[0], window)]
            if rows:
                src, exact = "gap", False
                d["notes"].append(
                    "vb ESTIMÉ = round(gap/16,6667 ms) : ~26 % d'images mal "
                    "classées vs tick exact (référence) — jamais exact")
                break
    if src is None:
        d["notes"].append("aucun vb exploitable (ni GVBS1, ni log vb=, ni gap)")
        return d
    d["source"], d["exact"] = src, exact
    n = len(rows)
    k3 = sum(1 for _t, vb in rows if vb >= 3)
    k4 = sum(1 for _t, vb in rows if vb >= 4)
    d["n"], d["k_ge3"], d["k_ge4"] = n, k3, k4
    d["pct_ge3"], d["pct_ge4"] = 100.0 * k3 / n, 100.0 * k4 / n
    if n:
        d["within_sd_ge3"] = 100.0 * math.sqrt((k3 / n) * (1.0 - k3 / n) / n)
        d["within_sd_ge4"] = 100.0 * math.sqrt((k4 / n) * (1.0 - k4 / n) / n)
    return d


# ---------------------------------------------------------------- infer

def mean_sd(vals):
    """(moyenne, écart-type échantillon ddof=1) ; sd None si n < 2."""
    n = len(vals)
    if not n:
        return None, None
    mu = sum(vals) / n
    if n < 2:
        return mu, None
    var = sum((v - mu) ** 2 for v in vals) / (n - 1)
    return mu, math.sqrt(var)


def median(vals):
    if not vals:
        return None
    s = sorted(vals)
    n = len(s)
    return s[n // 2] if n % 2 else 0.5 * (s[n // 2 - 1] + s[n // 2])


def series_stats(vals, clip_lo=None, clip_hi=None):
    """Synthèse d'une série inter-sessions : moy, s, CV, IC95 moy, IP95."""
    vals = [v for v in vals if v is not None]
    n = len(vals)
    out = {"n": n, "values": [rnd(v) for v in vals]}
    if not n:
        out.update({"mean": None, "sd": None, "cv": None, "median": None,
                    "min": None, "max": None, "ci95_mean": [None, None],
                    "pi95": [None, None], "t975": None})
        return out
    mu, sd = mean_sd(vals)
    df = n - 1
    t975 = t_ppf(0.975, df) if sd is not None else None
    ci = pi = [None, None]
    if sd is not None and t975 is not None:
        def _clip(x):
            if clip_lo is not None:
                x = max(clip_lo, x)
            if clip_hi is not None:
                x = min(clip_hi, x)
            return x
        half_ci = t975 * sd / math.sqrt(n)
        ci = [_clip(mu - half_ci), _clip(mu + half_ci)]
        half_pi = t975 * sd * math.sqrt(1.0 + 1.0 / n)
        pi = [_clip(mu - half_pi), _clip(mu + half_pi)]
    out.update({"mean": rnd(mu), "sd": rnd(sd),
                "cv": rnd(sd / mu) if (sd is not None and mu) else None,
                "median": rnd(median(vals)), "min": rnd(min(vals)),
                "max": rnd(max(vals)),
                "ci95_mean": [rnd(ci[0]), rnd(ci[1])],
                "pi95": [rnd(pi[0]), rnd(pi[1])], "t975": rnd(t975)})
    return out


def mde_table(sd, n_cal, target=None):
    """MDE80 non apparié pour m sessions/bras + sessions requises (cible).

    z : σ de calibrage traité comme connu (historique N manches).
    t : df = N−1 (s de calibrage incertain) — conservateur, m=1 dégénéré
    sans calibrage (N ≥ 2 exigé).
    """
    out = {"sd": rnd(sd), "n_cal": n_cal, "df_cal": n_cal - 1, "by_m": {}}
    if sd is None or sd <= 0:
        out["sessions_per_arm_for_target"] = None
        return out
    df = n_cal - 1
    t975 = t_ppf(0.975, df)
    t80 = t_ppf(0.80, df)
    tsum = (t975 + t80) if (t975 is not None and t80 is not None) else None
    for m in MDE_M:
        row = {"m": m, "mde_z": rnd(ZSUM * sd * math.sqrt(2.0 / m))}
        row["mde_t"] = rnd(tsum * sd * math.sqrt(2.0 / m)) if tsum else None
        out["by_m"][str(m)] = row
    if target is not None and target > 0:
        need_z = 2.0 * (ZSUM * sd / target) ** 2
        out["sessions_per_arm_for_target"] = int(math.ceil(need_z))
        out["sessions_per_arm_for_target_t"] = (
            int(math.ceil(2.0 * (tsum * sd / target) ** 2)) if tsum else None)
    return out


def excess_sd(sd, within_vals):
    """Écart-type « effet session » : √(s² − moy(var intra-manche))."""
    w = [v for v in within_vals if v is not None]
    if sd is None or not w:
        return None
    var_w = sum(v * v for v in w) / len(w)
    return rnd(math.sqrt(max(0.0, sd * sd - var_w)))


# ------------------------------------------------------------------- main

def leg_text(d):
    src = d["source"] or NA
    exact = "exact" if d["exact"] else ("estimé" if src != NA else NA)
    win = d["window"] or {}
    win_s = "span" if win.get("lo") is None else "[%.2f..%.2f]" % (win["lo"], win["hi"])
    return ("%-28s n=%s ≥3 vb %s%% (k=%s) ≥4 vb %s%% gap moy=%s ms "
            "draw moy=%s ms md5=%s build=%s source=%s/%s fenêtre=%s %s" % (
                d["label"], d["n"] if d["n"] is not None else NA,
                fmt(d["pct_ge3"]), d["k_ge3"] if d["k_ge3"] is not None else NA,
                fmt(d["pct_ge4"]), fmt(d["mean_gap_ms"]), fmt(d["mean_draw_ms"]),
                (d["md5"][:8] + "…") if d["md5"] else NA,
                d["build_id"] or NA, src, exact, win_s,
                ("[" + d["window_note"] + "]") if d["window_note"] else ""))


def metric_text(name, st, unit, clip=False):
    lo, hi = st["pi95"]
    clo, chi = st["ci95_mean"]
    return ("%-10s N=%d moy=%s%s s=%s CV=%s méd=%s min=%s max=%s "
            "IC95(moy)=[%s ; %s]%s IP95(nouvelle session)=[%s ; %s]%s" % (
                name, st["n"], fmt(st["mean"]), unit, fmt(st["sd"]),
                fmt(st["cv"]), fmt(st["median"]), fmt(st["min"]),
                fmt(st["max"]), fmt(clo), fmt(chi), unit,
                fmt(lo), fmt(hi), unit))


def build_report(legs, window_kind, source_want, target):
    usable = [d for d in legs if d["pct_ge3"] is not None]
    md5s = [d["md5"] for d in legs if d["md5"]]
    md5_homog = bool(md5s) and len(set(md5s)) == 1
    metrics = {}
    specs = (
        ("ge3vb_pct", "pct_ge3", "within_sd_ge3", (0.0, 100.0)),
        ("ge4vb_pct", "pct_ge4", "within_sd_ge4", (0.0, 100.0)),
        ("gap_ms", "mean_gap_ms", None, None),
        ("draw_ms", "mean_draw_ms", None, None),
    )
    for name, key, wkey, clip in specs:
        vals = [d[key] for d in usable if d[key] is not None]
        st = series_stats(vals, clip_lo=clip[0] if clip else None,
                          clip_hi=clip[1] if clip else None)
        sd = st["sd"]
        st["within_sd_mean"] = rnd(mean_sd([d[wkey] for d in usable
                                            if d.get(wkey) is not None])[0]) \
            if wkey else None
        st["excess_sd"] = excess_sd(sd, [d[wkey] for d in usable]) if wkey else None
        tgt = target if name == "ge3vb_pct" else None
        st["mde"] = mde_table(sd, st["n"], target=tgt)
        metrics[name] = st
    return {"legs": legs, "usable_legs": len(usable),
            "params": {"window": window_kind, "source": source_want,
                       "target_pts_ge3": target},
            "md5": {"present": len(md5s), "distinct": sorted(set(md5s)),
                    "homogeneous": md5_homog},
            "metrics": metrics}


def text_report(rep):
    lines = ["xbox-aa-variance — bruit entre sessions, même DLL (A/A)"]
    lines.append("paramètres : fenêtre=%s source=%s cible ≥3 vb=%s pts" % (
        rep["params"]["window"], rep["params"]["source"],
        fmt(rep["params"]["target_pts_ge3"])))
    md5 = rep["md5"]
    if md5["present"]:
        lines.append("md5 : %s (%d/%d manches, %d distinct)" % (
            "homogène " + md5["distinct"][0][:8] + "…" if md5["homogeneous"]
            else "HÉTÉROGÈNE", md5["present"], len(rep["legs"]),
            len(md5["distinct"])))
    else:
        lines.append("md5 : n/a (aucun share-md5.txt relu)")
    for d in rep["legs"]:
        lines.append("  " + leg_text(d))
        for note in d["notes"]:
            lines.append("    note : " + note)
    lines.append("synthèse inter-sessions (N manches exploitables = %d) :"
                 % rep["usable_legs"])
    units = {"ge3vb_pct": " pts", "ge4vb_pct": " pts",
             "gap_ms": " ms", "draw_ms": " ms"}
    for name, st in rep["metrics"].items():
        lines.append("  " + metric_text(name, st, units[name]))
        if st.get("excess_sd") is not None:
            lines.append("    bruit intra-manche moy=%s %s ; effet session "
                         "(excès)=%s %s" % (fmt(st["within_sd_mean"]),
                                            units[name].strip(),
                                            fmt(st["excess_sd"]),
                                            units[name].strip()))
        mde = st["mde"]
        if mde["by_m"]:
            cells = []
            for m in MDE_M:
                r = mde["by_m"][str(m)]
                cells.append("m=%d:%s" % (m, fmt(r["mde_z"])))
            lines.append("    MDE80 z (non apparié, %s) : %s" % (
                units[name].strip(), "  ".join(cells)))
            cells_t = []
            for m in MDE_M:
                r = mde["by_m"][str(m)]
                cells_t.append("m=%d:%s" % (m, fmt(r["mde_t"])))
            lines.append("    MDE80 t (df=%d) : %s" % (
                mde["df_cal"], "  ".join(cells_t)))
        if mde.get("sessions_per_arm_for_target") is not None:
            lines.append("    cible %s pts ≥3 vb : %s sessions/bras (z), "
                         "%s (t) — non apparié" % (
                             fmt(rep["params"]["target_pts_ge3"]),
                             mde["sessions_per_arm_for_target"],
                             mde.get("sessions_per_arm_for_target_t")))
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Variance A/A entre sessions, même DLL (aucun run).")
    ap.add_argument("legs", nargs="+", help="dossiers de manches frames-hist (bras A)")
    ap.add_argument("--window", choices=("marche", "all"), default="marche")
    ap.add_argument("--source", choices=("auto", "gvbs", "log", "gap"),
                    default="auto")
    ap.add_argument("--target", type=float, default=DEFAULT_TARGET_PTS,
                    help="effet cible en pts sur ≥3 vb (défaut 5,8)")
    ap.add_argument("--strict-md5", action="store_true",
                    help="refuser si les md5 déployés diffèrent entre manches")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    legs = [analyze_leg(p, args.window, args.source) for p in args.legs]
    # Libellés lisibles si plusieurs manches partagent le nom « A » :
    # préfixe par le dossier parent (session), ex. fair-session-…/A.
    seen = {}
    for d in legs:
        base = d["label"]
        seen[base] = seen.get(base, 0) + 1
        if seen[base] > 1 or sum(1 for x in legs if x["label"] == base) > 1:
            parent = os.path.basename(os.path.dirname(d["path"]))
            d["label"] = ("%s/%s" % (parent, base)) if parent else base
    rep = build_report(legs, args.window, args.source, args.target)

    if args.strict_md5 and rep["md5"]["present"] and not rep["md5"]["homogeneous"]:
        rep["verdict"] = "indéterminée (md5 hétérogènes, --strict-md5)"
        print(json.dumps(rep, indent=2, ensure_ascii=False) if args.json
              else text_report(rep) + "\nverdict : " + rep["verdict"])
        return 3
    if rep["usable_legs"] < 2:
        rep["verdict"] = ("indéterminée (%d manche(s) exploitable(s), "
                          "variabilité non estimable)" % rep["usable_legs"])
        print(json.dumps(rep, indent=2, ensure_ascii=False) if args.json
              else text_report(rep) + "\nverdict : " + rep["verdict"])
        return 3
    rep["verdict"] = "ok"
    print(json.dumps(rep, indent=2, ensure_ascii=False) if args.json
          else text_report(rep))
    return 0


if __name__ == "__main__":
    sys.exit(main())
