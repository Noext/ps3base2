#!/usr/bin/env python3
"""Rapport frametimeline : décomposition par image d'un CSV de sonde Xbox.

USAGE
    python3 tools/frametimeline_report.py frametimeline.csv
        [--json PATH] [--markdown PATH] [--csv PATH] [--check]
        [--unit ms|us|ns|s|ticks] [--hz HZ] [--slow-ms 33.4]
        [--tol-ms 0.01] [--slow-limit N]

ENTRÉE (CSV, une ligne/image ; `frames.bin` n'est PAS lu : exporter en CSV)
    Colonnes brutes attendues (alias acceptés, insensible à la casse) :
      frame|frame_id|idx|index|n|id          indice d'image
      prod_start|production_start|fifo_start début production FIFO
      prod_end|production_end|fifo_end       fin production FIFO
      draw_start                             début draw
      draw_start|draw_begin                  (idem)
      draw_end                               fin draw
      flip_req|flip_requested|flip_request   flip demandé
      flip_done|flip_executed|flip_effective flip effectué
      vblank_tick|vblank                     tick vblank (optionnel)
    Suffixes d'unité tolérés par colonne : _ms, _us, _ns, _s, _tick(s),
    _cyc(les). Sans suffixe, `--unit` fixe l'unité (défaut ms) ; pour les
    ticks sans suffixe, `--hz` est requis. Tous les horodatages doivent
    venir de la MEME horloge monotone (voir Limites).
    Colonnes dérivées optionnelles, recoupées si présentes :
      production_ms, draw_ms, gap_prod_to_draw, gap_draw_to_flip,
      flip_wait, vblank_align (suffixe _ms toléré).
    Si une colonne brute est absente mais la dérivée présente, la dérivée
    fournie est utilisée (signalé dans le JSON, clé `derived_source`).

DÉFINITIONS (ms ; calculées depuis les bruts quand ils existent)
    production_ms      = prod_end - prod_start
    draw_ms            = draw_end - draw_start
    gap_prod_to_draw   = draw_start - prod_end        (signé)
    gap_draw_to_flip   = flip_req - draw_end          (signé)
    flip_wait          = flip_done - flip_req
    vblank_align       = flip_done - vblank_tick      (signé)
    overlap_ms         = max(0, min(prod_end,draw_end) - max(prod_start,draw_start))
    serialisation_ms   = max(0, gap_prod_to_draw)
    span_ms            = flip_done - prod_start
    frame_gap_ms       = flip_done[n] - flip_done[n-1] (repli : prod_start,
                         puis vblank_tick), seulement si les indices se
                         suivent (écart 1) ; sinon None (gap « sauté »).
    Identité additive (tous champs présents) :
      production + gap_prod_to_draw(sign) + draw + gap_draw_to_flip
        + flip_wait == span. Le recouvrement est un mémo, jamais additionné.

RAPPORT
    - histogramme des frame_gap : <33,4 / 33,4<=x<50 / >=50 ms (comptes, % ;
      bornes : 33,4 inclus dans la 2e classe, 50 inclus dans la 3e) ;
    - médiane/p95/p99/max (+moyenne/min/n) de chaque delta ; percentiles à
      interpolation linéaire (rang p/100*(n-1), convention numpy « linear ») ;
    - décomposition moyenne : production, sérialisation (clampée >=0),
      gap prod->draw signé, draw, attente draw->flip signée, flip_wait,
      vblank_align, recouvrement (mémo), span ;
    - frames >= --slow-ms (défaut 33,4) triées par frame_gap décroissant,
      poste dominant = max(production, sérialisation, draw,
      attente_flip=max(0,gap_draw_to_flip), vblank=max(0,flip_wait)),
      départage par l'ordre de cette liste ;
    - recouvrement : overlap/production et overlap/draw par image + médianes.
    Sorties : Markdown sur stdout (+ --markdown), JSON (--json), CSV annoté
    par image (--csv, ordre des indices croissant).

COHÉRENCE (--check : exit 1 si erreur ; sans --check exit 0 si lisible)
    Erreurs : indices dupliqués, séries non monotones entre images,
    production_ms/draw_ms/flip_wait < 0, horodatages manquants.
    Avertissements : indices manquants dans [min,max], dérivées fournies
    écartant de > --tol-ms du calcul, cellules vides, gaps sautés.
    Exit 2 : usage / entrée illisible.

HYPOTHÈSES ET LIMITES
    - Une seule horloge monotone supposée pour tous les horodatages. Si
      production (thread PPU/FIFO) et draw (thread rendu) sont horodatés
      sur des horloges différentes (TSC vs steady_clock, offsets entre
      cœurs), les gaps incluent ce biais sans qu'il soit détectable ici.
    - gap_* signés : un gap négatif est un recouvrement légitime, pas une
      incohérence ; seule la sérialisation clampée entre dans le poste
      « sérialisation ». Un flip_req antérieur à draw_end donne un
      gap_draw_to_flip négatif (req. horodatée à l'appel, avant flush).
    - vblank_align dépend du tick fourni : c'est la distance au vblank
      déclaré par la sonde, pas une preuve d'alignement sur le vrai balayage.
    - Quantification/arrondi d'entrée : les percentiles héritent de la
      résolution des horodatages ; un pas de 1 ms rend p95/p99 ≃ multiples
      du pas. Les dérivées fournies sont recoupées à --tol-ms près.
    - Le poste dominant est un maximum de composantes qui se recouvrent :
      sa valeur n'est pas une part additive du frame_gap (voir identité).
    - frames.bin non lu ; pas de ticks->ms sans --hz explicite.

Fixture de test : tools/test_frametimeline_report.py (CSV synthétique
vérifié à la main : séquentiel/sérialisation, recouvré/sans attente,
flip tardif/attente flip).
"""
import argparse
import csv
import json
import math
import os
import sys

