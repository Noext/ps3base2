#!/usr/bin/env python3
"""ABAB multi-runs : N runs par bras, moyenne, IC 95 % et ecart apparie.

    xbox-abab.py --base id1,id2,id3 --variant id4,id5,id6 [--json]
    xbox-abab.py --base id1 --base id2 --variant id3 --variant id4
    xbox-abab.py --selftest

Chaque run est mesure en reutilisant les deux modules canoniques, importes et
non dupliques :

  * `scripts/xbox-verdict.py` telecharge log + capture, lit l'OSD et compte la
    bande rouge ;
  * `scripts/xbox-submit-intervals.py` donne la cadence (p50, p95, >=50/min,
    >=60/min, n, fps) sur les `--window` dernieres secondes du log.

`xbox-pair.py` compare UN run de chaque cote. Le bruit observe sur ce projet
(p50 a +/-3,6 ms, >=50/min de 34 a 226 sur un meme build) interdit de conclure
d'un seul couple : ici chaque bras est une serie, et l'ecart est donne avec son
intervalle de confiance (t de Student, petites series).

Sortie par metrique : moyenne, ecart-type, IC 95 % de chaque bras ; ecart
apparie variante-base avec son IC ; nombre de runs par bras et ecart-type
intra-bras (le bruit).

VERDICT : `gain demontre` seulement si l'IC de l'ecart ne contient pas 0 ET si
l'ecart va dans le sens utile (p50/p95/pics plus bas, fps plus haut) ;
`indetermine` sinon, avec le nombre X de runs par bras qui manquent, calcule
depuis l'ecart-type observe et l'effet vise (3 ms de p50, 5 pics/min a >=60).

Codes : 0 rapport rendu · 2 un run est inexploitable · 64 usage.
`--selftest` rend 0 si les deux jeux synthetiques donnent le verdict attendu.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import math
import os
import sys
import urllib.error
from pathlib import Path

HERE = Path(__file__).resolve().parent

# Metriques retenues, avec leur sens utile et l'effet vise pour le calcul de X.
# `effect` n'est renseigne que pour les metriques qui pilotent le verdict.
METRICS = [
    # cle,             libelle,       sens utile,  effet vise
    ("p50", "p50", "bas", 3.0),
    ("p95", "p95", "bas", None),
    ("ge_50_per_min", ">=50/min", "bas", None),
    ("ge_60_per_min", ">=60/min", "bas", 5.0),
    ("n", "n", None, None),
    ("fps", "fps", "haut", None),
]
PRIMARY = ("p50", "ge_60_per_min")

# Mode `--content` : les memes runs, mais lus dans la bande de contenu que
# `xbox-verdict.py --content-band` applique par image. `p50` reste le p50 brut
# (tous intervalles), `p50_bande` ne garde que les images dont le nombre de
# draws tombe dans la bande ; `us_per_draw` vient des chunks `drawprof`.
CONTENT_METRICS = [
    ("p50", "p50 brut", "bas", None),
    ("p50_bande", "p50 bande", "bas", 3.0),
    ("kept_pct", "% garde", None, None),
    ("p95_bande", "p95 bande", "bas", None),
    ("ge_50_bande", ">=50/min", "bas", None),
    ("ge_60_bande", ">=60/min", "bas", 5.0),
    ("us_per_draw", "us/draw", "bas", None),
    ("n", "n", None, None),
    ("fps", "fps", "haut", None),
]
PRIMARY_CONTENT = ("p50_bande", "ge_60_bande")
T975 = 0.975


def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        raise ImportError(f"impossible de charger {path}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def load_verdict(path=None):
    return load_module("xbox_verdict", Path(path) if path else HERE / "xbox-verdict.py")


def load_intervals(path=None):
    return load_module("xbox_submit_intervals",
                       Path(path) if path else HERE / "xbox-submit-intervals.py")


# ------------------------------------------------------- statistiques (stdlib)

def mean(xs):
    return sum(xs) / len(xs) if xs else None


def sd(xs):
    """Ecart-type d'echantillon (n-1). None si moins de 2 points."""
    if len(xs) < 2:
        return None
    m = mean(xs)
    return math.sqrt(sum((x - m) ** 2 for x in xs) / (len(xs) - 1))


