#!/usr/bin/env python3
"""Vérifie mirror-lite : compteurs `mirrorlite:` + preuve pixel (aucun run).

Usage :
  xbox-mirror-verify.py MANCHE_A MANCHE_B [--pixels] [--json]
                        [--bootstrap N] [--block L] [--seed S]
                        [--cap-a DIR] [--cap-b DIR] [--cap-tool PATH]
  xbox-mirror-verify.py SESSION [--pixels] [--json] ...   (A1/A2 vs B1/B2 poolés)

MANCHE : répertoire de manche (log `ps3base.log`/`ps3base-session.log`/
`nav.log`, le premier contenant des lignes `mirrorlite:`), fichier log,
ou racine de session (sous-dossiers A1/A2 ou B1/B2 poolés par bras).

Compteurs (émis tous les 5000 draws, cumulatifs, cf. wgpu_backend.cpp
`ml_emit_window`) : `mirrorlite: us_per_draw p50=… avg=… candidates=…
hash_hits=… hash_miss=… hash_hit_pct=… memo_hits=… draws=…`.
Par manche et par fenêtre de 5000 draws, moyenne µs/draw incrémentale
reconstituée depuis `avg` cumulatif (Δ(avg×draws)/Δdraws ; première
fenêtre = `avg` lui-même). Δ µs/draw = moy(B) − moy(A) sur ces fenêtres,
IC95 bootstrap par blocs circulaires (défaut L=3, N=2000, graine fixe) ;
Δ p50 (moyenne des p50) et Δ avg cumulatif final sont aussi rapportés.
Seuil de gain documenté : 2 % (même convention que xbox-drawcost.py).

Verdict levier :
  actif    — IC95 Δ < 0 (borne haute), Δ ≤ −2 %, hits B (hash_hits) > 0
  partiel  — gain significatif < 2 %, ou Δ<0 non significatif avec hits>0,
             ou gain significatif sans hit compté, ou IC n/a et Δ<0 hits>0
  inactif  — sinon (Δ≥0, ou pas de gain significatif sans mécanisme compté)
  n/a      — compteurs absents sur un bras (levier non instrumenté) :
             Δ et IC = n/a, jamais d'estimation, preuve impossible.

Mode --pixels : délègue à `xbox-capture-diff.py` (--json --check, par
paire de fichiers) les captures t0/t20 (repli t30/t60, ou readback si
fichiers directs) des deux bras. Seuils appliqués par cet outil
(documentés dans CAPTURE-DIFF) : identique si RMSE==0 ; acceptable si
PSNR ≥ 35 dB et RMSE ≤ 8 sans critère divergent ; divergent si magenta
≥ 0,5 %, noir ≥ 90 %, PSNR < 25 dB, RMSE > 20 ou > 10 % de pixels
différents (écart canal > 8) sur une paire. Exigence : identique ou
acceptable ; divergent = rejet. Outil introuvable ou capture absente
=> pixels n/a (jamais estimé).

Codes retour : 0 levier actif (pixels ok si demandés) ; 1 rejet (pixels
divergent) ; 2 n/a (compteurs absents, ou pixels demandés non prouvés) ;
3 levier inactif/partiel. Stdlib uniquement. Lecture seule, aucun run.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import random
import re
import subprocess
import sys
import tempfile

NA = "n/a"
LOG_CANDIDATES = ("ps3base.log", "ps3base-session.log", "nav.log")
LEG_NAMES = ("A1", "A2", "B1", "B2", "A", "B")
CAP_LABELS = ("t0", "t20", "readback", "t30", "t60")
CAP_EXTS = (".png", ".jpg", ".jpeg", ".PNG", ".JPG", ".JPEG")
SEED = 20261213
DEFAULT_BLOCK = 3          # fenêtres de 5000 draws, corrélation courte
DEFAULT_BOOTSTRAP = 2000
GAIN_MIN_PCT = 2.0         # gain minimal (%) pour « actif », cf. drawcost

RE_ML_LINE = re.compile(r"mirrorlite:\s*(.*)$")
RE_FIELD = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)=(\d+)")
ML_FIELDS = ("p50", "avg", "candidates", "hash_hits", "hash_miss",
             "hash_hit_pct", "memo_hits", "draws")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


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


# ------------------------------------------------------------ parsing log

def parse_log(path):
    """Lignes `mirrorlite:` → enregistrements {p50, avg, draws, …} (ou [])."""
    recs = []
    if not path or not os.path.isfile(path):
        return recs
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return recs
    with fh:
        for line in fh:
            m = RE_ML_LINE.search(line)
            if not m:
                continue
            fields = {}
            for name, val in RE_FIELD.findall(m.group(1)):
                if name in ML_FIELDS:
                    try:
                        fields[name] = int(val)
                    except ValueError:
                        pass
            if fields.get("avg") is None or fields.get("draws") is None:
                continue  # ligne inexploitable pour µs/draw : ignorée, pas estimée
            rec = {k: fields.get(k) for k in ML_FIELDS}
            recs.append(rec)
    return recs


def leg_windows(recs):
    """Fenêtres incrémentales (Δdraws) depuis les cumulatifs d'une manche."""
    windows = []
    prev = None
    for rec in recs:
        if prev is None:
            if rec["avg"] is not None:
                windows.append({"incr_avg": float(rec["avg"]),
                                "ddraws": rec["draws"], "p50": rec["p50"]})
        elif rec["draws"] > prev["draws"]:
            dd = rec["draws"] - prev["draws"]
            incr = (rec["avg"] * rec["draws"] - prev["avg"] * prev["draws"]) / dd
            windows.append({"incr_avg": float(incr), "ddraws": dd,
                            "p50": rec["p50"]})
        # draws égal/décroissant (doublon ou redémarrage) : pas de fenêtre
        prev = rec
    return windows


