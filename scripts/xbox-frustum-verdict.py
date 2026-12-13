#!/usr/bin/env python3
"""Verdict du levier frustumcull — compteurs log `frustumcull:` par fenêtre.

Usage :
  xbox-frustum-verdict.py SESSION [--arms DIR_A DIR_B] [--expected on|off]
                                [--reference-load N] [--json]
                                [--bootstrap N] [--exclude NOM ...]
  xbox-frustum-verdict.py --log LOG1 [LOG2 ...] | --arms LOG_A LOG_B
                                [--leg NAME] [--json] [--short]

SESSION contient A1/ B1/ B2/ A2/ (ABBA), A/ B/, ou un bras unique
dossier de manche. Le compteur est émis par `fcull_dump_and_reset()`
(rsx_renderer.cpp, `present()`) toutes les 60 presents quand
`PS3BASE_FRUSTUMCULL=1`, puis réinitialisé : une ligne = une fenêtre
de 60 presents :

  frustumcull: tested=N skipped=N skipped_state=N vp_nonaffine=N us=N \
      planes=x+:.. x-:.. y+:.. y-:.. z+:.. z-:..
  tested       = draws ayant franchi le test bbox (gardes état/VP non
                 affine exclus — voir ci-dessous)
  skipped      = draws rejetés (tous sommets indexés hors même plan)
  skipped_state= gardes d'état bloquantes (jamais cullés)
  vp_nonaffine = slot position non reconnu affine (jamais cullés)
  us           = coût CPU du test seul (µs, ticks autour de la boucle)
  planes       = détail des rejets par plan

Par bras et par fenêtre (une ligne log) : `skipped/tested` (%) ,
`skipped_state`, `vp_nonaffine`, `us/tested` (coût du test par draw
testé, µs) et le coût total `us` converti en ms/image
(`us/1000/60` — 60 presents par fenêtre, pas le compte frames.bin).
Agrégats par bras (pool de toutes les fenêtres des manches du bras) :
`skipped/tested` poolé, `us/tested` poolé, `ms/image` poolé,
nombre de fenêtres à `skipped/tested ≥ 10 %` (critère levier actif) et
à `< 5 %`.

Verdict (le premier qui s'applique, dans cet ordre) :
  `invalide`        — bras « on » (--expected on, défaut) sans donnée
                      frustumcull exploitable : aucune ligne, ou
                      `tested=0` partout (sentinelle/env non pris) ;
                      ou bras « off » avec des lignes `tested>0`
                      (variable résiduelle). Aucun `frustumcull:` sur
                      les logs archivés pré-levier → invalide attendu.
  `coût prohibitif` — `us/tested` poolé > 1 µs/draw testé.
  `levier actif`    — `skipped/tested` ≥ 10 % sur ≥3 fenêtres du bras on.
  `inactif`         — `skipped/tested` poolé < 5 %.
  sinon `non concluant` (entre 5 % et 10 %, ou <3 fenêtres à ≥10 %).

Comparaison ON vs OFF (`% ≥3 vb`/`% ≥4 vb` ajustés à charge fixée et
`Δ draw ms`) : déléguée telle quelle aux outils existants du même
dossier (sinon `ps3base2/scripts/`, `../scripts/`, `xbox-proof/scripts/`),
importés en module — aucun calcul réimplémenté :
  - `xbox-load-adjusted.py` : `resolve_legs` + `build_report` → bras
    `adj_ge3`/`adj_ge4` (+ IC95, pente, comparaison Δ B−A) ;
  - `xbox-record-delta.py` : `build(("session", SESSION), …)` →
    `deltas["draw"]` (Δ moyen/médiane ms/image, IC95).
--arms DIR_A DIR_B : mode session remplacé par deux manches choisies
(bras A OFF puis B ON par convention, `Δ = B − A`) ; `--expected on`
s'applique au bras B (défaut), `off` au bras A. `--exclude NOM`
(répétable) écarte une manche du pool compteurs (elle reste tracée).

Sortie texte : par fenêtre (manche, t, compteurs bruts, %), par bras
(agrégats + verdict), puis comparaison ON vs OFF. `--json` : même
contenu structuré (`windows`, `bras`, `verdict`, `comparaison`,
`adjusted`, `delta_draw`, `lines`).

Critère de fenêtre de marche : les lignes `frustumcull:` ne portent
pas d'horloge de log commune aux images — le verdict compteurs
ne filtre pas en temps (toutes les fenêtres des manches retenues,
signalé) ; l'ajusté vb et le Δ draw filtrent `ly-` +5,2 → +62,2 s
comme les outils appelés. `--window marche|all` (défaut `all`) est
transmis à l'ajusté ; le Δ draw garde sa fenêtre ly- (repli span).

Tolérant : tout absent/corrompu → `n/a`, jamais de traceback.
Stdlib uniquement. Lecture seule, aucun run.
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import re
import sys

NA = "n/a"
ABBA = ("A1", "B1", "B2", "A2")
SIMPLE = ("A", "B")
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
PRESENTS_PER_WINDOW = 60  # dump toutes les 60 presents (fcull_dump_and_reset)

SEUIL_ACTIF_PCT = 10.0     # skipped/tested ≥ 10 % → levier actif…
MIN_FENETRES_ACTIF = 3     # …sur ≥3 fenêtres
SEUIL_INACTIF_PCT = 5.0    # skipped/tested poolé < 5 % → inactif
SEUIL_COUT_MAX_US = 1.0    # us/tested poolé > 1 µs → coût prohibitif
DEFAULT_REF = 1000.0

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_FC = re.compile(
    r"frustumcull:\s*tested=(\d+)\s+skipped=(\d+)\s+skipped_state=(\d+)\s+"
    r"vp_nonaffine=(\d+)\s+us=(\d+)\s*"
    r"planes=x\+:(\d+)\s+x-:(\d+)\s+y\+:(\d+)\s+y-:(\d+)\s+z\+:(\d+)\s+z-:(\d+)")
RE_FC_PARTIEL = re.compile(r"frustumcull:\s*tested=")
FIELDS = ("tested", "skipped", "skipped_state", "vp_nonaffine", "us")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


# ------------------------------------------------------------------ imports

def _load_module(mod_name, filename):
    """Charge un outil source du même dossier (sinon emplacements habituels)."""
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


# -------------------------------------------------------------------- lignes

def scan_frustum(path):
    """Fenêtres frustumcull d'un log : [(t|None, compteurs)], nb lignes partielles.

    Compteurs entiers par fenêtre (dump + reset) ; une ligne partielle
    (tronquée) est comptée et ignorée, jamais complétée.
    """
    rows, partiales = [], 0
    if not path or not os.path.isfile(path):
        return rows, partiales
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return rows, partiales
    with fh:
        for line in fh:
            if "frustumcull:" not in line:
                continue
            m = RE_FC.search(line)
            if not m:
                if RE_FC_PARTIEL.search(line):
                    partiales += 1
                continue
            ts = RE_TS.match(line)
            rows.append((float(ts.group(1)) if ts else None, {
                "tested": int(m.group(1)), "skipped": int(m.group(2)),
                "skipped_state": int(m.group(3)),
                "vp_nonaffine": int(m.group(4)), "us": int(m.group(5)),
                "planes": {"x+": int(m.group(6)), "x-": int(m.group(7)),
                           "y+": int(m.group(8)), "y-": int(m.group(9)),
                           "z+": int(m.group(10)), "z-": int(m.group(11))}}))
    return rows, partiales


def window_metrics(comp):
    """Métriques dérivées d'une fenêtre (tested=0 → ratios n/a)."""
    tested = comp["tested"]
    skipped_pct = (100.0 * comp["skipped"] / tested) if tested else None
    us_per_tested = (comp["us"] / float(tested)) if tested else None
    return {"tested": tested, "skipped": comp["skipped"],
            "skipped_state": comp["skipped_state"],
            "vp_nonaffine": comp["vp_nonaffine"], "us": comp["us"],
            "skipped_pct": rnd(skipped_pct, 4) if skipped_pct is not None else None,
            "us_per_tested": rnd(us_per_tested, 4) if us_per_tested is not None else None,
            "us_ms_per_image": rnd(comp["us"] / 1000.0 / PRESENTS_PER_WINDOW, 4),
            "planes": comp["planes"]}