def _betacf(a, b, x):
    """Fraction continue de la fonction beta incomplète (Lentz)."""
    tiny, eps = 1e-30, 3e-16
    qab, qap, qam = a + b, a + 1.0, a - 1.0
    c, d = 1.0, 1.0 - qab * x / qap
    if abs(d) < tiny:
        d = tiny
    d = 1.0 / d
    h = d
    for m in range(1, 400):
        m2 = 2 * m
        aa = m * (b - m) * x / ((qam + m2) * (a + m2))
        d = 1.0 + aa * d
        if abs(d) < tiny:
            d = tiny
        c = 1.0 + aa / c
        if abs(c) < tiny:
            c = tiny
        d = 1.0 / d
        h *= d * c
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2))
        d = 1.0 + aa * d
        if abs(d) < tiny:
            d = tiny
        c = 1.0 + aa / c
        if abs(c) < tiny:
            c = tiny
        d = 1.0 / d
        delta = d * c
        h *= delta
        if abs(delta - 1.0) < eps:
            break
    return h


def _betai(a, b, x):
    """Beta incomplète régularisée I_x(a,b)."""
    if x <= 0.0:
        return 0.0
    if x >= 1.0:
        return 1.0
    bt = math.exp(math.lgamma(a + b) - math.lgamma(a) - math.lgamma(b)
                  + a * math.log(x) + b * math.log1p(-x))
    if x < (a + 1.0) / (a + b + 2.0):
        return bt * _betacf(a, b, x) / a
    return 1.0 - bt * _betacf(b, a, 1.0 - x) / b


def student_cdf(t, df):
    if df <= 0:
        return float("nan")
    x = df / (df + t * t)
    tail = 0.5 * _betai(df / 2.0, 0.5, x)
    return 1.0 - tail if t > 0 else tail


def t_quantile(p, df):
    """Quantile de Student par dichotomie sur la CDF."""
    if df <= 0:
        return None
    lo, hi = 0.0, 1e4
    for _ in range(200):
        mid = 0.5 * (lo + hi)
        if student_cdf(mid, df) < p:
            lo = mid
        else:
            hi = mid
        if hi - lo < 1e-9:
            break
    return 0.5 * (lo + hi)


def ci95(xs):
    """(moyenne, ecart-type, demi-largeur, t, df) ; demi-largeur None si df<1."""
    k = len(xs)
    if not k:
        return None
    m = mean(xs)
    if k < 2:
        return {"k": k, "mean": m, "sd": None, "half": None,
                "lo": None, "hi": None, "t": None, "df": 0}
    s = sd(xs)
    df = k - 1
    t = t_quantile(T975, df)
    half = t * s / math.sqrt(k)
    return {"k": k, "mean": m, "sd": s, "half": half,
            "lo": m - half, "hi": m + half, "t": t, "df": df}


def paired_ci(diffs):
    """IC 95 % de la moyenne des ecarts apparies."""
    return ci95(diffs)


def runs_needed(sd_obs, effect, k_have):
    """Nombre total de paires k tel que t(0,975;k-1)*sd/sqrt(k) <= effect.

    Rend (k_requis, X) with X = max(0, k_requis - k_have). None sans sd.
    """
    if sd_obs is None or effect is None or effect <= 0:
        return None, None
    for k in range(2, 5001):
        t = t_quantile(T975, k - 1)
        if t is not None and t * sd_obs / math.sqrt(k) <= effect:
            return k, max(0, k - k_have)
    return None, None


# --------------------------------------------------------------------- mesure

def parse_ids(values):
    out = []
    for v in values or []:
        for part in str(v).replace(";", ",").split(","):
            part = part.strip()
            if part:
                out.append(part)
    return out


