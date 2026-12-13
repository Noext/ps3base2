#!/usr/bin/env python3
"""Régression par image de `gap` (frames.bin GFRM1) : OLS, quantile, seuils.

Usage :
  xbox-perframe-regression.py SESSION [--legs A1 B1 B2] [--json]
  xbox-perframe-regression.py DIR [DIR ...] [--json]

Contexte (DRAWS-MODEL `b2a17c81`) : `gap ≈ 16,0 ms + 24,8 µs·draws`,
R² = 0,09 seulement — le modèle explique mal les images individuelles.
Cet outil cherche, par image, ce qui distingue réellement les images
qui dépassent (`gap ≥ --slow-ms`, défaut 50 ms).

Par jambe (fenêtre marche `ly-` +5,2 → +62,2 s, comme les autres
outils ; repli span observé, signalé) :

  - OLS de `gap` sur les variables disponibles dans frames.bin
    (`draws`, `draw`, `tex`, `uploads`, `upload_kb`), en trois modèles :
    scène seule (draws/tex/uploads/upload_kb), scène + `draw`, et — si
    des lignes `framebudget` sont jointables ≥ 80 % — scène + draw +
    `wait_ms`/`submit_ms`/`top1_ms`. Coefficients, R², σ résiduel.
  - Régression quantile (médiane et 90e) sans dépendance externe
    (IRLS sur perte pinball lissée) sur les mêmes modèles.
  - Seuils binaires pour les images ≥ seuil lent : meilleur seuil par
    variable (F1), meilleures règles AND à 1, 2 et 3 conditions
    (précision/rappel, matrice de confusion TP/FP/FN/TN).
  - Arbre de décision simple (profondeur ≤ 3, impureté de Gini) pour
    les coupures qui séparent le mieux les images lentes.
  - Stabilité par bras (A1/B1/B2 par défaut) : meilleure règle simple
    par bras + évaluation des règles poolées par bras. Même variable
    au sommet dans ≥ 2 bras → signature ; sinon effet de scène.

`resid_ms = gap − draw` (dérivé) est un candidat de règle supplémentaire,
signalé comme tel. Lecture seule, aucun run. Tolérant : absent/corrompu
→ `n/a`, jamais de traceback. Stdlib uniquement.
"""

from __future__ import annotations

import argparse
import bisect
import itertools
import json
import math
import os
import re
import struct
import sys