RAW_ALIASES = {
    "frame": {"frame", "frame_id", "frame_idx", "idx", "index", "n", "id"},
    "prod_start": {"prod_start", "production_start", "fifo_start", "prod_begin",
                   "production_begin", "fifo_prod_start", "t_prod_start"},
    "prod_end": {"prod_end", "production_end", "fifo_end", "prod_finish",
                 "production_finish", "fifo_prod_end", "t_prod_end"},
    "draw_start": {"draw_start", "draw_begin", "t_draw_start"},
    "draw_end": {"draw_end", "draw_finish", "t_draw_end"},
    "flip_req": {"flip_req", "flip_requested", "flip_request", "req_flip",
                 "flip_request_tick"},
    "flip_done": {"flip_done", "flip_executed", "flip_effective", "done_flip"},
    "vblank": {"vblank", "vblank_tick", "tick_vblank"},
}
DERIVED = {"production", "draw", "gap_prod_to_draw", "gap_draw_to_flip",
           "flip_wait", "vblank_align"}
DERIVED_KEYS = {
    "production": "production_ms", "draw": "draw_ms",
    "gap_prod_to_draw": "gap_prod_to_draw_ms",
    "gap_draw_to_flip": "gap_draw_to_flip_ms",
    "flip_wait": "flip_wait_ms", "vblank_align": "vblank_align_ms",
}
SUFFIX_FACTOR_MS = {  # suffixe -> facteur vers ms (ticks : None, via --hz)
    "_ms": 1.0, "_us": 1e-3, "_ns": 1e-6, "_s": 1000.0,
    "_tick": None, "_ticks": None, "_cyc": None, "_cycles": None,
}
UNIT_FACTOR_MS = {"ms": 1.0, "us": 1e-3, "ns": 1e-6, "s": 1000.0, "ticks": None}
RAW_FIELDS = ["prod_start", "prod_end", "draw_start", "draw_end",
              "flip_req", "flip_done", "vblank"]
POSTS = ["production", "serialisation", "draw", "attente_flip", "vblank"]


def split_suffix(name):
    """(base, suffixe|None) en retirant au plus un suffixe d'unité."""
    for suf in sorted(SUFFIX_FACTOR_MS, key=len, reverse=True):
        if name.endswith(suf) and len(name) > len(suf):
            return name[:-len(suf)], suf
    return name, None