def pick_log(leg_dir):
    """Premier log candidat contenant des `mirrorlite:` ; sinon 1er existant."""
    existing = []
    for name in LOG_CANDIDATES:
        p = os.path.join(leg_dir, name)
        if os.path.isfile(p):
            existing.append(p)
    if not existing:
        try:
            logs = sorted(os.path.join(leg_dir, f)
                          for f in os.listdir(leg_dir) if f.endswith(".log"))
        except Exception:
            logs = []
        existing = logs
    first_existing = existing[0] if existing else None
    for p in existing:
        if parse_log(p):
            return p
    if first_existing:
        return first_existing
    # aucun candidat : chercher un *.log porteur de compteurs
    try:
        for f in sorted(os.listdir(leg_dir)):
            if f.endswith(".log"):
                p = os.path.join(leg_dir, f)
                if parse_log(p):
                    return p
    except Exception:
        pass
    return None


def letter_legs(root, letter):
    out = []
    for name in (letter + "1", letter + "2", letter):
        p = os.path.join(root, name)
        if os.path.isdir(p):
            out.append((name, p))
    return out


def resolve_arm(path, letter=None):
    """Chemin → {label, legs:[{label, log, recs, windows}], kind}."""
    if os.path.isfile(path):
        recs = parse_log(path)
        return {"label": os.path.basename(path), "kind": "file",
                "path": path,
                "legs": [{"label": os.path.basename(path), "log": path,
                          "recs": recs, "windows": leg_windows(recs)}]}
    if os.path.isdir(path):
        legs = letter_legs(path, letter) if letter else \
            [(n, os.path.join(path, n)) for n in LEG_NAMES
             if os.path.isdir(os.path.join(path, n))]
        if not legs:
            legs = [(os.path.basename(os.path.normpath(path)) or "manche", path)]
        out = []
        for name, d in legs:
            log = pick_log(d)
            recs = parse_log(log) if log else []
            out.append({"label": name, "log": log, "recs": recs,
                        "windows": leg_windows(recs)})
        return {"label": os.path.basename(os.path.normpath(path)) or path,
                "kind": "dir", "path": path, "legs": out}
    return {"label": str(path), "kind": "absent", "path": path, "legs": []}


# ------------------------------------------------------------ statistiques

def _block_prefix(vals, block):
    n = len(vals)
    ext = vals + vals[:block - 1] if block > 1 else vals
    pref = [0.0]
    for v in ext:
        pref.append(pref[-1] + v)
    return pref


