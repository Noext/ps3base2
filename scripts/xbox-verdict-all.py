#!/usr/bin/env python3
"""Verdict Xbox consolidé (page unique) — aucun run, lecture seule.

Usage :
  xbox-verdict-all.py SESSION [--reference-load N] [--match-pct P]
                              [--no-pixels] [--bootstrap N] [--json]

SESSION contient A1/ B1/ B2/ A2/ (ABBA) ou A/ B/. Réunit en un seul
rapport les verdicts dispersés de `xbox-vb-dist.py` (% ≥3/≥4 vb bruts,
Δ Newcombe), `xbox-load-adjusted.py` (% ajustés à charge de référence,
défaut 1000 draws/image), `xbox-record-delta.py` (Δ draw ms/image),
`xbox-ms-per-draw.py`/`xbox-drawcost.py` (Δ ms/draw),
`xbox-capture-diff.py` (contrôle pixel) et `xbox-regime-check.py`
(régime de charge BAS/HAUT), plus Δ gap, DEVICE_LOST et état de la
sonde vblank. Les modules sources sont importés tels quels (même
dossier, sinon `ps3base2/scripts/`) : aucune statistique n'est
réimplémentée ici, seul l'assemblage et la règle de décision le sont.

Règle de décision (dans cet ordre) :
  1. sources vb différentes entre bras (exact vs estimé, ou ids hors
     classe exacte) → REFUS (Δ masqué, verdict non concluant) ;
  2. charge appariable (appariement draws ±P % de `xbox-vb-dist.py`,
     couverture ≥ 50 %, n ≥ 100/bras) → verdict sur Δ apparié ;
  3. sinon, ajustement possible (pente estimable des deux seuils,
     charges tardives présentes) ET Δ ajusté concordant avec Δ brut
     → verdict sur Δ ajusté à la référence ; si le Δ ajusté contredit
     le Δ brut (signe/significativité) alors que l'appariement échoue,
     l'extrapolation du modèle ne peut pas arbitrer → REFUS motivé ;
  4. sinon → REFUS : charge non appariable ET ajustement impossible
     (données manquantes).
Le verdict rendu porte « charge A/B=…/… draws/img » et « ajusté oui/non »
(`oui` = base ajustée utilisée ou disponible ; voir ligne verdict).

Sortie : tableau une page (bras A/B/Δ : n, charge tardive, régime,
% ≥3/≥4 vb bruts et ajustés, pixel, DEVICE_LOST, sonde), lignes
Δ draw / Δ ms-par-draw / Δ gap, détail par manche, puis les 3 lignes
de conclusion au format VERDICT-VB (`vb : ≥3 vb`, `vb : ≥4 vb`,
`verdict : …`). Exit : 0 verdict rendu, 3 refus, 1 usage/IO.
Stdlib uniquement. Lecture seule, aucun run.
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import re
import subprocess
import sys
import tempfile

NA = "n/a"
ABBA = ("A1", "B1", "B2", "A2")
SIMPLE = ("A", "B")
SEED = 20261213
DEFAULT_REF = 1000.0
DEFAULT_MATCH_PCT = 10.0
MIN_POOL = 100
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
RE_DEVICE_LOST = re.compile(r"DEVICE\s+LOST|device lost", re.IGNORECASE)
RE_SONDE = re.compile(
    r"vblank sonde.*?flips\s*=\s*(\d+)\s+vblanks/flip\s*=\s*([0-9]+(?:\.[0-9]+)?)")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def fmt_pct(v, nd=1):
    return NA if v is None else ("%+.*f%%" % (nd, float(v)))


def fmt_ci(ci, nd=2):
    if not ci:
        return NA
    return "[%s ; %s]" % (fmt(ci[0], nd), fmt(ci[1], nd))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


# ------------------------------------------------------------------ imports

def _load_module(mod_name, filename):
    """Charge un outil source du même dossier (sinon ps3base2/scripts/)."""
    here = os.path.dirname(os.path.abspath(__file__))
    cands = [
        os.path.join(here, filename),
        os.path.join(here, "..", "ps3base2", "scripts", filename),
        os.path.join(here, "..", "scripts", filename),
        os.path.join(here, "..", "..", "ps3base2", "scripts", filename),
        os.path.join("/root/Dev/ps3/xbox-proof/scripts", filename),
    ]
    for path in cands:
        path = os.path.normpath(path)
        if not os.path.isfile(path):
            continue
        try:
            spec = importlib.util.spec_from_file_location(mod_name, path)
            if spec is None or spec.loader is None:
                continue
            mod = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(mod)
            return mod
        except Exception:
            continue
    return None


def find_capture_tool():
    here = os.path.dirname(os.path.abspath(__file__))
    env = os.environ.get("XBOX_CAPTURE_DIFF")
    cands = [env] if env else []
    cands += [
        os.path.join(here, "xbox-capture-diff.py"),
        "/root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py",
        os.path.join(here, "..", "ps3base2", "scripts", "xbox-capture-diff.py"),
        os.path.join(here, "..", "..", "ps3base2", "scripts", "xbox-capture-diff.py"),
        "/root/Dev/ps3/artifacts/xbox-tools/xbox-capture-diff.py",
    ]
    for p in cands:
        if p and os.path.isfile(os.path.normpath(p)):
            return os.path.normpath(p)
    return None


# --------------------------------------------------------------- résolution

def discover_legs(session):
    """[(nom, chemin)] des manches d'une session ABBA/AB ; [(nom, session)] sinon."""
    if not os.path.isdir(session):
        return []
    present = [n for n in ABBA if os.path.isdir(os.path.join(session, n))]
    if present:
        return [(n, os.path.join(session, n)) for n in ABBA]
    present = [n for n in SIMPLE if os.path.isdir(os.path.join(session, n))]
    if present:
        return [(n, os.path.join(session, n)) for n in SIMPLE]
    return [(os.path.basename(os.path.abspath(session)) or "manche", session)]


