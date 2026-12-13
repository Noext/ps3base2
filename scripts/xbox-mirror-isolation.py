#!/usr/bin/env python3
"""Analyse l'ablation H0→H4 des kill-switches `mirror-lite` (aucun run).

Usage :
  xbox-mirror-isolation.py --combo 0000=H0 --combo 1000=H1 [--json] ...
  xbox-mirror-isolation.py MANCHE...        (combinaison via env.txt / nom)
  xbox-mirror-isolation.py SESSION          (sous-dossiers H0..H4 ou 0000..1111)

Bits dans l'ordre additif de MIRROR-ISOLATION : `_BGKEY/_BE/_STAGEU/_PROBES`
(H0=0000, H1=1000, H2=1100, H3=1110, H4=1111). Combinaison d'une manche :
`--combo` explicite, sinon nom de dossier (`H2`, `1100`), sinon `env.txt`
(`PS3BASE_MIRROR_LITE*`, `=0` → bit à 0 ; absent → défaut ON du code ; le
global `PS3BASE_MIRROR_LITE=0` → 0000). Plusieurs manches même combinaison :
poolées (fenêtres concaténées, compteurs sommés).

Lit les lignes `mirrorlite:` (cumulatives /5000 draws, cf.
xbox-mirror-verify.py) : µs/draw incrémental par fenêtre, Δ vs tout OFF
(0000), contribution de chaque lot (pas de la chaîne) avec IC95 bootstrap
par blocs, et cohérence compteurs — `_BGKEY` : `hash_hit_pct`/`memo_hits` ;
`_PROBES` : `candidates/draws` ; `_BE` : `memo_hits` témoin ; `_STAGEU` :
résiduel. Σ contributions comparée au total H0→H4 ; écarts alone
(singleton) / drop-one (1111 sauf un lot) vs chaîne = interaction signalée.

Verdict par lot : `transfère` (Δ ≤ −tol, IC95 < 0, compteur vert/neutre),
`partiel` (Δ < −tol non significatif ou compteur rouge), `nul`
(Δ > −tol ou non significatif à compteur rouge), `n/a` (maillon absent).
Compteurs absents : `n/a`, jamais d'estimation.
Exits : 0 chaîne complète cohérente ; 3 partiel ou interaction ;
2 n/a. Tolérance défaut 0,2 µs/draw. Stdlib uniquement, lecture seule.
"""

from __future__ import annotations

import argparse
import json
import os
import random
import re
import sys

NA = "n/a"
LOG_CANDIDATES = ("ps3base.log", "ps3base-session.log", "nav.log")
SEED = 20261213
DEFAULT_BLOCK = 3
DEFAULT_BOOTSTRAP = 2000
DEFAULT_TOL = 0.2
LOTS = ("_BGKEY", "_BE", "_STAGEU", "_PROBES")
ENV_VARS = tuple("PS3BASE_MIRROR_LITE" + lot for lot in LOTS)
CHAIN = ("0000", "1000", "1100", "1110", "1111")

RE_ML_LINE = re.compile(r"mirrorlite:\s*(.*)$")
RE_FIELD = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)=(\d+)")
ML_FIELDS = ("p50", "avg", "candidates", "hash_hits", "hash_miss",
             "hash_hit_pct", "memo_hits", "draws")
RE_HNAME = re.compile(r"^[Hh]([0-4])$")
RE_BITSNAME = re.compile(r"^[01]{4}$")
RE_BITS = re.compile(r"^[01]{4}$")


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
# (même convention que xbox-mirror-verify.py : avg cumulatif → incrémental)

def parse_log(path):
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
                continue
            recs.append({k: fields.get(k) for k in ML_FIELDS})
    return recs