def measure_run(vmod, simod, run_id, args, base_url):
    """Un run : artefacts via xbox-verdict, cadence via xbox-submit-intervals."""
    ns = argparse.Namespace(forge_url=base_url, log_dir=args.log_dir,
                            shot_dir=args.shot_dir, log=None, shot=None,
                            window=args.window, band_min_px=args.band_min_px)
    rec = {"run_id": run_id, "metrics": {}, "error": None}
    try:
        res = vmod.run(run_id, ns)
    except FileNotFoundError as exc:
        rec["error"] = f"artefact introuvable ({exc})"
        return rec
    except (urllib.error.URLError, TimeoutError, OSError, ValueError) as exc:
        rec["error"] = f"mesure impossible ({exc})"
        return rec

    rec["build_id"] = res.get("build_id")
    rec["status"] = res.get("status")
    rec["osd"] = res.get("osd")
    rec["band_red_px"] = (res.get("band") or {}).get("red_px")
    rec["verdict"] = res.get("verdict")
    try:
        cad = simod.measure(res["log"], args.window)
    except OSError as exc:
        rec["error"] = f"log illisible ({exc})"
        return rec
    rec["cadence"] = cad
    vm = res.get("measure") or {}
    if (vm.get("p50") is not None and cad.get("p50_ms") is not None
            and abs(vm["p50"] - cad["p50_ms"]) > 0.05):
        rec["divergence"] = {"verdict_p50": vm["p50"], "intervals_p50": cad["p50_ms"]}

    rec["metrics"] = {
        "p50": cad.get("p50_ms"),
        "p95": cad.get("p95_ms"),
        "ge_50_per_min": cad.get("ge_50_per_min"),
        "ge_60_per_min": cad.get("ge_60_per_min"),
        "n": cad.get("n"),
        "fps": cad.get("fps"),
    }
    # Contenu normalise (bande par image) : present seulement si la courbe
    # `draws` existe ; sinon les cles restent None et sortent des series.
    cont = res.get("content") or {}
    rec["content"] = cont
    rec["metrics"].update({
        "p50_bande": cont.get("p50") if cont.get("band_applied") else None,
        "p95_bande": cont.get("p95") if cont.get("band_applied") else None,
        "ge_50_bande": cont.get("ge_50_per_min") if cont.get("band_applied") else None,
        "ge_60_bande": cont.get("ge_60_per_min") if cont.get("band_applied") else None,
        "kept_pct": cont.get("kept_pct") if cont.get("band_applied") else None,
        "us_per_draw": cont.get("us_per_draw"),
    })
    if not cad.get("n"):
        rec["error"] = "aucun intervalle exploitable dans le log"
    return rec


# -------------------------------------------------------------------- verdict

def useful(metric, diff, metrics=None):
    """L'ecart va-t-il dans le sens utile ? None si metrique sans sens."""
    sens = next((s for key, _lbl, s, _e in (metrics or METRICS)
                 if key == metric), None)
    if sens is None:
        return None
    return diff < 0 if sens == "bas" else diff > 0


def analyse(base_runs, var_runs, extra_note=None, metrics=None):
    """Table par metrique + verdict global + manque de runs."""
    metrics = metrics or METRICS
    base_vals, var_vals = {}, {}
    for key, _lbl, _sens, _e in metrics:
        base_vals[key] = [r["metrics"][key] for r in base_runs
                          if r.get("metrics", {}).get(key) is not None]
        var_vals[key] = [r["metrics"][key] for r in var_runs
                         if r.get("metrics", {}).get(key) is not None]

    k_pairs = min(len(base_runs), len(var_runs))
    diffs_by_key = {}
    table = []
    for key, lbl, sens, effect in metrics:
        cb = ci95(base_vals[key])
        cv = ci95(var_vals[key])
        diffs = [var_vals[key][i] - base_vals[key][i] for i in range(k_pairs)
                 if i < len(var_vals[key]) and i < len(base_vals[key])]
        diffs_by_key[key] = diffs
        cd = paired_ci(diffs)
        gain = None
        if cd and cd["k"] >= 2 and cd["lo"] is not None:
            if cd["lo"] > 0 or cd["hi"] < 0:
                gain = bool(useful(key, cd["mean"], metrics))
        table.append({"metric": key, "label": lbl, "sens": sens,
                      "effect": effect, "base": cb, "variant": cv,
                      "diff": cd, "significant": gain is not None,
                      "useful": gain})
    return table, diffs_by_key