NA = "n/a"
SEED = 20261213
DEFAULT_LEGS = ("A1", "B1", "B2")
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
REC_SIZE = 80
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t,gap,draw,tex,...,draws@13,skipped@14,uploads@15,upload_kb@16,pipelines,copies
GVBS_REC = struct.Struct("<4q3q2Q2I")
SCENE_VARS = ("draws", "tex", "uploads", "upload_kb")
FB_VARS = ("wait_ms", "submit_ms", "top1_ms")
FB_FLOATS = ("draw_ms", "wait_ms", "submit_ms", "top1_ms", "total_ms")

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FB = re.compile(r"framebudget:\s")
RE_FB_FLOAT = {k: re.compile(r"\b%s=([0-9]+(?:\.[0-9]+)?)" % k) for k in FB_FLOATS}
RE_FB_FLOAT["top1_ms"] = re.compile(r"\btop1(?:_ms)?=([0-9]+(?:\.[0-9]+)?)")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def fmt_pct(v, nd=1):
    return NA if v is None else ("%.*f%%" % (nd, float(v)))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def popcount(x):
    bc = getattr(int, "bit_count", None)
    return x.bit_count() if bc else bin(x).count("1")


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


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → records par image.

    Même logique d'appariement GVBS1 que xbox-drawcost.py. records=None
    si en-tête absent/illisible, liste vide si tronqué.
    """
    notes = []
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        return None, ["frames.bin illisible (%s)" % exc]
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        return None, ["frames.bin sans en-tête GFRM1 (lu %r)" % data[:8]]
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if len(body) % REC_SIZE:
        notes.append("queue partielle de %d o ignorée" % (len(body) % REC_SIZE))
    if nblocks < 2:
        return [], notes + ["frames.bin tronqué (%d enregistrement(s))" % nblocks]
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired = False
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append(vb_seq)
        if ok and cand and all(cand[i] <= cand[i + 1] for i in range(len(cand) - 1)):
            paired = True
    notes.append("frames.bin GFRM1%s" % ("+GVBS1" if paired else ""))
    g_blocks = blocks[0::2] if paired else blocks
    recs, bad = [], 0
    for blk in g_blocks:
        row = GFRM_REC.unpack(blk)
        t = float(row[0])
        gap = float(row[1])
        draw = float(row[2])
        tex = float(row[3])
        draws = int(row[13])
        uploads = int(row[15])
        upload_kb = int(row[16])
        if not (math.isfinite(t) and math.isfinite(gap) and math.isfinite(draw)):
            bad += 1
            continue
        recs.append({"t": t, "gap": gap, "draw": draw, "tex": tex,
                     "draws": float(draws), "uploads": float(uploads),
                     "upload_kb": float(upload_kb)})
    if bad:
        notes.append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return recs, notes


def scan_log(path):
    """Fenêtre ly- + lignes framebudget (t, dict de champs)."""
    s = {"ly": [], "fb": []}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            m = RE_TS.match(line)
            if not m:
                continue
            t = float(m.group(1))
            ml = RE_LY.search(line)
            if ml:
                s["ly"].append((t, float(ml.group(1)), float(ml.group(2))))
                continue
            if RE_FB.search(line):
                vals = {}
                for name in FB_FLOATS:
                    mm = RE_FB_FLOAT[name].search(line)
                    vals[name] = float(mm.group(1)) if mm else None
                if any(v is not None for v in vals.values()):
                    s["fb"].append((t, vals))
    return s


def leg_window(ly_list, span_lo, span_hi):
    if ly_list:
        t_line, at_s, for_s = ly_list[-1]
        return {"lo": round(t_line + at_s + 5.0, 6),
                "hi": round(t_line + at_s + for_s, 6),
                "source": "ly- t=%.3f at=%.2fs for=%.2fs (+5,2..+62,2 s)"
                          % (t_line, at_s, for_s)}
    if span_lo is not None:
        return {"lo": span_lo, "hi": span_hi, "source": "span observé (pas de ly-)"}
    return None


def join_fb(recs, fb_rows, join_tol_ms=100.0):
    """Joint les lignes framebudget (fenêtrées) aux images.

    Retourne (mode, notes) : index si comptes égaux, nearest sinon,
    sparse si trop épars (< 80 % des images) → ignoré, signalé.
    """
    notes = []
    if not fb_rows:
        return "absent", notes
    if len(fb_rows) < 0.8 * max(1, len(recs)):
        return "sparse", ["framebudget trop sparse (%d lignes pour %d images) : ignoré"
                          % (len(fb_rows), len(recs))]
    if len(fb_rows) == len(recs):
        for rec, (_t, vals) in zip(recs, fb_rows):
            for k in FB_VARS:
                rec[k] = vals.get(k)
        return "index", notes
    tol = join_tol_ms / 1000.0
    fb_ts = [t for t, _v in fb_rows]
    joined = 0
    for rec in recs:
        t = rec["t"]
        j = bisect.bisect_left(fb_ts, t)
        best, best_dt = None, None
        for k in (j - 1, j):
            if 0 <= k < len(fb_rows):
                dt = abs(fb_ts[k] - t)
                if best_dt is None or dt < best_dt:
                    best, best_dt = k, dt
        if best is not None and best_dt <= tol:
            vals = fb_rows[best][1]
            for k in FB_VARS:
                rec[k] = vals.get(k)
            joined += 1
    notes.append("framebudget joint au plus proche timestamp (%d/%d images, tol ±%.0f ms)"
                 % (joined, len(recs), join_tol_ms))
    return "nearest", notes


def load_leg(path):
    """Images fenêtrées d'une manche, framebudget joint si possible."""
    label = os.path.basename(os.path.abspath(path)) or "leg"
    d = {"leg": label, "path": os.path.abspath(path),
         "present": os.path.isdir(path), "window": None, "records": [],
         "fb_mode": "absent", "fb_rows_in_window": 0, "notes": [], "issues": []}
    if not d["present"]:
        d["issues"].append("dossier de manche absent")
        return d
    ly_all, fb_all = [], []
    for name in LOG_CANDIDATES:
        p = os.path.join(path, name)
        if os.path.isfile(p):
            s = scan_log(p)
            ly_all.extend(s["ly"])
            fb_all.extend(s["fb"])
    ly_all.sort(key=lambda x: x[0])
    fb_all.sort(key=lambda x: x[0])
    seen, fb_rows = set(), []
    for t, vals in fb_all:
        key = (round(t, 6),) + tuple(vals.get(k) for k in FB_FLOATS)
        if key not in seen:
            seen.add(key)
            fb_rows.append((t, vals))

    recs = []
    fpath = os.path.join(path, "frames.bin")
    notes = []
    if os.path.isfile(fpath):
        parsed, notes = parse_frames_bin(fpath)
        recs = parsed or []
    else:
        notes.append("frames.bin absent")
    d["notes"].extend(notes)

    window = leg_window(ly_all,
                        recs[0]["t"] if recs else (fb_rows[0][0] if fb_rows else None),
                        recs[-1]["t"] if recs else (fb_rows[-1][0] if fb_rows else None))
    d["window"] = window
    if window and "pas de ly-" in window["source"]:
        d["issues"].append("fenêtre = span observé (pas de ly-)")
    if window:
        recs = [r for r in recs if window["lo"] <= r["t"] <= window["hi"]]
        fb_win = [(t, v) for t, v in fb_rows if window["lo"] <= t <= window["hi"]]
    else:
        fb_win = fb_rows
        d["issues"].append("fenêtre indéterminable (ni ly-, ni données)")
    d["fb_rows_in_window"] = len(fb_win)
    mode, jnotes = join_fb(recs, fb_win)
    d["fb_mode"], d["notes"] = mode, d["notes"] + jnotes
    if not recs:
        d["issues"].append("aucune image frames.bin dans la fenêtre")
    for r in recs:
        for k in FB_VARS:
            r.setdefault(k, None)
        r["resid_ms"] = r["gap"] - r["draw"]
    d["records"] = recs
    return d


# --------------------------------------------------------------- algèbre linéaire