def pool_windows(windows):
    """Agrégat d'un bras (pool des fenêtres) + compteurs de verdict."""
    tot = {k: sum(w[k] for w in windows) for k in FIELDS}
    tested = tot["tested"]
    skipped_pct = (100.0 * tot["skipped"] / tested) if tested else None
    us_per_tested = (tot["us"] / float(tested)) if tested else None
    actives = sum(1 for w in windows
                  if w["skipped_pct"] is not None and w["skipped_pct"] >= SEUIL_ACTIF_PCT)
    faibles = sum(1 for w in windows
                  if w["skipped_pct"] is not None and w["skipped_pct"] < SEUIL_INACTIF_PCT)
    return {"fenetres": len(windows), "tested": tested,
            "skipped": tot["skipped"], "skipped_state": tot["skipped_state"],
            "vp_nonaffine": tot["vp_nonaffine"], "us": tot["us"],
            "skipped_pct": rnd(skipped_pct, 4) if skipped_pct is not None else None,
            "us_per_tested": rnd(us_per_tested, 4) if us_per_tested is not None else None,
            "us_ms_per_image": (rnd(tot["us"] / 1000.0
                                     / (PRESENTS_PER_WINDOW * len(windows)), 4)
                                if windows else None),
            "fenetres_actives": actives, "fenetres_faibles": faibles,
            "planes": {p: sum(w["planes"].get(p, 0) for w in windows)
                       for p in ("x+", "x-", "y+", "y-", "z+", "z-")}}