def verdict_of(table, k_pairs, diffs_by_key, primary=None):
    """(verdict, detail, manques{metric: X})."""
    prim = [row for row in table if row["metric"] in (primary or PRIMARY)]
    decisive = [row for row in prim if row["significant"]]
    worse = [row for row in decisive if row["useful"] is False]
    better = [row for row in decisive if row["useful"] is True]

    if decisive and len(decisive) == len(prim) and not worse:
        verdict = "gain demontre"
        detail = " ; ".join(
            f"{r['label']} ecart {fmt(r['diff']['mean'])} IC "
            f"[{fmt(r['diff']['lo'])}; {fmt(r['diff']['hi'])}]"
            for r in decisive)
    else:
        verdict = "indetermine"
        no_ic = [r for r in prim if r["diff"]["lo"] is None]
        undecided = [r for r in prim if not r["significant"]]
        if no_ic:
            detail = ("IC de l'ecart non calculable ("
                      f"{no_ic[0]['diff']['k']} paire"
                      f"{'s' if no_ic[0]['diff']['k'] > 1 else ''}, "
                      "il en faut 2)")
        elif undecided:
            detail = ("IC de l'ecart "
                      + " et ".join(r["label"] for r in undecided)
                      + " contient 0")
        elif worse:
            detail = "ecart significatif mais " + " et ".join(
                f"{r['label']}" for r in worse) + " empire(nt)"
        else:
            detail = "aucun ecart exploitable"
        if better and worse:
            detail += " (metriques contradictoires)"

    # Manque de runs, par metrique a effet vise, sur l'ecart-type apparie.
    manques = {}
    for row in table:
        if row["effect"] is None:
            continue
        d = diffs_by_key[row["metric"]]
        s = sd(d) if len(d) >= 2 else None
        k_req, need = runs_needed(s, row["effect"], len(d))
        manques[row["metric"]] = {"effect": row["effect"],
                                  "sd_pairs": s, "current": len(d),
                                  "k_required": k_req, "missing": need}
    return verdict, detail, manques


# --------------------------------------------------------------------- sortie

def fmt(v, nd=1, suffix=""):
    if v is None:
        return "n/a"
    return f"{v:.{nd}f}".replace(".", ",") + suffix