def resolve_columns(fieldnames, unit, hz):
    """Mappe les colonnes CSV -> {canonique: (colonne, facteur_ms)} + dérivées."""
    raw, derived, problems = {}, {}, []
    for col in fieldnames or []:
        if col is None:
            continue
        norm = col.strip().lower()
        base, suf = split_suffix(norm)
        canon = None
        for key, names in RAW_ALIASES.items():
            if base in names or norm in names:
                canon = key
                break
        if canon is not None:
            if canon in raw:
                problems.append("colonne %r ignoree (doublon de %s)" % (col, canon))
                continue
            if suf is not None:
                factor = SUFFIX_FACTOR_MS[suf]
                if factor is None:
                    if not hz:
                        problems.append("colonne %r en ticks mais --hz absent" % col)
                        continue
                    factor = 1000.0 / hz
            else:
                factor = UNIT_FACTOR_MS[unit]
                if factor is None:
                    if not hz:
                        problems.append("colonne %r sans unite, --unit ticks mais --hz absent" % col)
                        continue
                    factor = 1000.0 / hz
            raw[canon] = (col, factor)
            continue
        if base in DERIVED:
            if base not in derived:
                derived[base] = col  # deja en ms par contrat (*_ms)
    return raw, derived, problems


def to_float(s):
    if s is None:
        return None
    s = str(s).strip()
    if not s:
        return None
    try:
        v = float(s)
    except ValueError:
        return None
    return v if math.isfinite(v) else None


def percentile(sorted_vals, p):
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    rank = p / 100.0 * (len(sorted_vals) - 1)
    lo = int(math.floor(rank))
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = rank - lo
    return sorted_vals[lo] + frac * (sorted_vals[hi] - sorted_vals[lo])


def stats(vals):
    vals = [v for v in vals if v is not None]
    if not vals:
        return {"n": 0, "mean": None, "median": None, "p95": None,
                "p99": None, "max": None, "min": None}
    s = sorted(vals)
    return {"n": len(s), "mean": sum(s) / len(s),
            "median": percentile(s, 50), "p95": percentile(s, 95),
            "p99": percentile(s, 99), "max": s[-1], "min": s[0]}


def mean_of(vals):
    vals = [v for v in vals if v is not None]
    return sum(vals) / len(vals) if vals else None


def load(path, unit, hz):
    if os.path.isdir(path):
        cand = os.path.join(path, "frametimeline.csv")
        if os.path.exists(cand):
            path = cand
    with open(path, newline="", encoding="utf-8-sig") as f:
        reader = csv.DictReader(f)
        fieldnames = reader.fieldnames
        rows_in = list(reader)
    raw_map, der_map, problems = resolve_columns(fieldnames, unit, hz)
    rows, empty_cells = [], {}
    for i, r in enumerate(rows_in):
        rec = {}
        frame_raw = None
        for canon in RAW_ALIASES:
            if canon in raw_map:
                col, factor = raw_map[canon]
                v = to_float(r.get(col))
                if v is None:
                    empty_cells[canon] = empty_cells.get(canon, 0) + 1
                    rec[canon] = None
                else:
                    rec[canon] = v * factor
                if canon == "frame":
                    frame_raw = rec[canon]
            else:
                rec[canon] = None
        if frame_raw is None:
            rec["frame"] = float(i)
        for dkey, col in der_map.items():
            rec["provided_" + dkey] = to_float(r.get(col))
        rec["_row"] = i
        rows.append(rec)
    return rows, raw_map, der_map, problems, empty_cells