def arm_verdict(pool, attendu):
    """Verdict d'un bras selon `attendu` ('on' défaut, 'off') ; cf. docstring."""
    atteint = pool is not None and pool["tested"] > 0 and pool["fenetres"] > 0
    if attendu == "off":
        if atteint:
            return "invalide", ("lignes frustumcull: présentes sur un bras OFF "
                                "(variable résiduelle, tested=%d)" % pool["tested"])
        return "off (conforme)", "aucun compteur frustumcull: sur le bras OFF"
    # attendu == "on"
    if not atteint:
        return "invalide", ("aucune fenêtre frustumcull: exploitable "
                            "(tested=0 ou aucune ligne : sentinelle/env non pris)")
    if pool["us_per_tested"] is not None and pool["us_per_tested"] > SEUIL_COUT_MAX_US:
        return "coût prohibitif", ("us/tested poolé %.3f µs > %.1f µs"
                                   % (pool["us_per_tested"], SEUIL_COUT_MAX_US))
    if (pool["fenetres_actives"] >= MIN_FENETRES_ACTIF
            and pool["skipped_pct"] is not None
            and pool["skipped_pct"] >= SEUIL_ACTIF_PCT):
        return ("levier actif",
                ("skipped/tested poolé %.2f %% ≥ %.0f %% sur %d fenêtres "
                 "≥ %.0f %% (min %d)" % (pool["skipped_pct"], SEUIL_ACTIF_PCT,
                                         pool["fenetres_actives"], SEUIL_ACTIF_PCT,
                                         MIN_FENETRES_ACTIF)))
    if pool["skipped_pct"] is not None and pool["skipped_pct"] < SEUIL_INACTIF_PCT:
        return ("inactif",
                ("skipped/tested poolé %.2f %% < %.0f %% (%d fenêtres < %.0f %%)"
                 % (pool["skipped_pct"], SEUIL_INACTIF_PCT, pool["fenetres_faibles"],
                    SEUIL_INACTIF_PCT)))
    raison = ("skipped/tested poolé %s %% entre %.0f %% et %.0f %% ou "
              "%d fenêtre(s) ≥ %.0f %% < %d requises"
              % (fmt(pool["skipped_pct"], 2), SEUIL_INACTIF_PCT, SEUIL_ACTIF_PCT,
                 pool["fenetres_actives"], SEUIL_ACTIF_PCT, MIN_FENETRES_ACTIF))
    return "non concluant", raison


# -------------------------------------------------------------- résolution

def discover_legs(session):
    """[(nom, chemin)] des manches d'une session ABBA/AB, sinon la manche elle-même."""
    if not session or not os.path.isdir(session):
        return []
    present = [n for n in ABBA if os.path.isdir(os.path.join(session, n))]
    if present:
        return [(n, os.path.join(session, n)) for n in ABBA]
    present = [n for n in SIMPLE if os.path.isdir(os.path.join(session, n))]
    if present:
        return [(n, os.path.join(session, n)) for n in SIMPLE]
    return [(os.path.basename(os.path.abspath(session)) or "manche",
             os.path.abspath(session))]