def arm_of(name):
    u = (name or "").upper()
    if u.startswith("A"):
        return "A"
    if u.startswith("B"):
        return "B"
    return None


# ------------------------------------------------------------- pixel / logs

def cap_pairs(leg_pairs):
    """[(nom, dirA, dirB)] zippés par suffixe de manche (A1/B1, A2/B2, A/B)."""
    out = []
    for (na, pa), (nb, pb) in leg_pairs:
        out.append(("%s/%s" % (na, nb), pa, pb))
    return out


def run_capture_pair(tool, dir_a, dir_b):
    """Verdicts par paire t0/t30/t60 via xbox-capture-diff.py --json --check."""
    fd, jpath = tempfile.mkstemp(prefix="verdict-all-", suffix=".json")
    os.close(fd)
    try:
        try:
            subprocess.run([sys.executable, tool, "--a", dir_a, "--b", dir_b,
                            "--json", jpath, "--check"],
                           capture_output=True, timeout=600)
        except Exception:
            return None
        if not os.path.isfile(jpath):
            return None
        try:
            with open(jpath, encoding="utf-8") as fh:
                data = json.load(fh)
        except Exception:
            return None
        pairs = []
        for p in data.get("pairs", []) or []:
            pairs.append({"label": p.get("label"), "verdict": p.get("verdict"),
                          "psnr": p.get("psnr"), "rmse": p.get("rmse"),
                          "diff_pct": p.get("diff_pct")})
        return {"overall": data.get("overall"), "pairs": pairs}
    finally:
        try:
            os.unlink(jpath)
        except OSError:
            pass