def solve_linear(A, b):
    """Gauss-Jordan à pivots partiels. Retourne None si singulier."""
    n = len(b)
    M = [list(A[i]) + [b[i]] for i in range(n)]
    for col in range(n):
        piv = max(range(col, n), key=lambda r: abs(M[r][col]))
        if abs(M[piv][col]) < 1e-12:
            return None
        M[col], M[piv] = M[piv], M[col]
        pv = M[col][col]
        for r in range(n):
            if r != col and M[r][col] != 0.0:
                f = M[r][col] / pv
                for c in range(col, n + 1):
                    M[r][c] -= f * M[col][c]
    return [M[i][n] / M[i][i] for i in range(n)]


def wls(X, y, w=None):
    """Moindres carrés (pondérés) via équations normales. X sans intercept."""
    p = len(X[0]) if X else 0
    A = [[0.0] * p for _ in range(p)]
    b = [0.0] * p
    for i, xi in enumerate(X):
        wi = 1.0 if w is None else w[i]
        for a in range(p):
            b[a] += wi * xi[a] * y[i]
            for c in range(a, p):
                A[a][c] += wi * xi[a] * xi[c]
    for a in range(p):
        for c in range(a):
            A[a][c] = A[c][a]
        A[a][a] += 1e-10
    return solve_linear(A, b)


def design(rows, var_names):
    """Matrice de design complète (intercept + variables), lignes complètes."""
    X, y = [], []
    for r in rows:
        if r.get("gap") is None or any(r.get(v) is None for v in var_names):
            continue
        X.append([1.0] + [float(r[v]) for v in var_names])
        y.append(float(r["gap"]))
    return X, y


def ols_fit(rows, var_names):
    X, y = design(rows, var_names)
    n = len(y)
    if n < len(var_names) + 3:
        return None
    beta = wls(X, y)
    if beta is None:
        return None
    my = sum(y) / n
    sst = sum((v - my) ** 2 for v in y)
    ssr, resid = 0.0, []
    for xi, yi in zip(X, y):
        pred = sum(b * x for b, x in zip(beta, xi))
        resid.append(yi - pred)
        ssr += (yi - pred) ** 2
    df = max(1, n - len(beta))
    return {"vars": list(var_names), "n": n,
            "intercept": rnd(beta[0]),
            "coef": {v: rnd(beta[i + 1], 6) for i, v in enumerate(var_names)},
            "r2": rnd(1.0 - ssr / sst) if sst > 0 else None,
            "sigma_ms": rnd(math.sqrt(ssr / df)),
            "_beta": beta, "_resid": resid}


def pinball_loss(beta, X, y, tau):
    tot = 0.0
    for xi, yi in zip(X, y):
        u = yi - sum(b * x for b, x in zip(beta, xi))
        tot += u * tau if u >= 0 else u * (tau - 1.0)
    return tot


def quantile_fit(rows, var_names, tau, iters=60):
    """Régression quantile par IRLS sur perte pinball lissée (stdlib).

    Poids w_i = |tau − 1(u_i<0)| / max(|u_i|, eps_k), eps recuit ;
    on garde le beta de perte pinball minimale rencontrée.
    """
    X, y = design(rows, var_names)
    n = len(y)
    if n < len(var_names) + 3:
        return None
    fit0 = wls(X, y)
    if fit0 is None:
        return None
    beta = list(fit0)
    best_beta = list(beta)
    best_loss = pinball_loss(beta, X, y, tau)
    sy = sorted(y)
    q25, q75 = quantile(sy, 0.25), quantile(sy, 0.75)
    scale = (q75 - q25) if (q25 is not None and q75 is not None and q75 > q25) else 1.0
    if not scale or scale <= 0:
        scale = 1.0
    # Perte de l'intercept seul (référence pseudo-R²).
    yq = quantile(sy, tau)
    loss0 = pinball_loss([yq] + [0.0] * len(var_names), X, y, tau)
    for k in range(iters):
        eps = max(1e-7, 0.02 * scale * (0.85 ** k))
        w = []
        for xi, yi in zip(X, y):
            u = yi - sum(b * x for b, x in zip(beta, xi))
            ind = 1.0 if u < 0 else 0.0
            w.append(abs(tau - ind) / max(abs(u), eps))
        nb = wls(X, y, w)
        if nb is None:
            break
        # Amortissement : demi-pas si la perte empirique augmente.
        loss_nb = pinball_loss(nb, X, y, tau)
        tries = 0
        while loss_nb > best_loss and tries < 6:
            nb = [(b + o) / 2.0 for b, o in zip(nb, beta)]
            loss_nb = pinball_loss(nb, X, y, tau)
            tries += 1
        beta = nb
        if loss_nb < best_loss:
            best_loss, best_beta = loss_nb, list(nb)
    resid = [yi - sum(b * x for b, x in zip(best_beta, xi)) for xi, yi in zip(X, y)]
    frac_neg = (sum(1 for u in resid if u < 0) / n) if n else None
    return {"vars": list(var_names), "n": n, "tau": tau,
            "intercept": rnd(best_beta[0]),
            "coef": {v: rnd(best_beta[i + 1], 6) for i, v in enumerate(var_names)},
            "pinball": rnd(best_loss / n if n else None),
            "pseudo_r2": rnd(1.0 - best_loss / loss0) if loss0 > 0 else None,
            "frac_resid_neg": rnd(frac_neg),
            "_beta": best_beta}