def _resample_mean(vals, pref, block, rng):
    n = len(vals)
    total, remaining = 0.0, n
    while remaining > 0:
        ln = block if remaining >= block else remaining
        s = rng.randrange(n)
        total += pref[s + ln] - pref[s]
        remaining -= ln
    return total / n


def bootstrap_delta_ci(a_vals, b_vals, n_iter, seed, block=DEFAULT_BLOCK):
    """IC95 (2,5/97,5) de Δ=moy(B)−moy(A), blocs circulaires indépendants."""
    if len(a_vals) < 2 or len(b_vals) < 2 or n_iter < 20:
        return None
    ba = max(1, min(block, len(a_vals)))
    bb = max(1, min(block, len(b_vals)))
    pa, pb = _block_prefix(a_vals, ba), _block_prefix(b_vals, bb)
    rng = random.Random(seed)
    diffs = sorted(
        _resample_mean(b_vals, pb, bb, rng) - _resample_mean(a_vals, pa, ba, rng)
        for _ in range(n_iter))
    return [round(quantile(diffs, 0.025), 4), round(quantile(diffs, 0.975), 4)]


def mean(vals):
    return sum(vals) / len(vals) if vals else None


def arm_summary(arm):
    recs_all = [r for leg in arm["legs"] for r in leg["recs"]]
    windows = [w for leg in arm["legs"] for w in leg["windows"]]
    incr = [w["incr_avg"] for w in windows]
    p50s = [float(r["p50"]) for r in recs_all if r["p50"] is not None]
    # totaux cumulatifs : dernier enregistrement de chaque manche, sommé
    totals = {}
    for field in ("candidates", "hash_hits", "hash_miss", "memo_hits"):
        vals = []
        for leg in arm["legs"]:
            if leg["recs"] and leg["recs"][-1][field] is not None:
                vals.append(leg["recs"][-1][field])
        totals[field] = sum(vals) if vals else None
    draws_total = 0
    us_total = 0
    for leg in arm["legs"]:
        if leg["recs"]:
            last = leg["recs"][-1]
            draws_total += last["draws"]
            us_total += last["avg"] * last["draws"]
    avg_cumul = (us_total / draws_total) if draws_total else None
    hit_pct = None
    if totals["hash_hits"] is not None and totals["hash_miss"] is not None \
            and (totals["hash_hits"] + totals["hash_miss"]) > 0:
        hit_pct = 100.0 * totals["hash_hits"] / \
            (totals["hash_hits"] + totals["hash_miss"])
    logs = [leg["log"] for leg in arm["legs"] if leg["log"]]
    return {
        "label": arm["label"],
        "legs": [leg["label"] for leg in arm["legs"]],
        "logs": logs,
        "n_leg": len(arm["legs"]),
        "n_windows_emises": len(recs_all),
        "n_fenetres": len(windows),
        "draws": draws_total if recs_all else None,
        "us_per_draw_cumulatif": avg_cumul,
        "us_per_draw_fenetre_moy": mean(incr),
        "us_per_draw_fenetre": incr,
        "p50_moy": mean(p50s),
        "p50": p50s,
        "candidates": totals["candidates"],
        "hash_hits": totals["hash_hits"],
        "hash_miss": totals["hash_miss"],
        "memo_hits": totals["memo_hits"],
        "hash_hit_pct": hit_pct,
    }


def lever_verdict(delta, delta_pct, ci, hits_b, gain_min_pct):
    """actif / partiel / inactif (compteurs présents des deux côtés)."""
    if delta is None or delta_pct is None:
        return "inactif"
    significant_gain = ci is not None and ci[1] < 0
    hits = hits_b is not None and hits_b > 0
    if significant_gain and delta_pct <= -gain_min_pct and hits:
        return "actif"
    if significant_gain and hits:
        return "partiel"          # gain réel mais < seuil 2 %
    if delta < 0 and hits:
        return "partiel"          # tendance + mécanisme compté, IC inclut 0/n/a
    if significant_gain:
        return "partiel"          # gain significatif sans hit compté : attribution partielle
    return "inactif"