def leg_windows(recs):
    windows = []
    prev = None
    for rec in recs:
        if prev is None:
            windows.append({"incr_avg": float(rec["avg"]),
                            "ddraws": rec["draws"], "p50": rec["p50"]})
        elif rec["draws"] > prev["draws"]:
            dd = rec["draws"] - prev["draws"]
            incr = (rec["avg"] * rec["draws"] - prev["avg"] * prev["draws"]) / dd
            windows.append({"incr_avg": float(incr), "ddraws": dd,
                            "p50": rec["p50"]})
        prev = rec
    return windows


def pick_log(leg_dir):
    existing = [os.path.join(leg_dir, n) for n in LOG_CANDIDATES
                if os.path.isfile(os.path.join(leg_dir, n))]
    if not existing:
        try:
            existing = sorted(os.path.join(leg_dir, f)
                              for f in os.listdir(leg_dir) if f.endswith(".log"))
        except Exception:
            existing = []
    for p in existing:
        if parse_log(p):
            return p
    return existing[0] if existing else None


# ------------------------------------------------------- classification

def combo_from_name(path):
    if not os.path.isdir(path):
        return None
    base = os.path.basename(os.path.normpath(path))
    m = RE_HNAME.match(base)
    if m:
        return CHAIN[int(m.group(1))]
    if RE_BITSNAME.match(base):
        return base
    return None


