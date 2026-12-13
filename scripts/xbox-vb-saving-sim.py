#!/usr/bin/env python3
"""Gain ms/image nécessaire pour ≥3 vb ≈ 0 — simulation sur `gap` (aucun run).

Usage :
  xbox-vb-saving-sim.py MANCHE [MANCHE2 ...] [--window marche|all] [--json]
                        [--markdown]

MANCHE = dossier de manche (frames.bin + ps3base.log) ou chemin frames.bin
direct. Fenêtre marche `ly-` +5,2→+62,2 s (dernière injection du log, garde
+5,0 s comme xbox-vb-dist.py) ; `--window all` = span observé. Sans ly- :
span complet, signalé.

Modèle **estimé** (jamais exact, comme la source `gap` de xbox-vb-dist.py) :
  vb'(k) = round((gap − gain(k)) / 16,6667 ms), plancher à 0.
Deux variantes de gain, même k nominal en ms/image :
  - `uniforme`       : gain(k) = k pour chaque image ;
  - `proportionnel`  : gain(k) = k · draws_image / draws_moyenne_fenêtre
                       (moyenne du gain = k ; draws=0 ⇒ gain 0).
Le gain est supposé soustrait au `gap` 1:1 (aucune ré-quantification sur la
grille de flip modélisée). Grille k = 0…12 ms par pas de 0,5 : fractions
≥3 vb et ≥4 vb.

Seuils k (recherche dichotomique, fractions monotones décroissantes en k) :
  (a) ≥3 vb ≤ 5 %  ·  (b) ≥3 vb ≤ 0,5 % (« ≈ 0 », ≤ ~7 images sur ~1 300) ·
  ≥3 vb = 0 strict · (c) ≥4 vb = 0 strict. Les seuils stricts sont pilotés
par la queue des gaps (spikes), pas par la masse : ils sont rapportés comme
tels, jamais masqués.

Écart connu vs tick exact (xbox-vb-dist.py) : `round(gap/16,67)` classe
≈26 % d'images autrement que le tick GVBS1/log et sous-estime fortement
≥4 vb (référence tick : ≥3 56,0 %, ≥4 26,8 %). Cette simulation répond à
« que vaut k ms retranchés au gap ? », pas à une prédiction du tick.

Tolérant : manche absente/corrompue → `n/a` par manche, jamais de traceback.
Exit : 0 = au moins une manche simulée, 1 = usage/IO.
Stdlib uniquement. Lecture seule, aucun run.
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
VB_MS = 1000.0 / 60.0             # période vblank (60 Hz)
REC_SIZE = 80
K_MAX = 12.0                      # grille 0…12 ms
K_STEP = 0.5
K_CAP = 10000.0                   # plafond de recherche des seuils stricts
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ..., draws@13 (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")
RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → records {t, gap, draw, draws}.

    Même logique d'appariement GVBS1 que xbox-vb-dist.py/xbox-drawcost.py :
    si les blocs impairs forment un GVBS1 cohérent, seuls les blocs pairs
    (GFRM1) sont lus — sinon chaque bloc est un GFRM1. None si illisible.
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
    notes.append("frames.bin GFRM1%s" % ("+GVBS1 apparié" if paired else " (sans GVBS1)"))
    g_blocks = blocks[0::2] if paired else blocks
    recs, bad = [], 0
    for blk in g_blocks:
        row = GFRM_REC.unpack(blk)
        t, gap, draw, draws = (float(row[0]), float(row[1]), float(row[2]),
                               int(row[13]))
        if not (math.isfinite(t) and math.isfinite(gap) and math.isfinite(draw)) \
                or gap < 0:
            bad += 1
            continue
        recs.append({"t": t, "gap": gap, "draw_ms": draw, "draws": draws})
    if bad:
        notes.append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return recs, notes


def scan_ly(legdir):
    """Dernière injection ly- des logs de la manche : (t_ligne, at, for)|None."""
    lys = []
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if not os.path.isfile(p):
            continue
        try:
            fh = open(p, encoding="utf-8", errors="replace")
        except Exception:
            continue
        with fh:
            for line in fh:
                m_ts = RE_TS.match(line)
                if not m_ts:
                    continue
                ml = RE_LY.search(line)
                if ml:
                    lys.append((float(m_ts.group(1)), float(ml.group(1)),
                                float(ml.group(2))))
    return lys[-1] if lys else None


def analyze_leg(path, window_kind):
    """Records fenêtrés d'une manche + métadonnées (n, fenêtre, moyennes)."""
    label = os.path.basename(os.path.abspath(path)) or "manche"
    d = {"label": label, "path": os.path.abspath(path), "present": False,
         "window": None, "records": [], "notes": [], "issues": [],
         "mean_draws": None, "mean_draw_ms": None, "mean_gap_ms": None,
         "max_gap_ms": None}
    legdir = path
    if os.path.isfile(path) and os.path.basename(path) == "frames.bin":
        legdir = os.path.dirname(os.path.abspath(path))
    if not os.path.isdir(legdir):
        d["issues"].append("manche absente : %s" % path)
        return d
    d["present"] = True
    d["label"] = os.path.basename(os.path.abspath(legdir)) or label

    lo = hi = None
    if window_kind == "marche":
        ly = scan_ly(legdir)
        if ly:
            t_line, at_s, for_s = ly
            lo = round(t_line + at_s + 5.0, 6)
            hi = round(t_line + at_s + for_s, 6)
            d["window"] = {"kind": "marche", "lo": lo, "hi": hi,
                           "source": "ly- t=%.3f at=%.2fs for=%.2fs (+5,0..)"
                                     % (t_line, at_s, for_s)}
        else:
            d["notes"].append("fenêtre marche indéterminée (pas de ly-) : "
                              "span complet")

    fpath = os.path.join(legdir, "frames.bin")
    if not os.path.isfile(fpath):
        d["issues"].append("frames.bin absent")
        return d
    recs, notes = parse_frames_bin(fpath)
    d["notes"].extend(notes)
    if recs is None:
        d["issues"].append("frames.bin inexploitable")
        return d
    if not recs:
        d["issues"].append("frames.bin tronqué/vide")
        return d
    if lo is not None:
        recs = [r for r in recs if lo <= r["t"] <= hi]
    if not recs:
        d["issues"].append("aucune image dans la fenêtre")
        return d
    d["records"] = recs
    d["mean_draws"] = sum(r["draws"] for r in recs) / len(recs)
    d["mean_draw_ms"] = sum(r["draw_ms"] for r in recs) / len(recs)
    d["mean_gap_ms"] = sum(r["gap"] for r in recs) / len(recs)
    d["max_gap_ms"] = max(r["gap"] for r in recs)
    return d