def arm_of(name):
    u = (name or "").upper()
    if u.startswith("A"):
        return "A"
    if u.startswith("B"):
        return "B"
    return None


def leg_log_windows(legdir):
    """Fenêtres frustumcull d'une manche (1er log candidat contenant des lignes).

    (fenêtres, notes, chemins nus) ; fenêtres = [(t|None, compteurs)].
    """
    notes, sources = [], []
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if not os.path.isfile(p):
            continue
        rows, partiales = scan_frustum(p)
        if partiales:
            notes.append("%s : %d ligne(s) frustumcull: partielle(s) ignorée(s)"
                         % (name, partiales))
        if rows:
            sources.append(name)
            if len(sources) == 1:
                first = rows
            else:
                notes.append("%s contient aussi %d fenêtre(s) : seule %s "
                             "est lue (pas de double compte)" % (name, len(rows), sources[0]))
    if not sources:
        return [], notes, []
    return first, notes, sources


# ---------------------------------------------------------------- comparais.

def comparison(rep_session, n_iter, ref, window_kind, notes):
    """% ajustés (xbox-load-adjusted) + Δ draw (xbox-record-delta), importés tels quels."""
    out = {"adjusted": None, "delta_draw": None, "tools": {}}
    lamod = _load_module("xbox_frustum_verdict_loadadj", "xbox-load-adjusted.py")
    if lamod is None:
        notes.append("xbox-load-adjusted introuvable : ajustés n/a")
    else:
        try:
            legs, arm_legs, mode, _n = lamod.resolve_legs([rep_session], None,
                                                          window_kind, "auto")
            if legs:
                adj = lamod.build_report(legs, arm_legs, mode, [rep_session],
                                         ref, window_kind, "auto")
                out["adjusted"] = adj
                out["tools"]["xbox-load-adjusted"] = "resolve_legs+build_report"
        except Exception as exc:
            notes.append("xbox-load-adjusted en échec (%s) : ajustés n/a" % exc)
    rdmod = _load_module("xbox_frustum_verdict_recorddelta", "xbox-record-delta.py")
    if rdmod is None:
        notes.append("xbox-record-delta introuvable : Δ draw n/a")
    else:
        try:
            res = rdmod.build(("session", rep_session), n_iter, 10, ())
            dd = res["deltas"]["draw"]
            out["delta_draw"] = {"delta_mean": dd["delta_mean"],
                                 "delta_median": dd["delta_median"],
                                 "delta_mean_pct": dd["delta_mean_pct"],
                                 "ci95_mean": dd["ci95_mean"],
                                 "ci95_median": dd["ci95_median"],
                                 "mean_A": dd["mean_A"], "mean_B": dd["mean_B"],
                                 "n_A": res["arms"]["A"]["draw"]["n"],
                                 "n_B": res["arms"]["B"]["draw"]["n"]}
            out["tools"]["xbox-record-delta"] = "build(session)"
        except Exception as exc:
            notes.append("xbox-record-delta en échec (%s) : Δ draw n/a" % exc)
    return out


def adjusted_lines(adj_rep, ref):
    """Lignes ON vs OFF : % ≥3/≥4 vb ajustés à charge fixée (délai d'import)."""
    if not adj_rep:
        return ["ajustés ≥3 vb / ≥4 vb @%s : n/a (xbox-load-adjusted indisponible "
                "ou sans manche exploitable)" % fmt(ref, 0)]
    bras = adj_rep.get("bras") or {}
    comp = adj_rep.get("comparaison") or {}
    lines = []
    for arm in sorted(bras):
        b = bras[arm] or {}
        lines.append("bras %s ajusté@%s : ≥3 vb %s %% [IC95 %s] ; ≥4 vb %s %% [IC95 %s] "
                     "(charge tardive %s draws/img, brut ≥3 %s %% / ≥4 %s %%, n=%s)"
                     % (arm, fmt(ref, 0), fmt(b.get("adj_ge3"), 2),
                        _ci(b.get("adj_ge3_ic95")), fmt(b.get("adj_ge4"), 2),
                        _ci(b.get("adj_ge4_ic95")), fmt(b.get("load_late"), 0),
                        fmt(b.get("pct_ge3_brut"), 2), fmt(b.get("pct_ge4_brut"), 2),
                        b.get("n") if b.get("n") is not None else NA))
    if comp.get("comparable"):
        lines.append("Δ ajusté@%s B−A : ≥3 vb %s pts IC95 %s ; ≥4 vb %s pts IC95 %s "
                     "(pente %s pts/100 draws, %s)"
                     % (fmt(ref, 0), fmt_signed(comp.get("delta_adj_ge3"), 2),
                        _ci(comp.get("delta_adj_ge3_ic95")),
                        fmt_signed(comp.get("delta_adj_ge4"), 2),
                        _ci(comp.get("delta_adj_ge4_ic95")),
                        fmt((adj_rep.get("slope") or {}).get("ge3_pts_per_100_draws"), 3),
                        (adj_rep.get("slope") or {}).get("kind", NA)))
    elif comp.get("raison"):
        lines.append("Δ ajusté refusé : %s" % comp["raison"])
    else:
        lines.append("Δ ajusté %s : Δ refusé (comparaison indisponible)" % NA)
    return lines