# ------------------------------------------------------------ pixels

def find_capture_file(path, label):
    if os.path.isfile(path):
        return path
    if os.path.isdir(path):
        for ext in CAP_EXTS:
            cand = os.path.join(path, label + ext)
            if os.path.isfile(cand):
                return cand
    return None


def find_cap_tool(explicit):
    cands = []
    if explicit:
        cands.append(explicit)
    env = os.environ.get("XBOX_CAPTURE_DIFF")
    if env:
        cands.append(env)
    here = os.path.dirname(os.path.abspath(__file__))
    cands += [
        os.path.join(here, "xbox-capture-diff.py"),
        "/root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py",
        os.path.join(here, "..", "ps3base2", "scripts", "xbox-capture-diff.py"),
        os.path.join(here, "..", "..", "ps3base2", "scripts",
                     "xbox-capture-diff.py"),
        os.path.join(here, "..", "xbox-proof", "scripts",
                     "xbox-capture-diff.py"),
    ]
    for p in cands:
        p = os.path.normpath(p)
        if os.path.isfile(p):
            return p
    return None


def run_capture_diff(tool, file_a, file_b):
    """Une paire via xbox-capture-diff.py --json --check → dict ou None."""
    fd, jpath = tempfile.mkstemp(prefix="mirror-verify-", suffix=".json")
    os.close(fd)
    try:
        try:
            proc = subprocess.run(
                [sys.executable, tool, "--a", file_a, "--b", file_b,
                 "--json", jpath, "--check"],
                capture_output=True, timeout=300)
        except Exception:
            return None
        if not os.path.isfile(jpath):
            return None
        try:
            with open(jpath, encoding="utf-8") as fh:
                data = json.load(fh)
        except Exception:
            return None
        pair = data.get("pairs", [{}])[0] if data.get("pairs") else {}
        return {
            "verdict": data.get("overall") or pair.get("verdict") or NA,
            "psnr": pair.get("psnr"), "rmse": pair.get("rmse"),
            "mae": pair.get("mae"), "diff_pct": pair.get("diff_pct"),
            "rc": proc.returncode,
        }
    finally:
        try:
            os.unlink(jpath)
        except OSError:
            pass


def cap_side_pairs(side_a, side_b):
    """[(nom, cheminA, cheminB)] à comparer ; chemins = dossiers ou fichiers."""
    pairs = []
    def is_root(p, letter):
        return os.path.isdir(p) and bool(letter_legs(p, letter))
    if is_root(side_a, "A") and is_root(side_b, "B"):
        la = dict(letter_legs(side_a, "A"))
        lb = dict(letter_legs(side_b, "B"))
        for suffix in ("1", "2", ""):
            ka, kb = "A" + suffix, "B" + suffix
            if ka in la and kb in lb:
                pairs.append((ka + "/" + kb, la[ka], lb[kb]))
        return pairs
    pairs.append(("", side_a, side_b))
    return pairs