def pixel_control(session, legs_found, no_pixels):
    """Contrôle pixel A vs B : pire verdict des paires de manches."""
    if no_pixels:
        return {"overall": NA, "detail": [], "note": "contrôle pixel désactivé (--no-pixels)"}
    tool = find_capture_tool()
    if tool is None:
        return {"overall": NA, "detail": [], "note": "xbox-capture-diff.py introuvable : pixels n/a"}
    a_side = [(n, p) for n, p in legs_found if arm_of(n) == "A"]
    b_side = [(n, p) for n, p in legs_found if arm_of(n) == "B"]
    if not a_side or not b_side:
        return {"overall": NA, "detail": [], "note": "bras unique : pixels n/a"}
    detail, verdicts = [], []
    for name, pa, pb in cap_pairs(list(zip(a_side, b_side))):
        r = run_capture_pair(tool, pa, pb)
        if r is None or not r["pairs"]:
            detail.append({"paire": name, "verdict": NA, "pairs": []})
            verdicts.append(NA)
            continue
        detail.append({"paire": name, "verdict": r["overall"], "pairs": r["pairs"]})
        for p in r["pairs"]:
            verdicts.append(p["verdict"] or NA)
    if not detail:
        return {"overall": NA, "detail": [], "note": "aucune paire de captures : pixels n/a"}
    if any(v == "divergent" for v in verdicts):
        overall = "divergent"
    elif any(v == NA or v == "incomplet" for v in verdicts):
        overall = NA
    elif verdicts and all(v == "identique" for v in verdicts):
        overall = "identique"
    else:
        overall = "acceptable"
    return {"overall": overall, "detail": detail, "tool": tool}


def scan_arm_logs(legs_found):
    """DEVICE_LOST (compteur) + sonde vblank par bras (1er log candidat/bras)."""
    out = {"A": {"device_lost": 0, "device_lost_logs": [], "sonde_n": 0,
                 "sonde_flips": 0, "sonde_vb_sum": 0.0, "logs": []},
           "B": {"device_lost": 0, "device_lost_logs": [], "sonde_n": 0,
                 "sonde_flips": 0, "sonde_vb_sum": 0.0, "logs": []}}
    for name, path in legs_found:
        arm = arm_of(name)
        if arm is None or not os.path.isdir(path):
            continue
        log_path = None
        for cand in LOG_CANDIDATES:
            p = os.path.join(path, cand)
            if os.path.isfile(p):
                log_path = p
                break
        if log_path is None:
            continue
        out[arm]["logs"].append("%s:%s" % (name, os.path.basename(log_path)))
        try:
            fh = open(log_path, encoding="utf-8", errors="replace")
        except Exception:
            continue
        with fh:
            for line in fh:
                if RE_DEVICE_LOST.search(line):
                    out[arm]["device_lost"] += 1
                m = RE_SONDE.search(line)
                if m:
                    flips = int(m.group(1))
                    out[arm]["sonde_n"] += 1
                    out[arm]["sonde_flips"] += flips
                    out[arm]["sonde_vb_sum"] += flips * float(m.group(2))
    for arm in ("A", "B"):
        d = out[arm]
        d["sonde_moy"] = (d["sonde_vb_sum"] / d["sonde_flips"]
                          if d["sonde_flips"] else None)
        d["sonde"] = ("présente (n=%d, %.2f vb/flip)" % (d["sonde_n"], d["sonde_moy"])
                      if d["sonde_n"] else "absente")
    return out


# ------------------------------------------------------------------- Δ gap

def gap_pools(vbmod, legs_found, vb_legs):
    """Gaps fenêtrés (ms) poolés par bras depuis frames.bin GFRM1."""
    pools = {"A": [], "B": []}
    for name, path in legs_found:
        arm = arm_of(name)
        if arm is None:
            continue
        fpath = os.path.join(path, "frames.bin")
        if vbmod is None or not os.path.isfile(fpath):
            continue
        try:
            records, _info = vbmod.parse_frames_bin(fpath)
        except Exception:
            records = None
        if not records:
            continue
        win = (vb_legs.get(name) or {}).get("window")
        gaps = [g for (t, g, _dr, _nb) in records
                if win is None or win["lo"] <= t <= win["hi"]]
        pools[arm].extend(gaps)
    return pools


# ------------------------------------------------------------------ rapport