def _ci(ci):
    if not ci or len(ci) != 2:
        return NA
    return "[%s ; %s]" % (fmt(ci[0], 2), fmt(ci[1], 2))


def delta_draw_lines(dd):
    if not dd or dd.get("delta_mean") is None:
        return ["Δ draw ms : n/a (xbox-record-delta indisponible ou sans draw exploitable)"]
    return ["Δ draw B−A : %s ms/image (%s%%) IC95 moy %s (médiane Δ %s ms, IC95 %s) — "
            "A %s ms (n=%s) vs B %s ms (n=%s)"
            % (fmt_signed(dd.get("delta_mean"), 3), fmt_signed(dd.get("delta_mean_pct"), 1),
               _ci(dd.get("ci95_mean")), fmt_signed(dd.get("delta_median"), 3),
               _ci(dd.get("ci95_median")), fmt(dd.get("mean_A"), 3),
               dd.get("n_A") if dd.get("n_A") is not None else NA,
               fmt(dd.get("mean_B"), 3),
               dd.get("n_B") if dd.get("n_B") is not None else NA)]


# ------------------------------------------------------------------ rapport

def build_session_report(session, arms_dirs, expected_on, ref, window_kind,
                         n_iter, exclude):
    """Rapport complet d'une session (monomode) ; arms_dirs = (A, B) ou None."""
    notes, issues = [], []
    if arms_dirs:
        legs_found = [(os.path.basename(os.path.abspath(arms_dirs[0])) or "A",
                       os.path.abspath(arms_dirs[0])),
                      (os.path.basename(os.path.abspath(arms_dirs[1])) or "B",
                       os.path.abspath(arms_dirs[1]))]
        mode_txt = "arms (%s vs %s)" % (legs_found[0][0], legs_found[1][0])
        cmp_session = None
    else:
        legs_found = discover_legs(session)
        mode_txt = "session %s" % (os.path.basename(os.path.abspath(session))
                                   if session else NA)
        cmp_session = session
    excluded = [n for n, _p in legs_found if n in exclude]
    pools, bras_names = {}, {}
    leg_rows = []
    for name, path in legs_found:
        arm = arm_of(name)
        if arms_dirs:
            arm = "A" if name == legs_found[0][0] else "B"
        if arm is None or not os.path.isdir(path):
            if not os.path.isdir(path):
                issues.append("%s absente (%s)" % (name, path))
            leg_rows.append({"leg": name, "arm": arm, "path": path,
                             "present": False, "windows": [], "notes": [],
                             "exclue": name in exclude})
            continue
        rows, lnotes, sources = leg_log_windows(path)
        wins = [window_metrics(c) for _t, c in rows]
        rec = {"leg": name, "arm": arm, "path": path, "present": True,
               "windows": [{"t": _t, **window_metrics(c)} for _t, c in rows],
               "notes": lnotes, "sources": sources,
               "exclue": name in exclude, "n_windows": len(wins)}
        leg_rows.append(rec)
        if name not in exclude:
            pools.setdefault(arm, []).extend(wins)
            bras_names.setdefault(arm, []).append(name)
        if not wins:
            presents = [c for c in LOG_CANDIDATES
                        if os.path.isfile(os.path.join(path, c))]
            notes.append("%s : aucun compteur frustumcull: (%s)"
                         % (name, ", ".join(presents) if presents
                            else "aucun log candidat présent"))
    if arms_dirs:
        for idx, arm in enumerate(("A", "B")):
            tire = "ON" if (arm == "B") != (expected_on == "off") else "OFF"
            pools.setdefault(arm, [])
            bras_names.setdefault(arm, [legs_found[idx][0]])
    bras = {}
    for arm in ("A", "B"):
        if arm not in pools:
            continue
        # bras ON attendu : B par défaut (--expected on), A avec --expected off
        attendu = "on" if (arm == "B") == (expected_on == "on") else "off"
        pool = pool_windows(pools[arm])
        verdict, raison = arm_verdict(pool, attendu)
        bras[arm] = {"attendu": attendu, "manches": bras_names.get(arm, []),
                     "pool": pool, "verdict": verdict, "raison": raison}
    verdict_global = None
    notes_txt = []
    # verdict d'ensemble : le bras ON (B défaut) tranche
    on_arm = "B" if expected_on == "on" else "A"
    if on_arm in bras:
        verdict_global = bras[on_arm]["verdict"]
    else:
        notes_txt.append("bras ON (%s) sans manche : verdict %s" % (on_arm, NA))
    comp = {"adjusted": None, "delta_draw": None, "tools": {}}
    if cmp_session and not arms_dirs:
        comp = comparison(cmp_session, n_iter, ref, window_kind, notes)
        for lbl, rep in (("xbox-load-adjusted", comp.get("adjusted")),
                         ("xbox-record-delta", comp.get("delta_draw"))):
            if rep is None:
                pass
    elif arms_dirs:
        notes.append("mode --arms : comparaison ON vs OFF déléguée au mode "
                     "session (relancer avec la session parente) ; "
                     "compteurs seuls ci-dessous")
    return {"mode": mode_txt, "legs": leg_rows, "bras": bras,
            "verdict": verdict_global, "comparison": comp,
            "notes": notes + notes_txt, "issues": issues,
            "excluded": excluded, "expected_on": expected_on,
            "reference_load": ref, "window_kind": window_kind,
            "cmp_session": cmp_session}