# --------------------------------------------------------------- règles seuils

def confusion(rows, conds, slow_ms):
    """conds : liste (var, sens, seuil). Matrice de confusion vs gap>=slow."""
    tp = fp = fn = tn = 0
    for r in rows:
        pos = r["gap"] >= slow_ms
        pred = True
        for var, sens, thr in conds:
            v = r.get(var)
            if v is None:
                pred = False
                break
            if sens == ">=":
                if not (float(v) >= thr):
                    pred = False
                    break
            else:
                if not (float(v) <= thr):
                    pred = False
                    break
        if pred and pos:
            tp += 1
        elif pred:
            fp += 1
        elif pos:
            fn += 1
        else:
            tn += 1
    prec = tp / (tp + fp) if (tp + fp) else None
    rec = tp / (tp + fn) if (tp + fn) else None
    f1 = (2 * prec * rec / (prec + rec)) if (prec is not None and rec is not None
                                             and (prec + rec) > 0) else None
    return {"tp": tp, "fp": fp, "fn": fn, "tn": tn,
            "precision": rnd(prec), "recall": rnd(rec), "f1": rnd(f1),
            "conds": [(v, s, rnd(t, 6)) for v, s, t in conds]}


def cond_str(conds):
    if not conds:
        return "—"
    return " ET ".join("%s %s %s" % (v, s, fmt(t, 2) if isinstance(t, float) else t)
                       for v, s, t in conds)


def best_univariate(rows, var_names, slow_ms, n_cand=60):
    """Meilleur seuil (F1) par variable, sens >= et <= testés."""
    out = []
    for var in var_names:
        vals = sorted(float(r[var]) for r in rows if r.get(var) is not None)
        if len(vals) < 10 or vals[0] == vals[-1]:
            continue
        cands = set()
        for i in range(n_cand):
            q = (i + 1) / (n_cand + 1)
            cands.add(quantile(vals, q))
        for thr in sorted(cands):
            if thr is None:
                continue
            for sens in (">=", "<="):
                c = confusion(rows, [(var, sens, thr)], slow_ms)
                out.append({**c, "var": var, "sens": sens, "thr": rnd(thr, 6),
                            "top_var": var})
    out.sort(key=lambda c: (-(c["f1"] or -1), c["fp"] + c["fn"]))
    return out


def candidate_conds(rows, var_names, slow_ms):
    """Conditions atomiques candidates : F1 ≥ 0,10 ou rappel ≥ 0,30."""
    best = best_univariate(rows, var_names, slow_ms)
    by_var = {}
    for c in best:
        if c["var"] not in by_var:
            by_var[c["var"]] = c
    cands = []
    for var in var_names:
        c = by_var.get(var)
        if c and ((c["f1"] or 0) >= 0.10 or (c["recall"] or 0) >= 0.30):
            # Une condition toujours vraie (seuil au plancher) ne sépare
            # rien : elle ne peut pas figurer dans une règle utile.
            if c["sens"] == ">=" and c["thr"] <= 0:
                continue
            if c["sens"] == "<=" and c["thr"] >= max(
                    float(r[var]) for r in rows if r.get(var) is not None
                    or [0]):
                continue
            cands.append((var, c["sens"], c["thr"]))
    return cands, best


def best_rules(rows, var_names, slow_ms):
    """Meilleures règles AND à 1, 2 et 3 conditions (F1 décroissant)."""
    cands, uni = candidate_conds(rows, var_names, slow_ms)
    res = {"univariate_top": uni[:8], "n_candidates": len(cands),
           "conds_candidates": [cond_str([c]) for c in cands],
           "best1": None, "best2": None, "best3": None,
           "trees2": [], "trees3": []}
    if not cands:
        return res
    for size, key in ((1, "best1"), (2, "best2"), (3, "best3")):
        scored = []
        for combo in itertools.combinations(cands, size):
            # Une même variable ne peut pas porter deux conditions.
            if len({c[0] for c in combo}) < size:
                continue
            conf = confusion(rows, list(combo), slow_ms)
            scored.append(conf)
        if not scored:
            continue
        scored.sort(key=lambda c: (-(c["f1"] or -1), c["fp"] + c["fn"]))
        res["best%d" % size] = scored[0]
        res["trees%d" % size] = scored[:3]
    return res


def eval_rule_on(rows, conds, slow_ms):
    if not conds or not rows:
        return None
    c = confusion(rows, [(v, s, t) for v, s, t in conds], slow_ms)
    return c


# --------------------------------------------------------------- arbre de décision

def gini_impurity(pos, n):
    if n <= 0:
        return 0.0
    p = pos / n
    return 2.0 * p * (1.0 - p)