def derive(rec):
    """Dérivées calculées (fallback : fournies) pour un enregistrement."""
    ps, pe = rec.get("prod_start"), rec.get("prod_end")
    ds, de = rec.get("draw_start"), rec.get("draw_end")
    fr, fd = rec.get("flip_req"), rec.get("flip_done")
    vb = rec.get("vblank")
    out = {}
    out["production_ms"] = (pe - ps) if (ps is not None and pe is not None) \
        else rec.get("provided_production")
    out["draw_ms"] = (de - ds) if (ds is not None and de is not None) \
        else rec.get("provided_draw")
    out["gap_prod_to_draw_ms"] = (ds - pe) if (pe is not None and ds is not None) \
        else rec.get("provided_gap_prod_to_draw")
    out["gap_draw_to_flip_ms"] = (fr - de) if (de is not None and fr is not None) \
        else rec.get("provided_gap_draw_to_flip")
    out["flip_wait_ms"] = (fd - fr) if (fr is not None and fd is not None) \
        else rec.get("provided_flip_wait")
    out["vblank_align_ms"] = (fd - vb) if (vb is not None and fd is not None) \
        else rec.get("provided_vblank_align")
    if out["gap_prod_to_draw_ms"] is not None:
        out["serialisation_ms"] = max(0.0, out["gap_prod_to_draw_ms"])
    else:
        out["serialisation_ms"] = None
    if None not in (ps, pe, ds, de):
        out["overlap_ms"] = max(0.0, min(pe, de) - max(ps, ds))
    else:
        out["overlap_ms"] = None
    out["span_ms"] = (fd - ps) if (ps is not None and fd is not None) else None
    p, d, ov = out["production_ms"], out["draw_ms"], out["overlap_ms"]
    out["overlap_prod_cov_pct"] = (100.0 * ov / p) if (ov is not None and p) else None
    out["overlap_draw_cov_pct"] = (100.0 * ov / d) if (ov is not None and d) else None
    posts = {
        "production": max(0.0, p) if p is not None else None,
        "serialisation": out["serialisation_ms"],
        "draw": max(0.0, d) if d is not None else None,
        "attente_flip": max(0.0, out["gap_draw_to_flip_ms"])
        if out["gap_draw_to_flip_ms"] is not None else None,
        "vblank": max(0.0, out["flip_wait_ms"])
        if out["flip_wait_ms"] is not None else None,
    }
    best, best_val = None, None
    for name in POSTS:  # ordre = priorité en cas d'égalité
        v = posts[name]
        if v is not None and (best_val is None or v > best_val):
            best, best_val = name, v
    out["dominant_post"] = best
    out["dominant_ms"] = best_val
    out["posts_ms"] = posts
    return out