def build_logs_report(logs, legs_names, expected_on):
    """Rapport sur logs nus (pas de session : comparaison ON/OFF n/a)."""
    legs_rows, pools = [], {"A": [], "B": []}
    bras_names = {"A": [], "B": []}
    for i, path in enumerate(logs):
        name = (legs_names[i] if i < len(legs_names)
                else os.path.basename(path) or "log%d" % (i + 1))
        arm = arm_of(name) or ("B" if i == 1 else "A")
        if arm_of(name) is None:
            name = "%s:%s" % (arm, name)
        rows, partiales = scan_frustum(path)
        wins = [window_metrics(c) for _t, c in rows]
        rec = {"leg": name, "arm": arm, "path": path,
               "present": os.path.isfile(path),
               "windows": [{"t": _t, **window_metrics(c)} for _t, c in rows],
               "notes": (["%d ligne(s) frustumcull: partielle(s) ignorée(s)"
                          % partiales] if partiales else []),
               "exclue": False, "n_windows": len(wins)}
        legs_rows.append(rec)
        pools[arm].extend(wins)
        bras_names[arm].append(name)
    bras = {}
    for arm in ("A", "B"):
        if not bras_names[arm]:
            continue
        attendu = "on" if (arm == "B") == (expected_on == "on") else "off"
        pool = pool_windows(pools[arm])
        verdict, raison = arm_verdict(pool, attendu)
        bras[arm] = {"attendu": attendu, "manches": bras_names[arm],
                     "pool": pool, "verdict": verdict, "raison": raison}
    on_arm = "B" if expected_on == "on" else "A"
    verdict_global = bras[on_arm]["verdict"] if on_arm in bras else None
    return {"mode": "logs (%d)" % len(logs), "legs": legs_rows, "bras": bras,
            "verdict": verdict_global,
            "comparison": {"adjusted": None, "delta_draw": None, "tools": {}},
            "notes": ["logs nus : comparaison ON vs OFF (% ≥3/≥4 vb ajustés, "
                      "Δ draw ms) n/a — relancer en mode session"],
            "issues": [], "excluded": [], "expected_on": expected_on,
            "reference_load": DEFAULT_REF, "window_kind": "all",
            "cmp_session": None}