def pixels_assessment(cap_a, cap_b, cap_tool):
    """Compare les paires de captures ; verdict identique/acceptable/divergent/n/a."""
    tool = find_cap_tool(cap_tool)
    result = {"tool": tool, "pairs": [], "overall": NA,
              "seuils": ("identique si RMSE==0 ; acceptable si PSNR>=35 dB "
                         "et RMSE<=8 sans critère divergent ; divergent si "
                         "magenta>=0,5% ou noir>=90% ou PSNR<25 dB ou "
                         "RMSE>20 ou >10% pixels différents (canal>8) "
                         "[seuils xbox-capture-diff.py]")}
    if tool is None:
        result["note"] = "xbox-capture-diff.py introuvable : pixels n/a"
        return result
    verdicts = []
    for pair_name, pa, pb in cap_side_pairs(cap_a, cap_b):
        if os.path.isfile(pa) and os.path.isfile(pb):
            label = "fichier"
            stem = os.path.splitext(os.path.basename(pa))[0]
            if stem in CAP_LABELS:
                label = stem
            r = run_capture_diff(tool, pa, pb)
            entry = {"paire": pair_name or label, "label": label,
                     "fichier_a": pa, "fichier_b": pb}
            if r is None:
                entry["verdict"] = NA
            else:
                entry.update(r)
            result["pairs"].append(entry)
            verdicts.append(entry["verdict"])
            continue
        for label in CAP_LABELS:
            fa = find_capture_file(pa, label)
            fb = find_capture_file(pb, label)
            if fa is None or fb is None:
                continue
            r = run_capture_diff(tool, fa, fb)
            entry = {"paire": (pair_name + "/" + label).strip("/"),
                     "label": label, "fichier_a": fa, "fichier_b": fb}
            if r is None:
                entry["verdict"] = NA
            else:
                entry.update(r)
            result["pairs"].append(entry)
            verdicts.append(entry["verdict"])
    if not result["pairs"]:
        result["note"] = "aucune paire t0/t20/readback/t30/t60 commune : pixels n/a"
        return result
    if any(v == "divergent" for v in verdicts):
        result["overall"] = "divergent"
    elif any(v == NA or v == "incomplet" for v in verdicts):
        result["overall"] = NA
    elif all(v == "identique" for v in verdicts):
        result["overall"] = "identique"
    else:
        result["overall"] = "acceptable"
    return result


# ------------------------------------------------------------ sortie