def analyze(rows, raw_map, der_map, problems, empty_cells, args):
    errors = [p for p in problems if "ignoree" not in p]
    warnings = [p for p in problems if "ignoree" in p]
    for canon, n in sorted(empty_cells.items()):
        warnings.append("%d cellules vides/parsee invalide : %s" % (n, canon))
    rows = sorted(rows, key=lambda r: (r["frame"], r["_row"]))
    frames = [r["frame"] for r in rows]
    seen, dups = set(), []
    for f in frames:
        if f in seen and f not in dups:
            dups.append(f)
        seen.add(f)
    for f in dups:
        errors.append("frame %g en double" % f)
    missing = []
    if frames:
        have = set(frames)
        missing = [i for i in range(int(min(frames)), int(max(frames)) + 1)
                   if float(i) not in have]
        if missing:
            warnings.append("%d frame(s) manquante(s) dans [%g,%g]"
                            % (len(missing), min(frames), max(frames)))
    # Monotonie inter-images, par série brute presente.
    for canon in RAW_FIELDS:
        if canon not in raw_map:
            continue
        prev = None
        for r in rows:
            v = r.get(canon)
            if v is None or prev is None:
                if v is not None:
                    prev = (r["frame"], v)
                continue
            if v < prev[1]:
                errors.append("non-monotone %s: frame %g (%g) < frame %g (%g)"
                              % (canon, r["frame"], v, prev[0], prev[1]))
            prev = (r["frame"], v)
    gap_series = next((c for c in ("flip_done", "prod_start", "vblank")
                       if c in raw_map), None)
    per_frame = []
    for i, r in enumerate(rows):
        d = derive(r)
        rec = {"frame": r["frame"]}
        rec.update({k: d[k] for k in (
            "production_ms", "draw_ms", "gap_prod_to_draw_ms",
            "serialisation_ms", "gap_draw_to_flip_ms", "flip_wait_ms",
            "vblank_align_ms", "overlap_ms", "span_ms",
            "overlap_prod_cov_pct", "overlap_draw_cov_pct",
            "dominant_post", "dominant_ms")})
        rec["posts_ms"] = d["posts_ms"]
        # Recoupement des derivees fournies.
        for dkey, key in DERIVED_KEYS.items():
            prov = r.get("provided_" + dkey)
            calc = d[key]
            if prov is not None and calc is not None and abs(prov - calc) > args.tol_ms:
                warnings.append("frame %g: %s fournie %.4f != calculee %.4f"
                                % (r["frame"], key, prov, calc))
        for key in ("production_ms", "draw_ms", "flip_wait_ms"):
            if d[key] is not None and d[key] < 0:
                errors.append("frame %g: %s negatif (%.4f)" % (r["frame"], key, d[key]))
        if gap_series is None:
            rec["frame_gap_ms"] = None
        elif i == 0:
            rec["frame_gap_ms"] = None
        else:
            prev_r = rows[i - 1]
            if (r["frame"] - prev_r["frame"] != 1
                    or r.get(gap_series) is None or prev_r.get(gap_series) is None):
                rec["frame_gap_ms"] = None
            else:
                rec["frame_gap_ms"] = r[gap_series] - prev_r[gap_series]
        per_frame.append(rec)
    gaps = [r["frame_gap_ms"] for r in per_frame if r["frame_gap_ms"] is not None]
    skipped = sum(1 for r in per_frame[1:] if r["frame_gap_ms"] is None)
    if skipped:
        warnings.append("%d gap(s) non calculable(s) (1re frame, indice non "
                        "consecutif ou horodatage manquant)" % skipped)
    bins = {"lt_33_4": 0, "33_4_to_50": 0, "ge_50": 0}
    for g in gaps:
        if g < args.slow_ms:
            bins["lt_33_4"] += 1
        elif g < 50.0:
            bins["33_4_to_50"] += 1
        else:
            bins["ge_50"] += 1
    ng = len(gaps)
    histogram = {k: {"count": v, "pct": (100.0 * v / ng if ng else None)}
                 for k, v in bins.items()}
    delta_keys = ["frame_gap_ms", "production_ms", "draw_ms",
                  "gap_prod_to_draw_ms", "serialisation_ms",
                  "gap_draw_to_flip_ms", "flip_wait_ms", "vblank_align_ms",
                  "overlap_ms", "span_ms"]
    delta_stats = {k: stats([r[k] for r in per_frame]) for k in delta_keys}
    decomposition = {
        "production_ms": mean_of([r["production_ms"] for r in per_frame]),
        "serialisation_ms": mean_of([r["serialisation_ms"] for r in per_frame]),
        "gap_prod_to_draw_ms": mean_of([r["gap_prod_to_draw_ms"] for r in per_frame]),
        "draw_ms": mean_of([r["draw_ms"] for r in per_frame]),
        "gap_draw_to_flip_ms": mean_of([r["gap_draw_to_flip_ms"] for r in per_frame]),
        "flip_wait_ms": mean_of([r["flip_wait_ms"] for r in per_frame]),
        "vblank_align_ms": mean_of([r["vblank_align_ms"] for r in per_frame]),
        "vblank_align_abs_ms": mean_of(
            [abs(r["vblank_align_ms"]) for r in per_frame
             if r["vblank_align_ms"] is not None]),
        "overlap_ms": mean_of([r["overlap_ms"] for r in per_frame]),
        "span_ms": mean_of([r["span_ms"] for r in per_frame]),
        "frame_gap_ms": mean_of(gaps),
    }
    overlap = {
        "median_prod_cov_pct": stats([r["overlap_prod_cov_pct"] for r in per_frame])["median"],
        "median_draw_cov_pct": stats([r["overlap_draw_cov_pct"] for r in per_frame])["median"],
        "mean_prod_cov_pct": mean_of([r["overlap_prod_cov_pct"] for r in per_frame]),
        "mean_draw_cov_pct": mean_of([r["overlap_draw_cov_pct"] for r in per_frame]),
    }
    slow = [r for r in per_frame
            if r["frame_gap_ms"] is not None and r["frame_gap_ms"] >= args.slow_ms]
    slow.sort(key=lambda r: (-r["frame_gap_ms"], r["frame"]))
    derived_source = sorted(der_map.keys())
    report = {
        "input": {"n_rows": len(rows), "raw_columns": sorted(raw_map),
                  "derived_provided": derived_source,
                  "frame_gap_series": gap_series, "unit": args.unit,
                  "hz": args.hz, "slow_ms": args.slow_ms, "tol_ms": args.tol_ms},
        "coherence": {"ok": not errors, "errors": errors, "warnings": warnings,
                      "missing_frames": missing, "duplicate_frames": dups,
                      "n_gaps": ng, "n_gaps_skipped": skipped},
        "histogram_frame_gap_ms": histogram,
        "stats_ms": delta_stats,
        "decomposition_mean_ms": decomposition,
        "overlap": overlap,
        "slow_frames": [{k: r[k] for k in (
            "frame", "frame_gap_ms", "production_ms", "serialisation_ms",
            "draw_ms", "gap_draw_to_flip_ms", "flip_wait_ms",
            "vblank_align_ms", "overlap_ms", "dominant_post", "dominant_ms")}
            for r in slow],
    }
    return report, per_frame, slow