# --------------------------------------------------------------------- rendu

def headline_lines(res, ref):
    lines = []
    bras = res.get("bras") or {}
    for arm in ("A", "B"):
        if arm not in bras:
            continue
        b = bras[arm]
        p = b["pool"]
        lines.append(
            "bras %s (%s, attendu %s) : tested=%d skipped=%d (%.2f %%), "
            "skipped_state=%d vp_nonaffine=%d us=%d (%s µs/tested, %s ms/image) "
            "fenêtres=%d actives≥%.0f%%=%d faibles<%.0f%%=%d"
            % (arm, ", ".join(b["manches"]) or NA, b["attendu"], p["tested"],
               p["skipped"], p["skipped_pct"] if p["skipped_pct"] is not None else float("nan"),
               p["skipped_state"], p["vp_nonaffine"], p["us"],
               fmt(p["us_per_tested"], 3), fmt(p["us_ms_per_image"], 4),
               p["fenetres"], SEUIL_ACTIF_PCT, p["fenetres_actives"],
               SEUIL_INACTIF_PCT, p["fenetres_faibles"])
            if p["skipped_pct"] is not None else
            "bras %s (%s, attendu %s) : tested=%d skipped=%d (n/a, tested=0) "
            "skipped_state=%d vp_nonaffine=%d us=%d (n/a) fenêtres=%d"
            % (arm, ", ".join(b["manches"]) or NA, b["attendu"], p["tested"],
               p["skipped"], p["skipped_state"], p["vp_nonaffine"], p["us"],
               p["fenetres"]))
    on_arm = b and "attendu" or None
    verdict = res.get("verdict")
    lines.append("verdict frustumcull : %s — jamais présenté sur un bras "
                 "invalide (tested=0 → sentinelle/env non pris)"
                 % (verdict if verdict else NA))
    return lines


def window_lines(res, show_all=True):
    out = []
    for rec in res.get("legs") or []:
        tag = " EXCLUE" if rec.get("exclue") else ""
        out.append("%s [%s]%s : %d fenêtre(s)%s"
                   % (rec["leg"], rec.get("arm") or NA, tag,
                      rec.get("n_windows") or 0,
                      (" | " + "; ".join(rec.get("notes") or []))
                      if rec.get("notes") else ""))
        wins = rec.get("windows") or []
        if not show_all and len(wins) > 20:
            wins = wins[:20] + [None] + wins[-5:]
        for w in wins:
            if w is None:
                out.append("  … (fenêtres intermédiaires omises, voir --json)")
                continue
            pl = w.get("planes") or {}
            out.append("  t=%s tested=%d skipped=%d (%.2f %%) skipped_state=%d "
                       "vp_nonaffine=%d us=%d (%s µs/tested, %s ms/image) "
                       "planes x+:%s x-:%s y+:%s y-:%s z+:%s z-:%s"
                       % (fmt(w.get("t"), 3) if w.get("t") is not None else NA,
                          w["tested"], w["skipped"],
                          w["skipped_pct"] if w["skipped_pct"] is not None else float("nan"),
                          w["skipped_state"], w["vp_nonaffine"], w["us"],
                          fmt(w["us_per_tested"], 3), fmt(w["us_ms_per_image"], 4),
                          pl.get("x+", NA), pl.get("x-", NA), pl.get("y+", NA),
                          pl.get("y-", NA), pl.get("z+", NA), pl.get("z-", NA)))
    return out


def render_text(res, short=False, ref=DEFAULT_REF):
    lines = []
    lines.append("xbox-frustum-verdict — %s (fenêtres frustumcull:, "
                 "us_ms/image = us/1000/60)" % (res.get("mode") or NA))
    lines.extend(headline_lines(res, ref))
    if not short:
        lines.append("--- fenêtres par manche ---")
        lines.extend(window_lines(res))
    comp = res.get("comparison") or {}
    if not short:
        lines.append("--- comparaison ON vs OFF (outils existants importés) ---")
        lines.extend(adjusted_lines(comp.get("adjusted"), ref))
        lines.extend(delta_draw_lines(comp.get("delta_draw")))
    for note in (res.get("notes") or []):
        lines.append("note : " + note)
    for iss in (res.get("issues") or []):
        lines.append("note : " + iss)
    if short:
        lines.extend(adjusted_lines(comp.get("adjusted"), ref))
        lines.extend(delta_draw_lines(comp.get("delta_draw")))
    return "\n".join(lines)