# --------------------------------------------------------------- simulation

def vb_of(gap_ms):
    """vb estimé : round(gap/16,6667) — même convention que xbox-vb-dist.py."""
    return int(round(gap_ms / VB_MS))


def counts_at(records, k_ms, mode, mean_draws):
    """(n, k_≥3vb, k_≥4vb) après gain k_ms selon `mode`."""
    n = ge3 = ge4 = 0
    for r in records:
        if mode == "proportionnel" and mean_draws:
            gain = k_ms * r["draws"] / mean_draws
        else:
            gain = k_ms
        g = r["gap"] - gain
        if g < 0:
            g = 0.0
        vb = vb_of(g)
        n += 1
        if vb >= 3:
            ge3 += 1
        if vb >= 4:
            ge4 += 1
    return n, ge3, ge4


def frac_row(records, k_ms, mode, mean_draws):
    n, ge3, ge4 = counts_at(records, k_ms, mode, mean_draws)
    return {"k_ms": rnd(k_ms, 1), "n": n,
            "ge3_k": ge3, "ge3_pct": rnd(100.0 * ge3 / n, 2) if n else None,
            "ge4_k": ge4, "ge4_pct": rnd(100.0 * ge4 / n, 2) if n else None}


def seuil_k(records, mode, mean_draws, pred, cap=K_CAP):
    """Plus petit k ∈ [0, cap] vérifiant pred(k) (monotone) ; None si >cap."""
    if not records:
        return None
    if pred(records, 0.0, mode, mean_draws):
        return 0.0
    if not pred(records, cap, mode, mean_draws):
        return None
    lo, hi = 0.0, cap
    for _ in range(60):
        mid = 0.5 * (lo + hi)
        if pred(records, mid, mode, mean_draws):
            hi = mid
        else:
            lo = mid
    return hi