def fmt(v, nd=3):
    return "n/a" if v is None else "%.*f" % (nd, v)


def render_markdown(report, args, slow_limit):
    out = []
    inp, coh = report["input"], report["coherence"]
    out.append("# frametimeline: %d images (gap=%s, unite entree=%s, seuil lent=%.1f ms)"
               % (inp["n_rows"], inp["frame_gap_series"] or "aucun",
                  inp["unit"], inp["slow_ms"]))
    out.append("Coherence: %s (%d erreur(s), %d avertissement(s), %d frame(s) manquante(s), gaps=%d)"
               % (("OK" if coh["ok"] else "KO"), len(coh["errors"]),
                  len(coh["warnings"]), len(coh["missing_frames"]), coh["n_gaps"]))
    for e in coh["errors"][:20]:
        out.append("- ERREUR: %s" % e)
    for w in coh["warnings"][:20]:
        out.append("- avertissement: %s" % w)
    out.append("")
    out.append("## Histogramme des gaps d'image (<%.1f / [%.1f,50) / >=50 ms)" % (inp["slow_ms"], inp["slow_ms"]))
    out.append("| classe | n | % |")
    out.append("|---|---|---|")
    labels = {"lt_33_4": "<%.1f" % inp["slow_ms"],
              "33_4_to_50": "[%.1f, 50)" % inp["slow_ms"], "ge_50": ">=50"}
    for k, v in report["histogram_frame_gap_ms"].items():
        out.append("| %s | %d | %s |" % (labels[k], v["count"], fmt(v["pct"], 1)))
    out.append("")
    out.append("## Deltas (ms) : mediane / p95 / p99 / max")
    out.append("| delta | n | moyenne | mediane | p95 | p99 | max | min |")
    out.append("|---|---|---|---|---|---|---|---|")
    for k, s in report["stats_ms"].items():
        out.append("| %s | %d | %s | %s | %s | %s | %s | %s |"
                   % (k, s["n"], fmt(s["mean"]), fmt(s["median"]), fmt(s["p95"]),
                      fmt(s["p99"]), fmt(s["max"]), fmt(s["min"])))
    out.append("")
    out.append("## Decomposition moyenne d'une image (ms)")
    out.append("| composante | moyenne | note |")
    out.append("|---|---|---|")
    dec = report["decomposition_mean_ms"]
    notes = {"serialisation_ms": "max(0, gap prod->draw)",
             "gap_prod_to_draw_ms": "signe (negatif = recouvrement)",
             "gap_draw_to_flip_ms": "signe",
             "vblank_align_ms": "signe ; |.| en stats",
             "overlap_ms": "memo, non additionne",
             "span_ms": "flip_done - prod_start"}
    for k, v in dec.items():
        out.append("| %s | %s | %s |" % (k, fmt(v), notes.get(k, "")))
    ov = report["overlap"]
    out.append("")
    out.append("## Recouvrement production/draw")
    out.append("Production couverte par le draw : mediane %s %%, moyenne %s %% ; "
               "draw couvert par la production : mediane %s %%, moyenne %s %%."
               % (fmt(ov["median_prod_cov_pct"], 1), fmt(ov["mean_prod_cov_pct"], 1),
                  fmt(ov["median_draw_cov_pct"], 1), fmt(ov["mean_draw_cov_pct"], 1)))
    out.append("Detail par image : colonne CSV --csv (overlap_prod_cov_pct / overlap_draw_cov_pct).")
    out.append("")
    out.append("## Frames >= %.1f ms (tri frame_gap decroissant)" % inp["slow_ms"])
    out.append("| frame | gap | production | serialisation | draw | attente flip | vblank(flip_wait) | dominant | dominant ms |")
    out.append("|---|---|---|---|---|---|---|---|---|")
    slow = report["slow_frames"]
    shown = slow if not slow_limit else slow[:slow_limit]
    for r in shown:
        out.append("| %g | %s | %s | %s | %s | %s | %s | %s | %s |"
                   % (r["frame"], fmt(r["frame_gap_ms"]), fmt(r["production_ms"]),
                      fmt(r["serialisation_ms"]), fmt(r["draw_ms"]),
                      fmt(r["gap_draw_to_flip_ms"]), fmt(r["flip_wait_ms"]),
                      r["dominant_post"] or "n/a", fmt(r["dominant_ms"])))
    if slow_limit and len(slow) > len(shown):
        out.append("(%d frames lentes au total, %d affichees ; complet en JSON/CSV)"
                   % (len(slow), len(shown)))
    return "\n".join(out) + "\n"