# ----------------------------------------------------------------------- main

def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Verdict du levier frustumcull (compteurs frustumcull: "
                    "par fenêtre de 60 presents) + comparaison ON vs OFF.")
    ap.add_argument("session", nargs="?", default=None,
                    help="dossier de session (A1/B1/B2/A2 ou A/B) ou manche unique ; "
                         "inutile avec --arms/--log")
    ap.add_argument("--arms", nargs=2, metavar=("DIR_A", "DIR_B"), default=None,
                    help="deux manches choisies (A OFF puis B ON) ; Δ = B − A")
    ap.add_argument("--log", nargs="+", metavar="LOG", default=None,
                    help="logs nus à parcourir (comparaison ON/OFF n/a)")
    ap.add_argument("--leg", nargs="+", metavar="NAME", default=None,
                    help="noms des manches des --log (ordre des logs)")
    ap.add_argument("--expected", choices=("on", "off"), default="on",
                    help="bras ON attendu (défaut on=B ON, A OFF ; off=A ON)")
    ap.add_argument("--reference-load", type=float, default=DEFAULT_REF,
                    help="charge de référence draws/image (défaut 1000)")
    ap.add_argument("--window", choices=("marche", "all"), default="all",
                    help="fenêtre transmise à l'ajusté vb (défaut all ; "
                         "compteurs non filtrés en temps)")
    ap.add_argument("--bootstrap", type=int, default=2000,
                    help="itérations bootstrap du Δ draw (défaut 2000)")
    ap.add_argument("--exclude", action="append", default=[], metavar="NOM",
                    help="écarter une manche du pool compteurs (répétable)")
    ap.add_argument("--short", action="store_true",
                    help="imprimer seulement la tête (sans les fenêtres)")
    ap.add_argument("--json", action="store_true", help="sortie JSON au lieu du texte")
    args = ap.parse_args(argv)
    n_iter = max(0, args.bootstrap)
    ref = args.reference_load if args.reference_load and args.reference_load > 0 else DEFAULT_REF
    try:
        if args.log:
            if args.session is not None or args.arms:
                ap.error("--log est exclusif de SESSION et --arms")
            res = build_logs_report(list(args.log), list(args.leg or []), args.expected)
        elif args.arms:
            if args.session is not None:
                ap.error("SESSION et --arms sont exclusifs")
            res = build_session_report(None, tuple(args.arms), args.expected,
                                       ref, args.window, n_iter, tuple(args.exclude))
        else:
            if not args.session:
                ap.error("il faut SESSION, --arms DIR_A DIR_B ou --log LOG…")
            res = build_session_report(args.session, None, args.expected,
                                       ref, args.window, n_iter, tuple(args.exclude))
    except SystemExit:
        raise
    except Exception as exc:  # jamais de traceback
        err = str(exc)
        if args.json:
            print(json.dumps({"tool": "xbox-frustum-verdict", "verdict": "invalide",
                              "error": err, "bras": {}, "comparison": {},
                              "lines": ["verdict frustumcull : invalide (%s)" % err]},
                             indent=2, ensure_ascii=False))
        else:
            print("verdict frustumcull : invalide (%s)" % err)
        return 0

    if args.json:
        payload = {"tool": "xbox-frustum-verdict", "mode": res.get("mode"),
                   "expected_on": res.get("expected_on"),
                   "reference_load": ref,
                   "window_kind": res.get("window_kind"),
                   "verdict": res.get("verdict"),
                   "windows": {rec["leg"]: {"arm": rec.get("arm"),
                                             "present": rec.get("present"),
                                             "exclue": rec.get("exclue"),
                                             "fenetres": rec.get("windows") or [],
                                             "notes": rec.get("notes") or []}
                               for rec in (res.get("legs") or [])},
                   "bras": res.get("bras") or {},
                   "comparison": res.get("comparison") or {},
                   "notes": res.get("notes") or [],
                   "issues": res.get("issues") or [],
                   "excluded": res.get("excluded") or [],
                   "lines": headline_lines(res, ref)}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0
    print(render_text(res, short=args.short, ref=ref))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : jamais de traceback
        print("verdict frustumcull : invalide (%s)" % exc)
        sys.exit(0)