def _ge3_le(records, k_ms, mode, mean_draws, frac):
    n, ge3, _g4 = counts_at(records, k_ms, mode, mean_draws)
    return n > 0 and (ge3 / n) <= frac


def _count_zero(records, k_ms, mode, mean_draws, which):
    _n, ge3, ge4 = counts_at(records, k_ms, mode, mean_draws)
    return (ge3 if which == 3 else ge4) == 0


SEUIL_DEFS = (
    ("ge3_le5pct", "≥3 vb ≤ 5 %"),
    ("ge3_le05pct", "≥3 vb ≤ 0,5 % (≈0)"),
    ("ge3_zero", "≥3 vb = 0 (strict)"),
    ("ge4_zero", "≥4 vb = 0 (strict)"),
)


def thresholds(records, mode, mean_draws):
    preds = {
        "ge3_le5pct": lambda r, k, m, d: _ge3_le(r, k, m, d, 0.05),
        "ge3_le05pct": lambda r, k, m, d: _ge3_le(r, k, m, d, 0.005),
        "ge3_zero": lambda r, k, m, d: _count_zero(r, k, m, d, 3),
        "ge4_zero": lambda r, k, m, d: _count_zero(r, k, m, d, 4),
    }
    out = {}
    for key, _lbl in SEUIL_DEFS:
        out[key] = rnd(seuil_k(records, mode, mean_draws, preds[key]))
    return out


def simulate_leg(d):
    """Grille 0…12 ms + seuils (uniforme et proportionnel) d'une manche."""
    recs, md = d["records"], d["mean_draws"]
    ks = [round(i * K_STEP, 6) for i in range(int(round(K_MAX / K_STEP)) + 1)]
    return {
        "label": d["label"], "path": d["path"], "present": d["present"],
        "window": d["window"], "notes": d["notes"], "issues": d["issues"],
        "n": len(recs),
        "mean_gap_ms": rnd(d["mean_gap_ms"]), "mean_draw_ms": rnd(d["mean_draw_ms"]),
        "mean_draws": rnd(d["mean_draws"], 1), "max_gap_ms": rnd(d["max_gap_ms"]),
        "baseline": {m: frac_row(recs, 0.0, m, md)
                     for m in ("uniforme", "proportionnel")},
        "grid": {m: [frac_row(recs, k, m, md) for k in ks]
                 for m in ("uniforme", "proportionnel")},
        "seuils": {m: thresholds(recs, m, md)
                   for m in ("uniforme", "proportionnel")},
    }


# --------------------------------------------------------------------- rendu

def _pct(fr, key_pct, key_k):
    if fr is None or fr.get(key_pct) is None:
        return NA
    return "%.1f%% (%d/%d)" % (fr[key_pct], fr[key_k], fr["n"])