def print_report(base_ids, var_ids, base_runs, var_runs, table, verdict,
                 detail, manques, args, metrics=None):
    metrics = metrics or METRICS
    print(f"ABAB  base={len(base_ids)} run(s)  variante={len(var_ids)} run(s)  "
          f"fenetre={args.window:g} s")
    print()

    content = getattr(args, "content", False)
    if content:
        head = ["build_id", "n", "fps", "p50 brut", "p50 bande", "% garde",
                ">=50/m", ">=60/m", "us/draw"]
    else:
        head = ["build_id", "n", "fps", "p50", "p95", ">=50/m", ">=60/m"]
    rows = [["run"] + head]
    for tag, runs in (("base", base_runs), ("variante", var_runs)):
        for r in runs:
            m = r.get("metrics") or {}
            if r.get("error"):
                rows.append([f"{tag} {r['run_id']}"] + ["-"] * len(head))
                continue
            if content:
                rows.append([f"{tag} {r['run_id']}"] + [
                    r.get("build_id") or "-", str(m.get("n")),
                    fmt(m.get("fps")), fmt(m.get("p50")),
                    fmt(m.get("p50_bande")), fmt(m.get("kept_pct")),
                    fmt(m.get("ge_50_bande")), fmt(m.get("ge_60_bande")),
                    fmt(m.get("us_per_draw"))])
            else:
                rows.append([f"{tag} {r['run_id']}"] + [
                    r.get("build_id") or "-", str(m.get("n")),
                    fmt(m.get("fps")), fmt(m.get("p50")), fmt(m.get("p95")),
                    fmt(m.get("ge_50_per_min")), fmt(m.get("ge_60_per_min"))])
    widths = [max(len(str(r[i])) for r in rows) for i in range(len(rows[0]))]
    for idx, row in enumerate(rows):
        print("  ".join(str(row[i]).ljust(widths[i]) for i in range(len(widths))).rstrip())
        if idx == 0:
            print("  ".join("-" * w for w in widths))
    print()

    for r in base_runs + var_runs:
        if r.get("error"):
            print(f"KO {r['run_id']}: {r['error']}")
        elif r.get("divergence"):
            d = r["divergence"]
            print(f"ATTENTION {r['run_id']}: p50 verdict {fmt(d['verdict_p50'])} "
                  f"!= intervalles {fmt(d['intervals_p50'])}")
    builds_b = {r.get("build_id") for r in base_runs if r.get("build_id")}
    builds_v = {r.get("build_id") for r in var_runs if r.get("build_id")}
    for tag, runs in (("base", base_runs), ("variante", var_runs)):
        ids = [r["run_id"] for r in runs]
        dups = {i for i in ids if ids.count(i) > 1}
        if dups:
            print(f"ATTENTION bras {tag}: run id repete ({', '.join(sorted(dups))}) "
                  f"— un id repete n'est pas une replique, son ecart-type est faux")
    if len(builds_b) > 1:
        print(f"ATTENTION bras base sur {len(builds_b)} builds distincts : "
              + ", ".join(sorted(builds_b)))
    if len(builds_v) > 1:
        print(f"ATTENTION bras variante sur {len(builds_v)} builds distincts : "
              + ", ".join(sorted(builds_v)))
    if builds_b and builds_v:
        print(f"builds  base={','.join(sorted(builds_b))}  "
              f"variante={','.join(sorted(builds_v))}")
    print()

    th = ["metrique", "base moyenne", "sd base", "IC95 base",
          "var moyenne", "sd var", "IC95 var", "ecart apparie", "IC95 ecart",
          "sens", "concl."]
    trows = [th]
    for row in table:
        b, v, d = row["base"], row["variant"], row["diff"]
        nd = 0 if row["metric"] == "n" else 1
        if d["lo"] is None:
            concl = "n/a"
        elif row["significant"]:
            concl = "gain" if row["useful"] else "perte"
        else:
            concl = "0 dans IC"
        trows.append([
            row["label"],
            fmt(b["mean"], nd), fmt(b["sd"], nd),
            f"[{fmt(b['lo'], nd)}; {fmt(b['hi'], nd)}]",
            fmt(v["mean"], nd), fmt(v["sd"], nd),
            f"[{fmt(v['lo'], nd)}; {fmt(v['hi'], nd)}]",
            fmt(d["mean"], nd),
            f"[{fmt(d['lo'], nd)}; {fmt(d['hi'], nd)}]",
            {"bas": "plus bas", "haut": "plus haut"}.get(row["sens"] or "", "-"),
            concl,
        ])
    tw = [max(len(str(r[i])) for r in trows) for i in range(len(th))]
    for idx, row in enumerate(trows):
        print("  ".join(str(row[i]).ljust(tw[i]) for i in range(len(tw))).rstrip())
        if idx == 0:
            print("  ".join("-" * w for w in tw))
    print()

    print(f"runs par bras : base={len(base_runs)}  variante={len(var_runs)}  "
          f"paires={min(len(base_runs), len(var_runs))}")
    for row in table:
        b, v = row["base"], row["variant"]
        print(f"bruit {row['label']:>9} : sd intra-bras base="
              f"{fmt(b['sd'], 1, '')}  variante={fmt(v['sd'], 1, '')}")
    print()

    for metric, info in manques.items():
        lbl = next(l for k, l, _s, _e in metrics if k == metric)
        if info["missing"] is None:
            print(f"manque {lbl}: X = n/a (il faut >=2 runs par bras pour "
                  f"estimer l'ecart-type de l'ecart)")
        elif info["missing"] == 0:
            print(f"manque {lbl}: X = 0 (IC de l'ecart deja <= effet vise "
                  f"{fmt(info['effect'])} sur {info['current']} paire(s))")
        else:
            print(f"manque {lbl}: X = {info['missing']} run(s) par bras "
                  f"(effet vise {fmt(info['effect'])}, sd apparie "
                  f"{fmt(info['sd_pairs'], 2)}, {info['current']} paire(s), "
                  f"k requis {info['k_required']})")
    print()

    need = [i["missing"] for i in manques.values() if i["missing"]]
    if verdict != "gain demontre":
        x = max(need) if need else None
        if x is None:
            print("VERDICT indetermine — " + detail +
                  " ; il manque au moins 1 run par bras pour conclure "
                  "(2 paires minimum pour seulement estimer l'ecart-type)")
        else:
            print(f"VERDICT indetermine — {detail} ; il manque {x} runs par bras "
                  f"pour conclure")
    else:
        print(f"VERDICT gain demontre — {detail}")