def render_text(rep):
    out = []
    for key, title in (("a", "bras A"), ("b", "bras B")):
        s = rep[key]
        out.append("%s : %s (manches %s)" % (title, s["label"],
                                             ",".join(s["legs"]) or NA))
        out.append("  log           : %s" % (", ".join(s["logs"]) or NA))
        out.append("  mirrorlite    : %d ligne(s), %d fenêtre(s), draws=%s"
                   % (s["n_windows_emises"], s["n_fenetres"],
                      s["draws"] if s["draws"] is not None else NA))
        out.append("  µs/draw cum.  : %s" % fmt(s["us_per_draw_cumulatif"]))
        out.append("  µs/draw fen.  : moy %s (n=%d)"
                   % (fmt(s["us_per_draw_fenetre_moy"]), s["n_fenetres"]))
        out.append("  p50           : moy %s (n=%d)"
                   % (fmt(s["p50_moy"]), len(s["p50"])))
        out.append("  candidates    : %s" % (s["candidates"]
                                              if s["candidates"] is not None else NA))
        out.append("  hash_hits     : %s (miss %s, hit %s%%, memo %s)"
                   % (s["hash_hits"] if s["hash_hits"] is not None else NA,
                      s["hash_miss"] if s["hash_miss"] is not None else NA,
                      fmt(s["hash_hit_pct"], 1),
                      s["memo_hits"] if s["memo_hits"] is not None else NA))
    d = rep["delta"]
    out.append("")
    out.append("Δ µs/draw (B−A, fenêtres) : %s (IC95 %s)"
               % (fmt_signed(d["us_per_draw"]),
                  "[%s ; %s]" % (fmt(d["ic95"][0]), fmt(d["ic95"][1]))
                  if d["ic95"] else NA))
    out.append("Δ µs/draw relatif         : %s" % (
        ("%+.2f %%" % d["us_per_draw_pct"]) if d["us_per_draw_pct"] is not None else NA))
    out.append("Δ µs/draw cumulatif       : %s" % fmt_signed(d["cumulatif"]))
    out.append("Δ p50 moyen               : %s" % fmt_signed(d["p50"]))
    out.append("hit%% B−A (hash)           : %s pts" % (
        fmt_signed(d["hash_hit_pct_pts"], 1)))
    out.append("verdict levier            : %s" % rep["verdict_levier"])
    if rep["pixels"] is not None:
        px = rep["pixels"]
        out.append("pixels                    : %s" % px["overall"])
        for p in px["pairs"]:
            out.append("  %s : %s (PSNR %s dB, RMSE %s, %s%% pix. diff.)"
                       % (p["paire"], p["verdict"],
                          p.get("psnr") if p.get("psnr") is not None else NA,
                          fmt(p.get("rmse")), fmt(p.get("diff_pct"))))
        if px.get("note"):
            out.append("  note          : %s" % px["note"])
    out.append("verdict global            : %s" % rep["verdict_global"])
    for note in rep["notes"]:
        out.append("note          : %s" % note)
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Prouve mirror-lite : Δ µs/draw (IC95) entre bras sur les "
                    "compteurs mirrorlite: + preuve pixel optionnelle.")
    ap.add_argument("arms", nargs="+",
                    help="MANCHE_A MANCHE_B, ou SESSION unique (A1/A2 vs B1/B2)")
    ap.add_argument("--pixels", action="store_true",
                    help="compare aussi les captures via xbox-capture-diff.py")
    ap.add_argument("--cap-a", help="captures bras A (dossier ou fichier)")
    ap.add_argument("--cap-b", help="captures bras B (dossier ou fichier)")
    ap.add_argument("--cap-tool", help="chemin de xbox-capture-diff.py")
    ap.add_argument("--bootstrap", type=int, default=DEFAULT_BOOTSTRAP,
                    help="itérations bootstrap (défaut %d)" % DEFAULT_BOOTSTRAP)
    ap.add_argument("--block", type=int, default=DEFAULT_BLOCK,
                    help="longueur de bloc bootstrap (défaut %d)" % DEFAULT_BLOCK)
    ap.add_argument("--seed", type=int, default=SEED,
                    help="graine bootstrap (défaut %d)" % SEED)
    ap.add_argument("--gain-min-pct", type=float, default=GAIN_MIN_PCT,
                    help="gain minimal %%%% pour « actif » (défaut %.1f)"
                    % GAIN_MIN_PCT)
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    notes = []
    if len(args.arms) > 2:
        print("usage: 1 SESSION ou MANCHE_A MANCHE_B", file=sys.stderr)
        return 2
    if len(args.arms) == 1:
        root = args.arms[0]
        if not letter_legs(root, "A") or not letter_legs(root, "B"):
            notes.append("SESSION sans sous-dossiers A*/B* : compteurs n/a")
            arm_a = resolve_arm(root, "A")
            arm_b = resolve_arm(root, "B")
        else:
            arm_a = resolve_arm(root, "A")
            arm_b = resolve_arm(root, "B")
        cap_a_default, cap_b_default = root, root
    else:
        arm_a = resolve_arm(args.arms[0])
        arm_b = resolve_arm(args.arms[1])
        cap_a_default, cap_b_default = args.arms[0], args.arms[1]

    summ_a, summ_b = arm_summary(arm_a), arm_summary(arm_b)
    counters_ok = summ_a["n_windows_emises"] > 0 and summ_b["n_windows_emises"] > 0 \
        and summ_a["n_fenetres"] > 0 and summ_b["n_fenetres"] > 0

    delta = {"us_per_draw": None, "us_per_draw_pct": None, "ic95": None,
             "cumulatif": None, "p50": None, "hash_hit_pct_pts": None}
    verdict = NA
    if counters_ok:
        ma = summ_a["us_per_draw_fenetre_moy"]
        mb = summ_b["us_per_draw_fenetre_moy"]
        delta["us_per_draw"] = (mb - ma) if (ma is not None and mb is not None) else None
        delta["us_per_draw_pct"] = (
            100.0 * delta["us_per_draw"] / ma
            if delta["us_per_draw"] is not None and ma else None)
        delta["ic95"] = bootstrap_delta_ci(
            summ_a["us_per_draw_fenetre"], summ_b["us_per_draw_fenetre"],
            args.bootstrap, args.seed, max(1, args.block))
        if summ_a["us_per_draw_cumulatif"] is not None \
                and summ_b["us_per_draw_cumulatif"] is not None:
            delta["cumulatif"] = summ_b["us_per_draw_cumulatif"] \
                - summ_a["us_per_draw_cumulatif"]
        if summ_a["p50_moy"] is not None and summ_b["p50_moy"] is not None:
            delta["p50"] = summ_b["p50_moy"] - summ_a["p50_moy"]
        if summ_a["hash_hit_pct"] is not None and summ_b["hash_hit_pct"] is not None:
            delta["hash_hit_pct_pts"] = summ_b["hash_hit_pct"] - summ_a["hash_hit_pct"]
        verdict = lever_verdict(delta["us_per_draw"], delta["us_per_draw_pct"],
                                delta["ic95"], summ_b["hash_hits"],
                                args.gain_min_pct)
        if delta["ic95"] is None:
            notes.append("IC95 n/a (fenêtres <2 par bras) : Δ ponctuel seulement")
    else:
        missing = []
        if summ_a["n_windows_emises"] == 0:
            missing.append("A")
        if summ_b["n_windows_emises"] == 0:
            missing.append("B")
        notes.append("compteurs mirrorlite: absents (%s) — levier non "
                     "instrumenté : Δ/IC n/a, aucune estimation" % "/".join(missing))

    pixels = None
    if args.pixels:
        cap_a = args.cap_a or cap_a_default
        cap_b = args.cap_b or cap_b_default
        pixels = pixels_assessment(cap_a, cap_b, args.cap_tool)

    if pixels is not None and pixels["overall"] == "divergent":
        verdict_global = "rejet (pixels divergent)"
        code = 1
    elif not counters_ok:
        verdict_global = NA
        code = 2
    elif pixels is not None and pixels["overall"] == NA:
        verdict_global = NA
        code = 2
    elif verdict == "actif":
        verdict_global = "actif"
        code = 0
    else:
        verdict_global = verdict
        code = 3

    rep = {
        "a": {k: v for k, v in summ_a.items() if k != "us_per_draw_fenetre"
              and k != "p50"},
        "b": {k: v for k, v in summ_b.items() if k != "us_per_draw_fenetre"
              and k != "p50"},
        "a_fenetres_us": [rnd(v) for v in summ_a["us_per_draw_fenetre"]],
        "b_fenetres_us": [rnd(v) for v in summ_b["us_per_draw_fenetre"]],
        "a_p50": summ_a["p50"], "b_p50": summ_b["p50"],
        "delta": {"us_per_draw": rnd(delta["us_per_draw"]),
                  "us_per_draw_pct": rnd(delta["us_per_draw_pct"]),
                  "ic95": delta["ic95"],
                  "cumulatif": rnd(delta["cumulatif"]),
                  "p50": rnd(delta["p50"]),
                  "hash_hit_pct_pts": rnd(delta["hash_hit_pct_pts"])},
        "gain_min_pct": args.gain_min_pct,
        "bootstrap": args.bootstrap, "block": args.block, "seed": args.seed,
        "verdict_levier": verdict,
        "pixels": pixels,
        "verdict_global": verdict_global,
        "notes": notes,
    }
    # séries complètes pour le rendu texte (hors JSON principal ci-dessus)
    if args.json:
        out = {k: v for k, v in rep.items() if not k.startswith("_")}
        out["a"]["us_per_draw_fenetre"] = [rnd(v) for v in summ_a["us_per_draw_fenetre"]]
        out["b"]["us_per_draw_fenetre"] = [rnd(v) for v in summ_b["us_per_draw_fenetre"]]
        out["a"]["p50"] = summ_a["p50"]
        out["b"]["p50"] = summ_b["p50"]
        for s in (out["a"], out["b"]):
            s["us_per_draw_cumulatif"] = rnd(s["us_per_draw_cumulatif"])
            s["us_per_draw_fenetre_moy"] = rnd(s["us_per_draw_fenetre_moy"])
            s["p50_moy"] = rnd(s["p50_moy"])
            s["hash_hit_pct"] = rnd(s["hash_hit_pct"])
        print(json.dumps(out, ensure_ascii=False, indent=2))
    else:
        text_rep = dict(rep)
        text_rep["a"] = dict(rep["a"])
        text_rep["b"] = dict(rep["b"])
        text_rep["a"]["us_per_draw_fenetre"] = summ_a["us_per_draw_fenetre"]
        text_rep["b"]["us_per_draw_fenetre"] = summ_b["us_per_draw_fenetre"]
        text_rep["a"]["p50"] = summ_a["p50"]
        text_rep["b"]["p50"] = summ_b["p50"]
        print(render_text(text_rep))
    return code


if __name__ == "__main__":
    sys.exit(main())