def tree_search(rows, var_names, slow_ms, max_depth=3, min_leaf=20,
                n_cand=40):
    """Arbre binaire (impureté de Gini) sur y = gap>=slow_ms.

    Coupures candidates : quantiles 2,5..97,5 % par variable. Arrêt si
    feuille pure, n < 2*min_leaf, profondeur max, ou gain nul.
    """
    data = []
    for r in rows:
        vals = {}
        ok = True
        for v in var_names:
            if r.get(v) is None:
                ok = False
                break
            vals[v] = float(r[v])
        if ok:
            data.append((vals, 1 if r["gap"] >= slow_ms else 0))
    if len(data) < 2 * min_leaf or not any(y for _x, y in data):
        return None

    cand = {}
    for v in var_names:
        vals = sorted(x[v] for x, _y in data)
        s = set()
        for i in range(n_cand):
            q = 0.025 + 0.95 * i / max(1, n_cand - 1)
            t = quantile(vals, q)
            if t is not None:
                s.add(t)
        cand[v] = sorted(s)

    def build(idx, depth, path):
        n = len(idx)
        pos = sum(data[i][1] for i in idx)
        node = {"depth": depth, "n": n, "pos": pos,
                "rate": rnd(pos / n if n else None, 4), "path": path}
        if depth >= max_depth or n < 2 * min_leaf or pos == 0 or pos == n:
            node["leaf"] = True
            return node
        base = gini_impurity(pos, n)
        best = None
        for v in var_names:
            for thr in cand[v]:
                ln = lp = rn = rp = 0
                for i in idx:
                    if data[i][0][v] >= thr:
                        rn += 1
                        rp += data[i][1]
                    else:
                        ln += 1
                        lp += data[i][1]
                if ln < min_leaf or rn < min_leaf:
                    continue
                score = (ln * gini_impurity(lp, ln) + rn * gini_impurity(rp, rn)) / n
                if best is None or score < best[0]:
                    best = (score, v, thr, ln, lp, rn, rp)
        if best is None or base - best[0] < 1e-9:
            node["leaf"] = True
            return node
        _score, v, thr, ln, lp, rn, rp = best
        left = [i for i in idx if data[i][0][v] < thr]
        right = [i for i in idx if data[i][0][v] >= thr]
        node.update({"leaf": False, "var": v, "thr": rnd(thr, 6),
                     "gain_gini": rnd(base - _score, 6),
                     "left": build(left, depth + 1, path + ["%s < %s" % (v, fmt(thr, 2))]),
                     "right": build(right, depth + 1, path + ["%s ≥ %s" % (v, fmt(thr, 2))])})
        return node

    return build(list(range(len(data))), 0, [])


def tree_leaves(node, out=None):
    if out is None:
        out = []
    if node is None:
        return out
    if node.get("leaf"):
        out.append(node)
        return out
    tree_leaves(node.get("left"), out)
    tree_leaves(node.get("right"), out)
    return out


def tree_root_var(node):
    return node.get("var") if node else None


def tree_rule_from_leaves(node):
    """Feuille la plus « lente » (taux le plus élevé) → conditions du chemin."""
    leaves = tree_leaves(node)
    if not leaves:
        return None
    best = max(leaves, key=lambda lf: (lf.get("rate") or 0, lf.get("pos") or 0))
    conds = []
    for step in (best.get("path") or []):
        # "var < thr" / "var ≥ thr" — réinterprétation en (var, sens, thr).
        m = re.match(r"^(\w+) (<|≥) (.+)$", step)
        if not m:
            continue
        var, op, thr_s = m.group(1), m.group(2), m.group(3)
        try:
            thr = float(thr_s.replace(",", "."))
        except ValueError:
            continue
        conds.append((var, ">=" if op == "≥" else "<=", thr))
    # Même variable répétée sur le chemin : ne garder que la borne la plus
    # contraignante (>= max, <= min) pour une règle lisible.
    best_ge, best_le, order = {}, {}, []
    for var, sens, thr in conds:
        if var not in best_ge and var not in best_le:
            order.append(var)
        if sens == ">=":
            best_ge[var] = max(thr, best_ge.get(var, thr))
        else:
            best_le[var] = min(thr, best_le.get(var, thr))
    conds2 = []
    for var in order:
        if var in best_ge:
            conds2.append((var, ">=", best_ge[var]))
        if var in best_le:
            conds2.append((var, "<=", best_le[var]))
    return {"conds": conds2, "leaf_rate": best.get("rate"),
            "leaf_n": best.get("n"), "leaf_pos": best.get("pos")}


# --------------------------------------------------------------- analyse

def available_vars(rows, want):
    """Variables présentes (non None) sur ≥ 80 % des lignes."""
    if not rows:
        return []
    out = []
    for v in want:
        ok = sum(1 for r in rows if r.get(v) is not None)
        if ok >= 0.8 * len(rows) and ok >= 10:
            out.append(v)
    return out


def strip_private(d):
    return {k: v for k, v in (d or {}).items() if not k.startswith("_")}