# ------------------------------------------------------------------- selftest

def synth_arm(p50s, ge60s, ge50=6.0, p95_off=6.0, fps=25.0):
    """Bras synthetique : un run par valeur fournie (bruit independant des bras)."""
    return [{"metrics": {"p50": p, "p95": p + p95_off, "ge_50_per_min": ge50,
                         "ge_60_per_min": g, "n": 3000, "fps": fps}}
            for p, g in zip(p50s, ge60s)]


def selftest():
    ok = True

    def check(name, cond, extra=""):
        nonlocal ok
        print(f"{'OK  ' if cond else 'KO  '}{name}{(' — ' + extra) if extra else ''}")
        if not cond:
            ok = False

    # Jeu 1 : la variante gagne nettement (p50 -6 ms, >=60/min -6), 5 runs/bras.
    base = synth_arm([39.4, 38.4, 39.9, 38.8, 38.5],
                     [8.2, 7.7, 8.4, 8.0, 8.1])
    var = synth_arm([33.3, 32.8, 32.6, 33.6, 33.1],
                    [2.3, 2.0, 1.8, 2.1, 2.0], ge50=1.0, p95_off=6.0, fps=29.5)
    table, diffs = analyse(base, var)
    v, detail, manques = verdict_of(table, 5, diffs)
    check("jeu 1 (gain net) -> gain demontre", v == "gain demontre", detail)
    check("jeu 1 p50 ecart ~ -6 ms", abs(mean(diffs["p50"]) + 6.0) < 0.4,
          f"{mean(diffs['p50']):+.2f}")
    d = table[0]["diff"]
    check("jeu 1 IC p50 exclut 0", d["lo"] < 0 and d["hi"] < 0,
          f"[{d['lo']:.2f}; {d['hi']:.2f}]")
    check("jeu 1 X = 0", manques["p50"]["missing"] == 0,
          f"X={manques['p50']['missing']}")

    # Jeu 2 : le bruit noie tout (ecarts de +2 a -5 ms pour un effet nul).
    base2 = synth_arm([40.0, 36.5, 40.5, 37.0, 36.0],
                      [6.2, 5.8, 6.4, 5.9, 6.1])
    var2 = synth_arm([36.0, 39.5, 35.5, 39.0, 40.0],
                     [6.0, 6.3, 5.7, 6.2, 5.8], ge50=6.1, p95_off=6.4, fps=24.9)
    table2, diffs2 = analyse(base2, var2)
    v2, detail2, manques2 = verdict_of(table2, 5, diffs2)
    check("jeu 2 (bruit) -> indetermine", v2 == "indetermine", detail2)
    check("jeu 2 IC p50 contient 0",
          table2[0]["diff"]["lo"] < 0 < table2[0]["diff"]["hi"],
          f"[{table2[0]['diff']['lo']:.2f}; {table2[0]['diff']['hi']:.2f}]")
    x = manques2["p50"]["missing"]
    check("jeu 2 X p50 > 0 et fini", isinstance(x, int) and x > 0, f"X={x}")

    # Jeu 3 : 1 run par bras -> IC non calculable, X honestement n/a.
    b3 = [{"metrics": {"p50": 40.0, "p95": 46.0, "ge_50_per_min": 7.0,
                       "ge_60_per_min": 9.0, "n": 3000, "fps": 25.0}}]
    v3 = [{"metrics": {"p50": 36.0, "p95": 42.0, "ge_50_per_min": 3.0,
                       "ge_60_per_min": 1.0, "n": 3000, "fps": 27.0}}]
    table3, diffs3 = analyse(b3, v3)
    vv, detail3, manques3 = verdict_of(table3, 1, diffs3)
    check("jeu 3 (1 run/bras) -> indetermine", vv == "indetermine", detail3)
    check("jeu 3 X non estimable", manques3["p50"]["missing"] is None, "X=n/a")

    # Controle numerique : t(0,975; 4) = 2,776 ; t(0,975; 1) = 12,706.
    t4, t1 = t_quantile(0.975, 4), t_quantile(0.975, 1)
    check("t(0,975;4) ~ 2,776", abs(t4 - 2.7764) < 1e-3, f"{t4:.4f}")
    check("t(0,975;1) ~ 12,706", abs(t1 - 12.7062) < 1e-3, f"{t1:.4f}")
    check("sd {1,2,3} = 1", abs(sd([1.0, 2.0, 3.0]) - 1.0) < 1e-12, "")

    print("selftest OK" if ok else "selftest KO")
    return 0 if ok else 1