def build_report(session, ref, match_pct, no_pixels, n_boot):
    notes = []
    vbmod = _load_module("xbox_verdict_all_vbdist", "xbox-vb-dist.py")
    lamod = _load_module("xbox_verdict_all_loadadj", "xbox-load-adjusted.py")
    rdmod = _load_module("xbox_verdict_all_recorddelta", "xbox-record-delta.py")
    dcmod = _load_module("xbox_verdict_all_drawcost", "xbox-drawcost.py")
    rgmod = _load_module("xbox_verdict_all_regime", "xbox-regime-check.py")
    for label, mod in (("xbox-vb-dist", vbmod), ("xbox-load-adjusted", lamod),
                       ("xbox-record-delta", rdmod), ("xbox-drawcost", dcmod),
                       ("xbox-regime-check", rgmod)):
        if mod is None:
            notes.append("%s introuvable : composant n/a" % label)

    legs_found = discover_legs(session)
    if not legs_found:
        return {"tool": "xbox-verdict-all", "session": os.path.abspath(session),
                "verdict": "non concluant", "refus": "session illisible ou absente",
                "bras": {}, "notes": notes, "error": "session absente"}

    # --- vb bruts + appariement (xbox-vb-dist) -----------------------------
    vb_legs, pools, comp, matched = {}, {}, None, None
    if vbmod is not None:
        for name, path in legs_found:
            vb_legs[name] = vbmod.analyze_leg(path, "marche", "auto")
        names_a = [n for n, _p in legs_found if arm_of(n) == "A"]
        names_b = [n for n, _p in legs_found if arm_of(n) == "B"]
        if names_a and names_b:
            pools = {"A": vbmod.arm_pool(vb_legs, names_a),
                     "B": vbmod.arm_pool(vb_legs, names_b)}
            comp = vbmod.compare_arms(pools["A"], pools["B"])
            matched = vbmod.matched_compare(pools["A"], pools["B"], match_pct)
    bras = {}
    for arm in ("A", "B"):
        pool = pools.get(arm) if pools else None
        bras[arm] = {"legs_used": (pool or {}).get("legs_used", []),
                     "source": (pool or {}).get("source_id"),
                     "exact": (pool or {}).get("exact", False),
                     "dist": (pool or {}).get("dist")}

    # --- ajusté @référence (xbox-load-adjusted) ----------------------------
    adj_rep = None
    if lamod is not None:
        try:
            legs2, arm_legs2, mode2, _n = lamod.resolve_legs([session], None,
                                                              "marche", "auto")
            if legs2:
                adj_rep = lamod.build_report(legs2, arm_legs2, mode2, [session],
                                              ref, "marche", "auto")
        except Exception as exc:
            notes.append("xbox-load-adjusted en échec (%s) : ajustés n/a" % exc)
    adj = (adj_rep or {}).get("bras", {}) if adj_rep else {}
    slope3 = (adj_rep or {}).get("slope", {}).get("ge3_pts_per_draw") if adj_rep else None
    slope4 = (adj_rep or {}).get("slope", {}).get("ge4_pts_per_draw") if adj_rep else None
    adj_comp = (adj_rep or {}).get("comparaison") or {}

    # --- charge par bras + régime ------------------------------------------
    charge = {}
    for arm in ("A", "B"):
        pool_adj = adj.get(arm) or {}
        load_late = pool_adj.get("load_late")
        if load_late is None:
            # repli : charge tardive vb-dist (même grandeur pondérée)
            val, _nlate, _tot, _span, _inex = (None, 0, 0, False, 0)
            if vbmod is not None and bras[arm].get("legs_used"):
                val, _nlate, _tot, _span, _inex = vbmod.arm_late_draws(
                    vb_legs, bras[arm]["legs_used"])
            load_late = val
        charge[arm] = load_late
    regime = {}
    for arm in ("A", "B"):
        regime[arm] = rgmod.classify(charge[arm]) if rgmod is not None else NA

    # --- Δ draw (record-delta) + Δ ms/draw (drawcost) ----------------------
    delta_draw = {"delta": None, "ci95": None, "mean_a": None, "mean_b": None}
    if rdmod is not None:
        try:
            res = rdmod.build(("session", session), n_boot, 10, ())
            dd = res["deltas"]["draw"]
            delta_draw = {"delta": dd["delta_mean"], "ci95": dd["ci95_mean"],
                          "mean_a": dd["mean_A"], "mean_b": dd["mean_B"],
                          "n_a": res["arms"]["A"]["draw"]["n"],
                          "n_b": res["arms"]["B"]["draw"]["n"]}
        except Exception as exc:
            notes.append("xbox-record-delta en échec (%s) : Δ draw n/a" % exc)
    delta_cost = {"delta": None, "delta_pct": None, "ci95": None,
                  "mean_a": None, "mean_b": None, "verdict_cout": NA}
    if dcmod is not None:
        try:
            res = dcmod.build_session(session, n_boot, 10, ())
            dm = res["deltas"]["ms_per_draw"]
            delta_cost = {"delta": dm["delta"], "delta_pct": dm["delta_pct"],
                          "ci95": dm["ci95"], "mean_a": dm["mean_A"],
                          "mean_b": dm["mean_B"],
                          "verdict_cout": res.get("verdict_cout", NA)}
        except Exception as exc:
            notes.append("xbox-drawcost en échec (%s) : Δ ms/draw n/a" % exc)

    # --- Δ gap ---------------------------------------------------------------
    delta_gap = {"delta": None, "ci95": None, "mean_a": None, "mean_b": None}
    gpools = gap_pools(vbmod, legs_found, vb_legs)
    if gpools["A"] and gpools["B"]:
        ma = sum(gpools["A"]) / len(gpools["A"])
        mb = sum(gpools["B"]) / len(gpools["B"])
        ci = None
        if rdmod is not None:
            try:
                ci = rdmod.bootstrap_delta_ci(gpools["A"], gpools["B"],
                                              n_boot, SEED, 10, "mean")
            except Exception:
                ci = None
        delta_gap = {"delta": rnd(mb - ma), "ci95": ci,
                     "mean_a": rnd(ma), "mean_b": rnd(mb),
                     "n_a": len(gpools["A"]), "n_b": len(gpools["B"])}

    # --- pixel, DEVICE_LOST, sonde -----------------------------------------
    pixels = pixel_control(session, legs_found, no_pixels)
    arm_logs = scan_arm_logs(legs_found)

    # --- règle de décision ---------------------------------------------------
    refus = None
    base = None
    verdict = "indéterminée"
    src_ok = False
    src_raison = ""
    if comp is not None:
        src_ok = bool(comp.get("comparable"))
        src_raison = comp.get("raison") or ""
    elif vbmod is not None and pools.get("A") and pools.get("B"):
        src_ok, src_raison = vbmod.comparable(pools["A"], pools["B"])
    conclusive = ("amélioration", "neutre", "dégradation")
    matched_ok = bool(matched and matched.get("verdict") in conclusive)
    adjusted_ok = bool(adj_rep and adj_comp.get("comparable")
                       and slope3 is not None and slope4 is not None
                       and adj.get("A", {}).get("adj_ge3") is not None
                       and adj.get("B", {}).get("adj_ge3") is not None
                       and adj_rep.get("verdict") in conclusive)
    if not pools.get("A") or not pools.get("B") \
            or bras["A"]["dist"] is None or bras["B"]["dist"] is None:
        refus = "données vb manquantes (bras sans distribution exploitable)"
    elif not src_ok:
        refus = "sources vb différentes (%s)" % (src_raison or "incomparables")
    elif matched_ok:
        base = "apparié"
        verdict = matched["verdict"]
    elif adjusted_ok:
        brut_verdict = (comp or {}).get("verdict") if comp else None
        if brut_verdict in conclusive and brut_verdict != adj_rep["verdict"]:
            refus = ("discordance brut/ajusté sans appariement arbitre : "
                     "brut=%s, ajusté@%.0f=%s, appariement=%s — "
                     "extrapolation du modèle non concluante"
                     % (brut_verdict, ref, adj_rep["verdict"],
                        (matched or {}).get("raison")
                        or "appariement non concluant"))
        else:
            base = "ajusté"
            verdict = adj_rep["verdict"]
    else:
        m_raison = (matched or {}).get("raison") or "appariement draws impossible"
        a_raison = adj_comp.get("raison") or "pente/charge inestimable"
        refus = ("charge non appariable (%s) et ajustement impossible (%s)"
                 % (m_raison, a_raison))
    if refus:
        verdict = "non concluant"
        base = None
    ajusté = "oui" if (adjusted_ok or base == "ajusté") else "non"

    return {
        "tool": "xbox-verdict-all",
        "session": os.path.abspath(session),
        "reference_load": ref,
        "match_pct": match_pct,
        "verdict": verdict,
        "base": base,
        "ajuste": ajusté,
        "refus": refus,
        "charge": {"A": charge.get("A"), "B": charge.get("B")},
        "regime": {"A": regime.get("A"), "B": regime.get("B")},
        "bras": bras,
        "adj": adj,
        "comparaison_brut": comp,
        "appariement": ({k: matched.get(k) for k in
                         ("pct", "median_commune", "bande", "comparable",
                          "raison", "verdict", "couverture_min_pct",
                          "couverture_pool_pct", "diff", "diff_ge4")}
                        if matched else None),
        "comparaison_adj": adj_comp if adj_rep else None,
        "slope": {"ge3_pts_per_draw": slope3, "ge4_pts_per_draw": slope4,
                  "kind": (adj_rep or {}).get("slope", {}).get("kind")},
        "delta_draw": delta_draw,
        "delta_ms_per_draw": delta_cost,
        "delta_gap": delta_gap,
        "pixels": pixels,
        "device_lost": {a: arm_logs[a]["device_lost"] for a in ("A", "B")},
        "sonde": {a: {"etat": arm_logs[a]["sonde"], "n": arm_logs[a]["sonde_n"]}
                  for a in ("A", "B")},
        "legs": {n: {"label": (vb_legs.get(n) or {}).get("label", n),
                     "present": (vb_legs.get(n) or {}).get("present", False),
                     "source": (vb_legs.get(n) or {}).get("source"),
                     "window": (vb_legs.get(n) or {}).get("window"),
                     "late_draws": (vb_legs.get(n) or {}).get("late_draws"),
                     "dist": (vb_legs.get(n) or {}).get("dist"),
                     "hist_checks": (vb_legs.get(n) or {}).get("hist_checks", [])}
                 for n, _p in legs_found},
        "notes": notes,
    }