def analyze_rows(rows, slow_ms, label, fb_mode):
    """OLS + quantile + seuils + arbre sur un ensemble d'images."""
    res = {"label": label, "n": len(rows),
           "n_slow": sum(1 for r in rows if r["gap"] >= slow_ms),
           "fb_mode": fb_mode,
           "models": {}, "quantile": {}, "rules": None, "tree": None,
           "tree_leaf_rule": None, "var_names": [], "have_fb": False}
    if len(rows) < 30:
        res["issues"] = ["trop peu d'images (%d)" % len(rows)]
        return res
    res["issues"] = []
    scene = available_vars(rows, SCENE_VARS)
    fb = available_vars(rows, FB_VARS) if fb_mode in ("index", "nearest") else []
    res["have_fb"] = bool(fb)
    res["fb_vars"] = fb
    var_names = scene + ["draw"] + fb
    res["var_names"] = var_names
    res["models"]["scene"] = strip_private(ols_fit(rows, scene)) if scene else None
    res["models"]["scene_draw"] = strip_private(ols_fit(rows, scene + ["draw"]))
    if fb:
        res["models"]["full"] = strip_private(
            ols_fit(rows, scene + ["draw"] + fb))
    for tau, key in ((0.5, "median"), (0.9, "p90")):
        res["quantile"][key] = strip_private(
            quantile_fit(rows, scene + ["draw"], tau)) if scene else None
        if fb:
            res["quantile"][key + "_full"] = strip_private(
                quantile_fit(rows, scene + ["draw"] + fb, tau))
    # Règles/arbre sur les variables de scène + `draw` seules : `resid_ms`
    # (gap−draw) prédirait `gap` par construction — il reste un diagnostic
    # univarié séparé, jamais un candidat de règle.
    rule_vars = list(var_names)
    res["rules"] = best_rules(rows, rule_vars, slow_ms)
    # Diagnostic univarié resid_ms (meilleur seuil F1), à part.
    _ru = best_univariate(rows, ["resid_ms"], slow_ms)
    res["resid_diag"] = _ru[0] if _ru else None
    res["tree"] = tree_search(rows, rule_vars, slow_ms)
    tr = tree_rule_from_leaves(res["tree"])
    if tr and tr["conds"]:
        tr["confusion"] = confusion(rows, tr["conds"], slow_ms)
        tr["rule_str"] = cond_str([(v, s, t) for v, s, t in tr["conds"]])
    res["tree_leaf_rule"] = tr
    # Univarié draws seul (comparaison au modèle DRAWS-MODEL).
    if "draws" in scene:
        res["models"]["draws_only"] = strip_private(ols_fit(rows, ["draws"]))
        res["models"]["draw_only"] = strip_private(ols_fit(rows, ["draw"]))
    return res


def model_str(m):
    if not m:
        return NA
    coef = " ".join("%s=%s" % (v, fmt(c, 4)) for v, c in m.get("coef", {}).items())
    return "n=%s a=%s %s R²=%s σ=%s ms" % (
        m.get("n"), fmt(m.get("intercept")), coef,
        fmt(m.get("r2")), fmt(m.get("sigma_ms")))


def quantile_str(q):
    if not q:
        return NA
    coef = " ".join("%s=%s" % (v, fmt(c, 4)) for v, c in q.get("coef", {}).items())
    return "a=%s %s pseudoR²=%s pinball=%s (frac résid<0 %s, attendu %.2f)" % (
        fmt(q.get("intercept")), coef, fmt(q.get("pseudo_r2")),
        fmt(q.get("pinball")), fmt(q.get("frac_resid_neg")), q.get("tau") or 0)


def conf_str(c):
    if not c:
        return NA
    return ("TP %s FP %s FN %s TN %s | préc %s rapp %s F1 %s"
            % (c.get("tp"), c.get("fp"), c.get("fn"), c.get("tn"),
               fmt_pct((c.get("precision") or 0) * 100 if c.get("precision") is not None else None),
               fmt_pct((c.get("recall") or 0) * 100 if c.get("recall") is not None else None),
               fmt(c.get("f1"))))


def rule_str_from(c):
    if not c:
        return NA
    return "%s | %s" % (cond_str(c.get("conds") or []), conf_str(c))


def tree_lines(node, indent="  "):
    if node is None:
        return ["  arbre : n/a"]
    out = []
    leaves = tree_leaves(node)

    def rec(nd, ind):
        if nd.get("leaf"):
            out.append("%sfeuille n=%s pos=%s taux=%s (chemin : %s)"
                       % (ind, nd.get("n"), nd.get("pos"), fmt(nd.get("rate")),
                          " ∧ ".join(nd.get("path") or []) or "racine"))
            return
        out.append("%s%s ≥ %s (n=%s pos=%s taux=%s gain Gini=%s)"
                   % (ind, nd.get("var"), fmt(nd.get("thr")), nd.get("n"),
                      nd.get("pos"), fmt(nd.get("rate")),
                      fmt(nd.get("gain_gini"))))
        rec(nd["left"], ind + "  <  ")
        rec(nd["right"], ind + "  ≥  ")

    rec(node, indent)
    return out