def write_csv(path, per_frame):
    fields = ["frame", "frame_gap_ms", "production_ms", "draw_ms",
              "gap_prod_to_draw_ms", "serialisation_ms", "gap_draw_to_flip_ms",
              "flip_wait_ms", "vblank_align_ms", "overlap_ms",
              "overlap_prod_cov_pct", "overlap_draw_cov_pct", "span_ms",
              "post_production_ms", "post_serialisation_ms", "post_draw_ms",
              "post_attente_flip_ms", "post_vblank_ms",
              "dominant_post", "dominant_ms"]
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in per_frame:
            row = {k: r.get(k) for k in fields if not k.startswith("post_")}
            for name in POSTS:
                row["post_%s_ms" % name] = r["posts_ms"].get(name)
            w.writerow(row)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Rapport frametimeline par image (CSV sonde Xbox)")
    ap.add_argument("input", help="frametimeline.csv ou dossier le contenant")
    ap.add_argument("--json", help="ecrire le rapport JSON ici")
    ap.add_argument("--markdown", help="ecrire aussi le rapport Markdown ici")
    ap.add_argument("--csv", help="ecrire le CSV annote par image ici")
    ap.add_argument("--check", action="store_true",
                    help="exit 1 si coherence KO (erreurs)")
    ap.add_argument("--unit", default="ms", choices=sorted(UNIT_FACTOR_MS),
                    help="unite des horodatages sans suffixe (defaut ms)")
    ap.add_argument("--hz", type=float, default=None,
                    help="frequence des ticks (requis si unite ticks/_tick)")
    ap.add_argument("--slow-ms", type=float, default=33.4,
                    help="seuil frame lente / bord de classe (defaut 33.4)")
    ap.add_argument("--tol-ms", type=float, default=0.01,
                    help="tolerance recoupement des derivees fournies (ms)")
    ap.add_argument("--slow-limit", type=int, default=0,
                    help="limite les lignes du tableau lent Markdown (0 = toutes)")
    args = ap.parse_args(argv)
    try:
        rows, raw_map, der_map, problems, empty = load(args.input, args.unit, args.hz)
    except (OSError, csv.Error) as e:
        print("frametimeline_report: %s" % e, file=sys.stderr)
        return 2
    if not rows:
        print("frametimeline_report: aucune ligne dans %s" % args.input, file=sys.stderr)
        return 2
    report, per_frame, _slow = analyze(rows, raw_map, der_map, problems, empty, args)
    text = render_markdown(report, args, args.slow_limit)
    print(text, end="")
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=1, ensure_ascii=False)
            f.write("\n")
    if args.markdown:
        with open(args.markdown, "w", encoding="utf-8") as f:
            f.write(text)
    if args.csv:
        write_csv(args.csv, per_frame)
    if args.check and not report["coherence"]["ok"]:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