# --------------------------------------------------------------------- rendu

def _pct_cell(fr):
    if not fr or fr.get("pct") is None:
        return NA
    return "%.2f%% (%d/%d)" % (fr["pct"], fr["k"], fr["n"])


def _delta_txt(diff):
    if diff is None:
        return "refusé"
    return "%s pts IC95 %s" % (fmt_signed(diff.get("delta_pct"), 1),
                              fmt_ci(diff.get("ic95_pct"), 1))


def _src_tag(bras_arm):
    if bras_arm is None or bras_arm.get("dist") is None:
        return "source=n/a"
    return "source=estimée" if not bras_arm.get("exact") \
        else "source=%s" % (bras_arm.get("source") or "exacte")


def _hist_txt(leg):
    checks = (leg or {}).get("hist_checks") or []
    if not checks:
        return "hist_* n/a"
    ok = sum(1 for c in checks if c.get("conforme"))
    inconnu = sum(1 for c in checks if c.get("scope") == "périmètre inconnu")
    return "hist_* conforme %d/%d%s" % (ok, len(checks),
                                        " (+%d périmètre inconnu)" % inconnu if inconnu else "")


def render_text(rep):
    ref = rep["reference_load"]
    bras, adj = rep["bras"], rep["adj"]
    charge, regime = rep["charge"], rep["regime"]
    da = (bras.get("A") or {}).get("dist")
    db = (bras.get("B") or {}).get("dist")
    aa = adj.get("A") or {}
    ab = adj.get("B") or {}
    comp = rep.get("comparaison_brut") or {}
    matched = rep.get("appariement") or {}
    adj_comp = rep.get("comparaison_adj") or {}
    lines = []
    lines.append("xbox-verdict-all — %s (référence %.0f draws/img, appariement ±%s %%)"
                 % ((os.path.basename(rep["session"].rstrip("/")) or rep["session"]),
                    ref, fmt(rep["match_pct"], 0)))
    lines.append("| bras | n | charge tardive | régime | ≥3 vb brut | ≥3 vb adj@%.0f | ≥4 vb brut | ≥4 vb adj@%.0f |"
                 % (ref, ref))
    lines.append("|---|---:|---:|---|---:|---:|---:|---:|")
    for arm, dist, ad, ch, rg in (("A", da, aa, charge.get("A"), regime.get("A")),
                                  ("B", db, ab, charge.get("B"), regime.get("B"))):
        n = dist["n"] if dist else NA
        lines.append("| %s | %s | %s | %s | %s | %s | %s | %s |"
                     % (arm, n, fmt(ch, 0), rg or NA,
                        _pct_cell((dist or {}).get("ge3vb")),
                        (("%.2f%%" % ad["adj_ge3"]) if ad.get("adj_ge3") is not None else NA),
                        _pct_cell((dist or {}).get("ge4vb")),
                        (("%.2f%%" % ad["adj_ge4"]) if ad.get("adj_ge4") is not None else NA)))
    d3b, d4b = comp.get("diff"), comp.get("diff_ge4")
    lines.append("| Δ B−A | %s/%s | %s | %s/%s | Δ %s | Δ %s | Δ %s | Δ %s |"
                 % (da["n"] if da else NA, db["n"] if db else NA,
                    fmt(charge.get("B"), 0), regime.get("A") or NA, regime.get("B") or NA,
                    _delta_txt(d3b), fmt_signed(adj_comp.get("delta_adj_ge3"), 1) + " pts",
                    _delta_txt(d4b), fmt_signed(adj_comp.get("delta_adj_ge4"), 1) + " pts"))
    dd = rep["delta_draw"]
    dc = rep["delta_ms_per_draw"]
    dg = rep["delta_gap"]
    lines.append("Δ draw = %s ms/image (IC95 %s) ; Δ ms/draw = %s ms/draw (%s, IC95 %s, verdict coût %s) ; Δ gap = %s ms (IC95 %s)"
                 % (fmt_signed(dd.get("delta"), 3), fmt_ci(dd.get("ci95"), 2),
                    fmt_signed(dc.get("delta"), 5), fmt_pct(dc.get("delta_pct")),
                    fmt_ci(dc.get("ci95"), 5), dc.get("verdict_cout") or NA,
                    fmt_signed(dg.get("delta"), 3), fmt_ci(dg.get("ci95"), 2)))
    px = rep["pixels"]
    px_txt = px["overall"]
    if px["overall"] not in (NA, "identique", "acceptable") or px.get("detail"):
        parts = []
        for d in px.get("detail", []):
            lab = "/".join("%s=%s" % (p.get("label"), p.get("verdict")) for p in d.get("pairs", []))
            parts.append("%s (%s)" % (d.get("paire"), lab or d.get("verdict")))
        if parts:
            px_txt += " [%s]" % "; ".join(parts)
    elif px.get("note"):
        px_txt += " (%s)" % px["note"]
    lines.append("pixel : %s ; DEVICE_LOST A=%s B=%s ; sonde A=%s, B=%s"
                 % (px_txt, rep["device_lost"].get("A"), rep["device_lost"].get("B"),
                    (rep["sonde"].get("A") or {}).get("etat"),
                    (rep["sonde"].get("B") or {}).get("etat")))
    leg_parts = []
    for name, leg in rep["legs"].items():
        dist = leg.get("dist")
        lad = (leg.get("late_draws") or {}).get("draws_per_image_tardif")
        leg_parts.append("%s charge=%s ≥3=%s ≥4=%s %s"
                         % (name, fmt(lad, 0), _pct_cell((dist or {}).get("ge3vb")),
                            _pct_cell((dist or {}).get("ge4vb")), _hist_txt(leg)))
    lines.append("manches : " + " ; ".join(leg_parts))
    lines.append("charge A/B=%s/%s draws/img ; ajusté %s ([%s vs %s])"
                 % (fmt(charge.get("A"), 0), fmt(charge.get("B"), 0), rep["ajuste"],
                    _src_tag(bras.get("A")), _src_tag(bras.get("B"))))

    # ---- 3 lignes de conclusion (format VERDICT-VB + charge/ajusté) --------
    diff3 = matched.get("diff") if rep["base"] == "apparié" else d3b
    diff4 = matched.get("diff_ge4") if rep["base"] == "apparié" else d4b
    if rep["base"] == "ajusté":
        d3_txt = "%s pts IC95 %s (ajusté@%.0f)" % (
            fmt_signed(adj_comp.get("delta_adj_ge3"), 1),
            fmt_ci(adj_comp.get("delta_adj_ge3_ic95"), 1), ref)
        d4_txt = "%s pts IC95 %s (ajusté@%.0f)" % (
            fmt_signed(adj_comp.get("delta_adj_ge4"), 1),
            fmt_ci(adj_comp.get("delta_adj_ge4_ic95"), 1), ref)
    elif rep["refus"]:
        d3_txt = "refusé (Δ brut %s)" % _delta_txt(d3b)
        d4_txt = "refusé (Δ brut %s)" % _delta_txt(d4b)
    else:
        d3_txt, d4_txt = _delta_txt(diff3), _delta_txt(diff4)
    lines.append("vb : ≥3 vb A=%s vs B=%s — Δ=%s [%s vs %s] ; charge A/B=%s/%s draws/img ; ajusté %s"
                 % (_pct_cell((da or {}).get("ge3vb")), _pct_cell((db or {}).get("ge3vb")),
                    d3_txt, _src_tag(bras.get("A")), _src_tag(bras.get("B")),
                    fmt(charge.get("A"), 0), fmt(charge.get("B"), 0), rep["ajuste"]))
    lines.append("vb : ≥4 vb A=%s vs B=%s — Δ=%s [%s vs %s] ; charge A/B=%s/%s draws/img ; ajusté %s"
                 % (_pct_cell((da or {}).get("ge4vb")), _pct_cell((db or {}).get("ge4vb")),
                    d4_txt, _src_tag(bras.get("A")), _src_tag(bras.get("B")),
                    fmt(charge.get("A"), 0), fmt(charge.get("B"), 0), rep["ajuste"]))
    if rep["refus"]:
        lines.append("verdict : non concluant — %s ; charge A/B=%s/%s draws/img ; ajusté %s — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme objectif atteint"
                     % (rep["refus"], fmt(charge.get("A"), 0), fmt(charge.get("B"), 0),
                        rep["ajuste"]))
    else:
        base_txt = ("sur Δ apparié ±%s %%" % fmt(rep["match_pct"], 0)
                    if rep["base"] == "apparié" else "sur Δ ajusté@%.0f" % ref)
        lines.append("verdict : %s (%s) — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme objectif atteint"
                     % (rep["verdict"], base_txt))
    for note in rep["notes"]:
        lines.append("note : " + note)
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Rapport verdict consolidé : vb bruts/ajustés, Δ draw, "
                    "Δ ms/draw, Δ gap, pixel, DEVICE_LOST, sonde (aucun run).")
    ap.add_argument("session", help="dossier de session (A1/B1/B2/A2 ou A/B)")
    ap.add_argument("--reference-load", type=float, default=DEFAULT_REF,
                    help="charge de référence draws/image (défaut 1000)")
    ap.add_argument("--match-pct", type=float, default=DEFAULT_MATCH_PCT,
                    help="bande d'appariement draws ±P %% (défaut 10)")
    ap.add_argument("--no-pixels", action="store_true",
                    help="sauter le contrôle pixel (xbox-capture-diff)")
    ap.add_argument("--bootstrap", type=int, default=2000,
                    help="itérations bootstrap Δ draw/Δ ms-draw/Δ gap (défaut 2000)")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)
    if not os.path.isdir(args.session):
        print("erreur : session absente : %s" % args.session, file=sys.stderr)
        return 1
    try:
        rep = build_report(args.session, args.reference_load, args.match_pct,
                           args.no_pixels, max(0, args.bootstrap))
    except Exception as exc:  # jamais de traceback
        err = {"tool": "xbox-verdict-all", "verdict": "non concluant",
               "refus": "erreur interne", "erreur": "%s : %s" % (type(exc).__name__, exc)}
        print(json.dumps(err, ensure_ascii=False, indent=2) if args.json
              else "verdict : non concluant — erreur interne (%s)" % err["erreur"])
        return 3
    print(json.dumps(rep, indent=2, ensure_ascii=False) if args.json
          else render_text(rep))
    return 0 if rep.get("verdict") in ("amélioration", "neutre", "dégradation") else 3


if __name__ == "__main__":
    sys.exit(main())