def build(session_dirs, slow_ms):
    legs = []
    for path in session_dirs:
        legs.append(load_leg(path))
    pooled = []
    for leg in legs:
        pooled.extend(leg["records"])
    pooled_fb = "mixed"
    if legs and all(l["fb_mode"] == legs[0]["fb_mode"] for l in legs):
        pooled_fb = legs[0]["fb_mode"] if legs else "absent"
    elif any(l["fb_mode"] in ("index", "nearest") for l in legs):
        pooled_fb = "mixed"
    else:
        pooled_fb = "absent"
    per_leg = {l["leg"]: analyze_rows(l["records"], slow_ms, l["leg"],
                                      l["fb_mode"]) for l in legs}
    pool = analyze_rows(pooled, slow_ms, "POOLÉ", pooled_fb)
    # Stabilité : meilleure règle simple poolée évaluée par bras,
    # et meilleure règle simple par bras.
    stability = {"per_leg_best1": {}, "pooled_rules_by_leg": {},
                 "root_vars": {}, "signature": None, "n_legs": len(legs)}
    pooled_best = (pool.get("rules") or {}).get("best1")
    for leg in legs:
        lab = leg["leg"]
        rows = leg["records"]
        a = per_leg[lab]
        b1 = (a.get("rules") or {}).get("best1")
        stability["per_leg_best1"][lab] = b1
        stability["root_vars"][lab] = tree_root_var(a.get("tree"))
        if pooled_best and rows:
            stability["pooled_rules_by_leg"][lab] = {
                "best1": eval_rule_on(rows, pooled_best.get("conds"), slow_ms),
                "best2": eval_rule_on(rows, (pool.get("rules") or {}).get("best2", {}).get("conds")
                                      if (pool.get("rules") or {}).get("best2") else None,
                                      slow_ms),
                "best3": eval_rule_on(rows, (pool.get("rules") or {}).get("best3", {}).get("conds")
                                      if (pool.get("rules") or {}).get("best3") else None,
                                      slow_ms),
            }
    root_vars = [v for v in stability["root_vars"].values() if v]
    if root_vars:
        counts = {}
        for v in root_vars:
            counts[v] = counts.get(v, 0) + 1
        top_var, top_n = max(counts.items(), key=lambda kv: kv[1])
        stability["signature"] = top_var if top_n >= 2 else None
        stability["root_counts"] = counts
    else:
        stability["root_counts"] = {}
    # Meilleure règle simple globale (< 3 conditions) : F1 max parmi
    # best1/best2 poolées (+ feuille d'arbre poolée si présente).
    candidates = []
    rules = pool.get("rules") or {}
    for key in ("best1", "best2", "best3"):
        if rules.get(key):
            candidates.append(rules[key])
    if pool.get("tree_leaf_rule") and pool["tree_leaf_rule"].get("confusion"):
        candidates.append(pool["tree_leaf_rule"]["confusion"])
    best_simple = None
    if candidates:
        best_simple = max(candidates,
                          key=lambda c: (c.get("f1") or -1,
                                         -(c.get("fp") or 0) - (c.get("fn") or 0)))
    issues = []
    for leg in legs:
        if leg["issues"]:
            issues.append("%s : %s" % (leg["leg"], "; ".join(leg["issues"])))
    if pool.get("issues"):
        issues.extend(pool["issues"])
    return {"legs": legs, "per_leg": per_leg, "pool": pool,
            "stability": stability, "best_simple": best_simple,
            "slow_ms": slow_ms, "issues": issues}


def render_text(res):
    slow = res["slow_ms"]
    out = []
    out.append("régression par image de gap — lente = gap ≥ %s ms" % fmt(slow, 0))
    out.append("variables : draws, draw, tex, uploads, upload_kb "
               "(+ wait_ms/submit_ms/top1_ms si framebudget joint ; "
               "resid_ms = gap−draw : diagnostic seul, jamais candidat de règle)")
    for leg in res["legs"]:
        w = leg["window"]
        wtxt = ("fenêtre [%s..%s] %s" % (fmt(w["lo"], 2), fmt(w["hi"], 2), w["source"])
                if w else "fenêtre n/a")
        out.append("%s %s | images fenêtrées %d | framebudget=%s (%d lignes)"
                   % (leg["leg"], wtxt, len(leg["records"]),
                      leg["fb_mode"], leg["fb_rows_in_window"]))
        if leg["notes"]:
            out.append("  notes : " + "; ".join(leg["notes"]))
    for lab in [l["leg"] for l in res["legs"]] + ["POOLÉ"]:
        a = res["pool"] if lab == "POOLÉ" else res["per_leg"][lab]
        out.append("")
        out.append("== %s : n=%s images, lentes ≥%s ms : %s (%s) =="
                   % (lab, a.get("n"), fmt(slow, 0), a.get("n_slow"),
                      fmt_pct(100.0 * a["n_slow"] / a["n"]) if a.get("n") else NA))
        out.append("modèles OLS de gap (intercept a, coefficients par unité) :")
        for mk in ("draws_only", "draw_only", "scene", "scene_draw", "full"):
            if a["models"].get(mk):
                out.append("  %-12s %s" % (mk, model_str(a["models"][mk])))
        if not a.get("have_fb"):
            out.append("  (framebudget absent/sparse : wait_ms/submit_ms/top1_ms "
                       "non jointables — modèle scène+draw seul)")
        out.append("régression quantile (IRLS pinball) :")
        for qk, lbl in (("median", "médiane"), ("p90", "90e")):
            if a["quantile"].get(qk):
                out.append("  %-10s %s" % (lbl, quantile_str(a["quantile"][qk])))
            if a["quantile"].get(qk + "_full"):
                out.append("  %-10s (complet) %s" % (lbl, quantile_str(a["quantile"][qk + "_full"])))
        rules = a.get("rules") or {}
        out.append("meilleurs seuils univariés (top F1) :")
        for c in (rules.get("univariate_top") or [])[:5]:
            out.append("  %s | %s" % (cond_str(c.get("conds") or []), conf_str(c)))
        rd = a.get("resid_diag")
        if rd:
            out.append("diagnostic resid_ms (gap−draw, tautologique — "
                       "hors règles) : %s" % rule_str_from(rd))
        out.append("règles AND (F1) :")
        for key, lbl in (("best1", "1 condition "), ("best2", "2 conditions"),
                         ("best3", "3 conditions")):
            out.append("  %-14s %s" % (lbl, rule_str_from(rules.get(key))))
        out.append("arbre de décision (Gini, profondeur ≤ 3) :")
        out.extend(tree_lines(a.get("tree")))
        tr = a.get("tree_leaf_rule")
        if tr and tr.get("conds"):
            out.append("  feuille la plus lente : %s | %s"
                       % (cond_str(tr["conds"]), conf_str(tr.get("confusion"))))
    st = res["stability"]
    out.append("")
    out.append("stabilité par bras (racine d'arbre et meilleure règle simple) :")
    for lab in [l["leg"] for l in res["legs"]]:
        b1 = st["per_leg_best1"].get(lab)
        out.append("  %s : racine=%s ; meilleure règle simple : %s"
                   % (lab, st["root_vars"].get(lab) or NA, rule_str_from(b1)))
        pr = st["pooled_rules_by_leg"].get(lab) or {}
        for rk in ("best1", "best2", "best3"):
            if pr.get(rk):
                out.append("    règle poolée %s sur %s : %s"
                           % (rk, lab, conf_str(pr[rk])))
    out.append("racines par bras : %s" % (
        ", ".join("%s=%s" % (k, v or NA) for k, v in st["root_vars"].items()) or NA))
    if st.get("signature"):
        out.append("signature stable : racine « %s » dans ≥ 2 bras" % st["signature"])
    else:
        out.append("signature : aucune racine commune ≥ 2 bras — "
                   "pas de coupure signature, effet de scène possible")
    bs = res.get("best_simple")
    out.append("")
    out.append("meilleure règle simple poolée (< 3 conditions) : %s"
               % rule_str_from(bs))
    sig = st.get("signature")
    if bs and sig and (bs.get("conds") or [("",)])[0][0] == sig:
        out.append("implication : la coupure signature « %s » domine ; "
                   "levier à construire sur cette variable." % sig)
    elif bs:
        out.append("implication : la règle poolée ne coïncide pas avec une "
                   "racine stable — levier prioritaire sur la variable de "
                   "la règle poolée, à confirmer bras par bras.")
    else:
        out.append("implication : aucune règle simple exploitable — "
                   "ne pas construire de levier sur seuils.")
    if res["issues"]:
        out.append("problèmes : " + "; ".join(res["issues"]))
    return "\n".join(out)