def leg_text(s):
    lines = []
    w = s["window"]
    wtxt = ("fenêtre marche [%s..%s] (%s)" % (fmt(w["lo"]), fmt(w["hi"]),
                                              w["source"]) if w
            else "span complet")
    lines.append("%s [%s, gap estimé round(gap/16,667)] n=%d gap moy=%s ms "
                 "draw moy=%s ms draws moy=%s max gap=%s ms"
                 % (s["label"], wtxt, s["n"], fmt(s["mean_gap_ms"]),
                    fmt(s["mean_draw_ms"]), fmt(s["mean_draws"], 1),
                    fmt(s["max_gap_ms"], 1)))
    for mode in ("uniforme", "proportionnel"):
        b = s["baseline"][mode]
        lines.append("  %s k=0 : ≥3 vb %s | ≥4 vb %s"
                     % (mode, _pct(b, "ge3_pct", "ge3_k"),
                        _pct(b, "ge4_pct", "ge4_k")))
        th = s["seuils"][mode]
        lines.append("  %s seuils : ≥3≤5%% k=%s ms | ≥3≤0,5%% k=%s ms | "
                     "≥3=0 k=%s ms | ≥4=0 k=%s ms"
                     % (mode, fmt(th["ge3_le5pct"]), fmt(th["ge3_le05pct"]),
                        fmt(th["ge3_zero"]), fmt(th["ge4_zero"])))
    lines.append("  grille k=0…12 ms (≥3 vb % / ≥4 vb %) :")
    for mode in ("uniforme", "proportionnel"):
        g3 = " ".join("%s/%.1f" % (fmt(r["k_ms"], 1), r["ge3_pct"] or 0.0)
                      for r in s["grid"][mode])
        g4 = " ".join("%s/%.1f" % (fmt(r["k_ms"], 1), r["ge4_pct"] or 0.0)
                      for r in s["grid"][mode])
        lines.append("    %s ≥3 : %s" % (mode, g3))
        lines.append("    %s ≥4 : %s" % (mode, g4))
    for note in s["notes"]:
        lines.append("  note : " + note)
    for iss in s["issues"]:
        lines.append("  problème : " + iss)
    return lines


def markdown_table(sims):
    lines = ["| manche (n) | modèle | k ≥3≤5% | k ≥3≤0,5% (≈0) | k ≥3=0 | k ≥4=0 |",
             "|---|---|---|---|---|---|"]
    for s in sims:
        if not s["n"]:
            continue
        for mode in ("uniforme", "proportionnel"):
            th = s["seuils"][mode]
            def cell(v):
                return NA if v is None else ("%.2f" % v)
            lines.append("| %s (%d) | %s | %s | %s | %s | %s |"
                         % (s["label"], s["n"], mode, cell(th["ge3_le5pct"]),
                            cell(th["ge3_le05pct"]), cell(th["ge3_zero"]),
                            cell(th["ge4_zero"])))
    return "\n".join(lines)


# ---------------------------------------------------------------------- main

def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Gain k ms/image requis pour ≥3 vb ≤5 % / ≈0 et ≥4 vb=0 "
                    "sur frames.bin (modèle gap estimé, uniforme et "
                    "proportionnel aux draws).")
    ap.add_argument("legs", nargs="+", metavar="MANCHE",
                    help="dossier(s) de manche ou frames.bin direct(s)")
    ap.add_argument("--window", choices=("marche", "all"), default="marche",
                    help="fenêtre (défaut marche ly-)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--markdown", action="store_true",
                    help="ajouter le tableau markdown des seuils")
    args = ap.parse_args(argv)
    if not args.legs:
        ap.print_usage(sys.stderr)
        return 1

    sims, any_ok = [], False
    for path in args.legs:
        d = analyze_leg(path, args.window)
        if d["records"]:
            s = simulate_leg(d)
            s["label"] = d["label"]
            any_ok = True
        else:
            s = {"label": d["label"], "path": d["path"],
                 "present": d["present"], "window": d["window"],
                 "notes": d["notes"], "issues": d["issues"], "n": 0,
                 "mean_gap_ms": None, "mean_draw_ms": None,
                 "mean_draws": None, "max_gap_ms": None,
                 "baseline": {}, "grid": {}, "seuils": {}}
        sims.append(s)

    if args.json:
        print(json.dumps({"tool": "xbox-vb-saving-sim",
                          "modele": "gap estime round(gap/16,6667), gain "
                                    "soustrait 1:1 (sans re-quantification)",
                          "window_kind": args.window,
                          "legs": {s["label"]: s for s in sims}},
                         indent=2, ensure_ascii=False))
    else:
        print("xbox-vb-saving-sim — gain ms/image pour ≥3 vb ≈ 0 (modèle gap "
              "estimé, k=0…12 ms pas 0,5 ; seuils par dichotomie)")
        for s in sims:
            if s["n"]:
                print("\n".join(leg_text(s)))
            else:
                print("%s : n/a — %s" % (s["label"],
                                        "; ".join(s["issues"] + s["notes"])))
        if args.markdown:
            print("\n" + markdown_table(sims))
    return 0 if any_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