def combo_from_env(leg_dir):
    """env.txt → combo ou None (aucune variable MIRROR ⇒ inconnu)."""
    if not os.path.isdir(leg_dir):
        return None
    p = os.path.join(leg_dir, "env.txt")
    if not os.path.isfile(p):
        return None
    env = {}
    try:
        with open(p, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                line = line.strip()
                if line.startswith("export "):
                    line = line[7:].strip()
                if "=" in line:
                    k, v = line.split("=", 1)
                    env[k.strip()] = v.strip().strip("\"'")
    except Exception:
        return None
    if env.get("PS3BASE_MIRROR_LITE") == "0":
        return "0000"
    if not any(v in env for v in ENV_VARS):
        return None
    return "".join("0" if env.get(v) == "0" else "1" for v in ENV_VARS)


def resolve_leg(path, explicit_combo=None):
    if os.path.isfile(path):
        log, label = path, os.path.basename(path)
    elif os.path.isdir(path):
        log, label = pick_log(path), os.path.basename(os.path.normpath(path)) or path
    else:
        log, label = None, str(path)
    combo = explicit_combo or combo_from_name(path) or combo_from_env(path)
    recs = parse_log(log) if log else []
    return {"path": path, "log": log, "label": label, "combo": combo,
            "recs": recs, "windows": leg_windows(recs)}


def session_subdirs(root):
    """Sous-dossiers H0..H4 / bits d'une session, ou None."""
    if not os.path.isdir(root):
        return None
    try:
        names = sorted(os.listdir(root))
    except Exception:
        return None
    legs = [os.path.join(root, n) for n in names
            if os.path.isdir(os.path.join(root, n))
            and (RE_HNAME.match(n) or RE_BITSNAME.match(n))]
    return legs or None


# ------------------------------------------------------------ statistiques
# (bootstrap par blocs circulaires, même convention que mirror-verify)

def _block_prefix(vals, block):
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
    """IC95 de Δ = moy(B) − moy(A)."""
    if len(a_vals) < 2 or len(b_vals) < 2 or n_iter < 20:
        return None
    ba = max(1, min(block, len(a_vals)))
    bb = max(1, min(block, len(b_vals)))
    pa, pb = _block_prefix(a_vals, ba), _block_prefix(b_vals, bb)
    rng = random.Random(seed)
    diffs = sorted(_resample_mean(b_vals, pb, bb, rng)
                   - _resample_mean(a_vals, pa, ba, rng)
                   for _ in range(n_iter))
    return [round(quantile(diffs, 0.025), 4), round(quantile(diffs, 0.975), 4)]


def mean(vals):
    return sum(vals) / len(vals) if vals else None


def combo_summary(combo, legs):
    recs_all = [r for leg in legs for r in leg["recs"]]
    windows = [w for leg in legs for w in leg["windows"]]
    incr = [w["incr_avg"] for w in windows]
    totals = {}
    for field in ("candidates", "hash_hits", "hash_miss", "memo_hits"):
        vals = [leg["recs"][-1][field] for leg in legs
                if leg["recs"] and leg["recs"][-1][field] is not None]
        totals[field] = sum(vals) if vals else None
    draws_total, us_total = 0, 0.0
    for leg in legs:
        if leg["recs"]:
            last = leg["recs"][-1]
            draws_total += last["draws"]
            us_total += last["avg"] * last["draws"]
    hit_pct = None
    if totals["hash_hits"] is not None and totals["hash_miss"] is not None \
            and (totals["hash_hits"] + totals["hash_miss"]) > 0:
        hit_pct = 100.0 * totals["hash_hits"] / \
            (totals["hash_hits"] + totals["hash_miss"])
    leg_means = [mean([w["incr_avg"] for w in leg["windows"]])
                 for leg in legs if leg["windows"]]
    return {
        "combo": combo, "chaine": combo in CHAIN,
        "legs": [leg["label"] for leg in legs],
        "logs": [leg["log"] for leg in legs if leg["log"]],
        "n_leg": len(legs), "n_fenetres": len(windows),
        "us_per_draw": mean(incr),
        "us_per_draw_cumulatif": (us_total / draws_total) if draws_total else None,
        "fenetres_us": incr, "leg_means": leg_means,
        "draws": draws_total if recs_all else None,
        "candidates": totals["candidates"],
        "candidates_ratio": (totals["candidates"] / draws_total)
            if totals["candidates"] is not None and draws_total else None,
        "hash_hits": totals["hash_hits"], "hash_miss": totals["hash_miss"],
        "hash_hit_pct": hit_pct, "memo_hits": totals["memo_hits"],
        "memo_rate": (totals["memo_hits"] / draws_total)
            if totals["memo_hits"] is not None and draws_total else None,
        "compteurs": len(recs_all) > 0 and len(incr) > 0,
    }


# --------------------------------------------------------------- verdicts

def counter_state(lot, before, after):
    """(état, détail) : vert / rouge / neutre / n/a pour le lot (pas avant→après)."""
    if lot == "_BGKEY":
        if after["hash_hit_pct"] is None:
            return "n/a", "hash_hit_pct n/a"
        det = "hash_hit_pct=%s%% memo_hits=%s" % (
            fmt(after["hash_hit_pct"], 1),
            after["memo_hits"] if after["memo_hits"] is not None else NA)
        if after["hash_hit_pct"] < 5.0:
            return "rouge", det + " : clé qui ne matche pas"
        if after["hash_hits"] and not after["memo_hits"]:
            return "rouge", det + " : memo à 0 (cache invalidé)"
        return "vert", det
    if lot == "_BE":
        rb, ra = before["memo_rate"], after["memo_rate"]
        det = "memo/draws avant=%s après=%s (témoin)" % (
            fmt(rb, 3) if rb is not None else NA,
            fmt(ra, 3) if ra is not None else NA)
        if rb and not ra:
            return "rouge", det + " : témoin tombé à 0"
        return "vert", det
    if lot == "_PROBES":
        if after["candidates_ratio"] is None:
            return "n/a", "candidates/draws n/a"
        det = "candidates/draws=%s" % fmt(after["candidates_ratio"], 2)
        if after["candidates_ratio"] < 0.5:
            return "rouge", det + " : branche partielle (switch coupé ?)"
        return "vert", det
    return "neutre", "résiduel (aucun compteur direct ; colonne stageu timeline non lue)"


def lot_verdict(delta, ci, state, tol):
    if delta is None:
        return NA
    if delta > -tol:
        return "nul"                     # gain nul ou sous le seuil tol
    significant = ci is not None and ci[1] < 0
    if state == "rouge":
        return "partiel" if significant else "nul"
    if significant:
        return "transfère"               # compteur vert, neutre ou n/a
    return "partiel"                     # tendance, IC inclut 0 ou n/a


# ------------------------------------------------------------ sortie

def render_text(rep):
    out = []
    out.append("combinaison  µs/draw  Δ vs 0000  hash%%  cand/draws  memo_hits  manches")
    for c in rep["combinaisons"]:
        d = c["delta_vs_0000"]
        out.append("%s (%s)  %s  %s  %s%%  %s  %s  %s" % (
            c["combo"], ("H%d" % CHAIN.index(c["combo"])) if c["chaine"] else "-",
            fmt(c["us_per_draw"]),
            fmt_signed(d) if d is not None else NA,
            fmt(c["hash_hit_pct"], 1),
            fmt(c["candidates_ratio"]),
            c["memo_hits"] if c["memo_hits"] is not None else NA,
            ",".join(c["legs"]) or NA))
    out.append("")
    out.append("contributions par lot (chaîne additive %s):"
               % "/".join(LOTS))
    for ct in rep["contributions"]:
        ci = "[%s ; %s]" % (fmt(ct["ic95"][0]), fmt(ct["ic95"][1])) \
            if ct["ic95"] else NA
        out.append("%-8s %s→%s Δ=%s µs/draw IC95=%s compteur[%s] %s → %s" % (
            ct["lot"], ct["de"], ct["vers"], fmt_signed(ct["delta_us"]), ci,
            ct["compteur_etat"], ct["compteur_detail"], ct["verdict"]))
    out.append("")
    t = rep["total"]
    out.append("total 0000→1111 : %s µs/draw ; Σ chaîne : %s ; écart : %s" % (
        fmt_signed(t["delta_us"]) if t else NA,
        fmt_signed(rep["somme_chaine"]),
        fmt_signed(rep["ecart_somme_total"])))
    out.append("cohérence : %s" % rep["coherence"])
    for it in rep["interactions"]:
        out.append("interaction : %s" % it["detail"])
    for mix in rep["non_classes"]:
        out.append("non classée : %s (log=%s, compteurs=%d lignes)" % (
            mix["path"], mix["log"] or NA, mix["n_lignes"]))
    for note in rep["notes"]:
        out.append("note : %s" % note)
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Ablation H0→H4 mirror-lite : Δ µs/draw par lot, "
                    "cohérence Σ vs total et compteurs, verdict par lot.")
    ap.add_argument("legs", nargs="*",
                    help="manches/sessions (combo via env.txt, nom H*/bits, ou --combo)")
    ap.add_argument("--combo", action="append", default=[], metavar="BITS=PATH",
                    help="combinaison explicite, répétable (ex. 1000=H1)")
    ap.add_argument("--tol", type=float, default=DEFAULT_TOL,
                    help="seuil µs/draw sous lequel un lot est nul (défaut %.2f)"
                         % DEFAULT_TOL)
    ap.add_argument("--bootstrap", type=int, default=DEFAULT_BOOTSTRAP)
    ap.add_argument("--block", type=int, default=DEFAULT_BLOCK)
    ap.add_argument("--seed", type=int, default=SEED)
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    notes = []
    explicit = []
    for spec in args.combo:
        if "=" not in spec:
            print("--combo attend BITS=PATH : %s" % spec, file=sys.stderr)
            return 2
        bits, path = spec.split("=", 1)
        bits = bits.strip()
        if not RE_BITS.match(bits):
            print("--combo bits invalides (4 caractères 0/1) : %s" % spec,
                  file=sys.stderr)
            return 2
        explicit.append((bits, path.strip()))

    raw = []  # (combo_explicite_ou_None, path)
    for bits, path in explicit:
        raw.append((bits, path))
    positional = list(args.legs)
    if len(positional) == 1 and not explicit:
        subs = session_subdirs(positional[0])
        if subs:
            positional = subs
    for p in positional:
        raw.append((None, p))

    legs = [resolve_leg(p, c) for c, p in raw]
    by_combo = {}
    unclassified = []
    for leg in legs:
        if leg["combo"] is None:
            unclassified.append({"path": leg["path"], "log": leg["log"],
                                 "n_lignes": len(leg["recs"])})
        else:
            by_combo.setdefault(leg["combo"], []).append(leg)

    combos = {c: combo_summary(c, ls) for c, ls in sorted(by_combo.items())}
    base = combos.get("0000")
    base_us = base["us_per_draw"] if base and base["compteurs"] else None
    if base_us is None and "0000" in combos:
        notes.append("0000 présent mais sans compteurs mirrorlite: : "
                     "Δ vs tout OFF n/a")
    elif "0000" not in combos:
        notes.append("pas de combinaison 0000 (tout OFF) : Δ vs tout OFF n/a")

    combo_rows = []
    for c in sorted(combos):
        s = combos[c]
        delta = (s["us_per_draw"] - base_us) if (
            s["us_per_draw"] is not None and base_us is not None) else None
        s["delta_vs_0000"] = delta
        if len(s["leg_means"]) >= 2 and max(s["leg_means"]) - min(s["leg_means"]) > args.tol:
            notes.append("dérive %s entre manches poolées : µs/draw %s..%s "
                         "(écart > tol %.2f)" % (c, fmt(min(s["leg_means"])),
                                                  fmt(max(s["leg_means"])), args.tol))
        combo_rows.append(s)

    contributions = []
    chain_steps = []
    for i, lot in enumerate(LOTS):
        de, vers = CHAIN[i], CHAIN[i + 1]
        a, b = combos.get(de), combos.get(vers)
        if not a or not b or not a["compteurs"] or not b["compteurs"]:
            contributions.append({
                "lot": lot, "de": de, "vers": vers, "delta_us": None,
                "ic95": None, "compteur_etat": NA,
                "compteur_detail": NA, "verdict": NA})
            chain_steps.append(None)
            continue
        delta = b["us_per_draw"] - a["us_per_draw"]
        ci = bootstrap_delta_ci(a["fenetres_us"], b["fenetres_us"],
                                args.bootstrap, args.seed, max(1, args.block))
        state, detail = counter_state(lot, a, b)
        contributions.append({
            "lot": lot, "de": de, "vers": vers, "delta_us": delta,
            "ic95": ci, "compteur_etat": state, "compteur_detail": detail,
            "verdict": lot_verdict(delta, ci, state, args.tol)})
        chain_steps.append(delta)
        if ci is None:
            notes.append("IC95 n/a pour %s (fenêtres <2 d'un côté) : "
                         "Δ ponctuel seulement" % lot)

    total = None
    h4 = combos.get("1111")
    if base_us is not None and h4 and h4["compteurs"] \
            and h4["us_per_draw"] is not None:
        total = {"de": "0000", "vers": "1111",
                 "delta_us": h4["us_per_draw"] - base_us}
    somme = sum(d for d in chain_steps if d is not None) \
        if any(d is not None for d in chain_steps) else None
    ecart = (somme - total["delta_us"]) if (somme is not None and total) else None

    # interactions : alone (singleton) / drop-one (1111 sauf un) vs chaîne
    interactions = []
    alone_sum = 0.0
    alone_n = 0
    for i, lot in enumerate(LOTS):
        gain_chain = None
        if chain_steps[i] is not None:
            gain_chain = -chain_steps[i]
        single = "".join("1" if j == i else "0" for j in range(4))
        drop = "".join("0" if j == i else "1" for j in range(4))
        s_single, s_drop = combos.get(single), combos.get(drop)
        alone = (base_us - s_single["us_per_draw"]) if (
            base_us is not None and s_single and s_single["compteurs"]
            and s_single["us_per_draw"] is not None) else None
        drop_gain = (s_drop["us_per_draw"] - h4["us_per_draw"]) if (
            s_drop and s_drop["compteurs"] and h4 and h4["compteurs"]
            and s_drop["us_per_draw"] is not None
            and h4["us_per_draw"] is not None) else None
        if alone is not None:
            alone_sum += alone
            alone_n += 1
        for kind, val in (("alone", alone), ("drop-one", drop_gain)):
            if val is not None and gain_chain is not None \
                    and abs(val - gain_chain) > args.tol:
                interactions.append({
                    "lot": lot, "comparaison": kind,
                    "detail": "%s : %s=%.2f µs/draw vs chaîne %.2f µs/draw "
                              "(écart %.2f > tol %.2f)" % (
                                  lot, kind, val, gain_chain,
                                  abs(val - gain_chain), args.tol)})
    if alone_n == 4 and total is not None:
        sg = alone_sum
        if abs(sg - (-total["delta_us"])) > args.tol:
            interactions.append({
                "lot": NA, "comparaison": "somme-alone",
                "detail": "Σ alone=%.2f µs/draw vs total=%.2f µs/draw "
                          "(écart %.2f > tol %.2f)" % (
                              sg, -total["delta_us"],
                              abs(sg + total["delta_us"]), args.tol)})

    missing_steps = [LOTS[i] for i, d in enumerate(chain_steps) if d is None]
    if total is None:
        coherence = NA + " (0000 ou 1111 manquant/sans compteurs)"
    elif missing_steps:
        coherence = "chaîne incomplète (maillons manquants : %s) ; " \
                    "Σ disponible %s vs total %s — pas nécessairement interaction" % (
                        ",".join(missing_steps), fmt_signed(somme),
                        fmt_signed(total["delta_us"]))
    elif interactions:
        coherence = "interaction suspectée"
    else:
        coherence = "cohérent (Σ chaîne = total à ±%.2f près)" % args.tol

    usable = [c for c in combos.values() if c["compteurs"]]
    if not usable:
        notes.append("aucune combinaison exploitable (compteurs mirrorlite: "
                     "absents ou combinaisons inconnues) : ablation n/a")
        code = 2
    elif "0000" in combos and base_us is None:
        notes.append("0000 sans compteurs mirrorlite: : Δ vs tout OFF n/a")
        code = 2
    elif missing_steps or total is None or interactions:
        code = 3
    else:
        code = 0
    if unclassified:
        notes.append("%d manche(s) sans combinaison déterminable : "
                     "renseigner --combo, un nom H*/bits, ou env.txt "
                     "PS3BASE_MIRROR_LITE*" % len(unclassified))

    rep = {
        "lots": list(LOTS), "ordre_bits": "/".join(LOTS),
        "tol_us": args.tol, "bootstrap": args.bootstrap,
        "block": args.block, "seed": args.seed,
        "combinaisons": [{k: v for k, v in s.items() if k != "fenetres_us"}
                         for s in combo_rows],
        "contributions": contributions,
        "total": total, "somme_chaine": somme,
        "ecart_somme_total": ecart, "coherence": coherence,
        "interactions": interactions, "non_classes": unclassified,
        "notes": notes,
    }
    if args.json:
        out = dict(rep)
        for s in out["combinaisons"]:
            s["us_per_draw"] = rnd(s["us_per_draw"])
            s["us_per_draw_cumulatif"] = rnd(s["us_per_draw_cumulatif"])
            s["delta_vs_0000"] = rnd(s["delta_vs_0000"])
            s["hash_hit_pct"] = rnd(s["hash_hit_pct"])
            s["candidates_ratio"] = rnd(s["candidates_ratio"])
            s["memo_rate"] = rnd(s["memo_rate"])
            s["leg_means"] = [rnd(v) for v in s["leg_means"]]
        for ct in out["contributions"]:
            ct["delta_us"] = rnd(ct["delta_us"])
        out["somme_chaine"] = rnd(somme)
        out["ecart_somme_total"] = rnd(ecart)
        if total:
            total["delta_us"] = rnd(total["delta_us"])
        print(json.dumps(out, ensure_ascii=False, indent=2))
    else:
        print(render_text(rep))
    return code


if __name__ == "__main__":
    sys.exit(main())