def strip_leg(leg):
    return {k: v for k, v in leg.items() if k != "records"}


def strip_analysis(a):
    if not a:
        return None
    out = dict(a)
    out["tree_leaf_rule"] = strip_private(out.get("tree_leaf_rule") or {})
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Régression par image de gap (frames.bin GFRM1) : OLS, "
                    "quantile (médiane/90e), seuils et arbre de décision "
                    "pour les images ≥ --slow-ms.")
    ap.add_argument("dirs", nargs="*", metavar="DIR",
                    help="dossiers de manche (A1 B1 B2 …) ou parent unique "
                         "avec --legs")
    ap.add_argument("--legs", nargs="+", metavar="NOM", default=None,
                    help="manches d'un dossier de session (défaut A1 B1 B2 "
                         "si un seul DIR)")
    ap.add_argument("--slow-ms", type=float, default=50.0,
                    help="seuil « lente » sur gap (défaut 50)")
    ap.add_argument("--join-tol-ms", type=float, default=100.0,
                    help="tolérance de jointure framebudget nearest (défaut 100 ms)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    args = ap.parse_args(argv)
    if args.legs:
        if len(args.dirs) != 1:
            ap.error("--legs requiert exactement un dossier de session")
        session_dirs = [os.path.join(args.dirs[0], n) for n in args.legs]
    elif len(args.dirs) == 1 and os.path.isdir(os.path.join(args.dirs[0], DEFAULT_LEGS[0])):
        session_dirs = [os.path.join(args.dirs[0], n) for n in DEFAULT_LEGS
                        if os.path.isdir(os.path.join(args.dirs[0], n))]
        if not session_dirs:
            session_dirs = [os.path.join(args.dirs[0], n) for n in DEFAULT_LEGS]
    elif args.dirs:
        session_dirs = list(args.dirs)
    else:
        ap.error("il faut un dossier de session ou des dossiers de manche")
    try:
        res = build(session_dirs, args.slow_ms)
    except Exception as exc:  # tolérant : n/a, jamais de traceback
        if args.json:
            print(json.dumps({"slow_ms": args.slow_ms, "error": str(exc),
                              "pool": None, "per_leg": {}, "stability": {},
                              "best_simple": None}, indent=2, ensure_ascii=False))
        else:
            print("régression par image : n/a (%s)" % exc)
        return 0
    if args.json:
        payload = {"slow_ms": res["slow_ms"],
                   "legs": {l["leg"]: strip_leg(l) for l in res["legs"]},
                   "per_leg": {k: strip_analysis(v) for k, v in res["per_leg"].items()},
                   "pool": strip_analysis(res["pool"]),
                   "stability": res["stability"],
                   "best_simple": res["best_simple"],
                   "issues": res["issues"],
                   "text": render_text(res)}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0
    print(render_text(res))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : n/a, jamais de traceback
        print("régression par image : n/a (%s)" % exc)
        sys.exit(0)