# ----------------------------------------------------------------------- main

def main(argv):
    ap = argparse.ArgumentParser(
        description="ABAB multi-runs : IC 95 % et ecart apparie variante-base.")
    ap.add_argument("--base", action="append", default=[],
                    help="run id(s) de la base : liste 'a,b,c' ou option repetee")
    ap.add_argument("--variant", action="append", default=[],
                    help="run id(s) de la variante : liste 'a,b,c' ou repetee")
    ap.add_argument("--forge-url", default=None, help="defaut: $FORGE_URL")
    ap.add_argument("--window", type=float, default=None,
                    help="fenetre en secondes (defaut 180)")
    ap.add_argument("--log-dir", default=None)
    ap.add_argument("--shot-dir", default=None)
    ap.add_argument("--band-min-px", type=int, default=None)
    ap.add_argument("--content", action="store_true",
                    help="comparer en contenu normalise (bande draws/image) : "
                         "p50 bande, %% garde, us/draw")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args(argv)

    if args.selftest:
        return selftest()

    base_ids, var_ids = parse_ids(args.base), parse_ids(args.variant)
    if not base_ids or not var_ids:
        ap.error("--base et --variant sont requis (1 id chacun au minimum)")

    vmod = load_verdict()
    simod = load_intervals()
    args.window = vmod.DEFAULT_WINDOW if args.window is None else args.window
    args.log_dir = args.log_dir or vmod.DEFAULT_LOG_DIR
    args.shot_dir = args.shot_dir or vmod.DEFAULT_SHOT_DIR
    args.band_min_px = (vmod.DEFAULT_BAND_MIN_PX if args.band_min_px is None
                        else args.band_min_px)
    base_url = (args.forge_url or os.environ.get("FORGE_URL")
                or vmod.DEFAULT_URL).rstrip("/")

    base_runs = [measure_run(vmod, simod, rid, args, base_url) for rid in base_ids]
    var_runs = [measure_run(vmod, simod, rid, args, base_url) for rid in var_ids]

    metrics = CONTENT_METRICS if args.content else METRICS
    primary = PRIMARY_CONTENT if args.content else PRIMARY

    # Les bras sont apparies par index ; un run KO sort des listes de valeurs.
    ok_base = [r for r in base_runs if not r.get("error")]
    ok_var = [r for r in var_runs if not r.get("error")]
    table, diffs = analyse(ok_base, ok_var, metrics=metrics)
    verdict, detail, manques = verdict_of(
        table, min(len(ok_base), len(ok_var)), diffs, primary=primary)

    rc = 0 if len(ok_base) == len(base_ids) and len(ok_var) == len(var_ids) else 2
    if args.json:
        payload = {
            "window_s": args.window,
            "content_mode": bool(args.content),
            "base": base_runs, "variant": var_runs,
            "table": table, "analysis": diffs,
            "runs_per_arm": {"base": len(ok_base), "variant": len(ok_var)},
            "missing": manques, "verdict": verdict, "detail": detail,
            "effects": {"p50": 3.0, "ge_60_per_min": 5.0},
        }
        print(json.dumps(payload, indent=2, ensure_ascii=False))
    else:
        print_report(base_ids, var_ids, base_runs, var_runs, table, verdict,
                     detail, manques, args, metrics=metrics)
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
