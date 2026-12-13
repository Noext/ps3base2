#!/usr/bin/env python3
"""Tableau pair variante/base : une seule mesure, un seul verdict.

    xbox-pair.py --variant <run_id> [--variant <run_id>] --base <run_id> [--json]
    xbox-pair.py --selftest

Chaque run est mesure par `scripts/xbox-verdict.py` (importe, pas duplique) :
intervalles `wgpu: submit(frame): enter` des --window (180) dernieres secondes,
OSD lu par tesseract, bande rouge comptee pixel par pixel sur la capture
`shot-*.png` de plus grand indice (celle de fin de run).  Sans capture, le run
n'est pas mesurable : la paire est KO.

Le critere pre-enregistre (docs/perf/VALIDATION-PROTOCOL.md) est applique a la
variante ET a la base, et aux DEUX sessions s'il y en a deux : `>=60/min == 0`,
`>=50/min < 5`, `p50 <= 39 ms`, bande rouge <= 500 px.

Codes : 0 tableau rendu (OK ou KO) · 2 run non mesurable · 64 usage.
`--selftest` rend 0 si tous les cas synthetiques sont conformes.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import os
import sys
import urllib.error
from pathlib import Path

DEFAULT_URL = "http://192.168.100.184:8000"
HERE = Path(__file__).resolve().parent


def load_verdict(path=None):
    """Charge scripts/xbox-verdict.py comme module (reutilise sa mesure)."""
    p = Path(path) if path else HERE / "xbox-verdict.py"
    spec = importlib.util.spec_from_file_location("xbox_verdict", p)
    if spec is None or spec.loader is None:
        raise ImportError(f"impossible de charger {p}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def fmt(v, nd=1, suffix=""):
    if v is None:
        return "n/a"
    txt = f"{v:.{nd}f}".replace(".", ",")
    return txt + suffix


def short_date(iso):
    if not iso:
        return "n/a"
    return str(iso)[:16].replace("T", " ")


# --------------------------------------------------------------------- mesure

def measure_run(vmod, run_id, role, args, base_url):
    """Un run : meta + metadonnees, log, OSD, bande, verdict unitaire."""
    try:
        meta = vmod.http_json(f"{base_url}/api/runs/{run_id}")
    except (urllib.error.URLError, TimeoutError, OSError, ValueError) as exc:
        return {"role": role, "run_id": run_id,
                "error": f"forge injoignable ({exc})"}
    status = meta.get("status")
    out = {
        "role": role, "run_id": run_id, "status": status,
        "build_id": (meta.get("dll") or {}).get("build_id"),
        "scenario": meta.get("scenario_code"),
        "date": short_date(meta.get("finished_at") or meta.get("running_at")
                           or meta.get("created_at")),
    }
    if status != "done":
        out["error"] = f"run non termine (status={status})"
        return out
    ns = argparse.Namespace(forge_url=base_url, log_dir=args.log_dir,
                            shot_dir=args.shot_dir, log=None, shot=None,
                            window=args.window, band_min_px=args.band_min_px)
    try:
        res = vmod.run(run_id, ns)
    except FileNotFoundError as exc:
        out["error"] = f"artefact introuvable ({exc})"
        return out
    except (urllib.error.URLError, TimeoutError, OSError, ValueError) as exc:
        out["error"] = f"mesure impossible ({exc})"
        return out
    out.update({
        "build_id": res.get("build_id") or out["build_id"],
        "measure": res["measure"], "osd": res["osd"], "band": res["band"],
        "shot": Path(res["shot"]).name, "log": Path(res["log"]).name,
        "verdict": res["verdict"], "checks": res["checks"],
        "reasons": res["reasons"],
    })
    return out


def combine(results):
    """Verdict de la paire : il faut que TOUS les runs passent."""
    checks, reasons = {}, []
    for r in results:
        tag = r["role"]
        if r.get("error"):
            checks[f"{tag}.mesure"] = False
            reasons.append(f"{tag} {r['run_id']}: {r['error']}")
            continue
        for key, ok in r["checks"].items():
            checks[f"{tag}.{key}"] = ok
        for why in r["reasons"]:
            reasons.append(f"{tag}: {why}")
    ok = bool(checks) and all(checks.values())
    return ("OK" if ok else "KO"), checks, reasons


def gap(variant, base, key):
    if variant.get("error") or base.get("error"):
        return None
    a = variant["measure"].get(key)
    b = base["measure"].get(key)
    if a is None or b is None:
        return None
    return round(a - b, 3)


# --------------------------------------------------------------------- sortie

def rows_of(results):
    rows = []
    for r in results:
        if r.get("error"):
            rows.append([r["role"], r["run_id"], r.get("build_id") or "-",
                         r.get("date") or "n/a"] + ["-"] * 9)
            continue
        m = r["measure"]
        rows.append([
            r["role"], r["run_id"], r.get("build_id") or "-", r.get("date"),
            str(m["n"]), fmt(m["fps"]), fmt(m["p50"]), fmt(m["p95"]),
            fmt(m["p99"]), fmt(m["le_33_4_pct"]),
            fmt(m["ge_50_per_min"]), fmt(m["ge_60_per_min"]), fmt(m["max"]),
        ])
    return rows


HEAD = ["role", "run", "build_id", "date", "n", "fps", "p50", "p95", "p99",
        "<=33,4%", ">=50/m", ">=60/m", "max"]


def print_text(results, verdict, checks, reasons):
    rows = [HEAD] + rows_of(results)
    widths = [max(len(str(r[i])) for r in rows) for i in range(len(HEAD))]
    for idx, row in enumerate(rows):
        line = "  ".join(str(row[i]).ljust(widths[i]) for i in range(len(HEAD)))
        print(line.rstrip())
        if idx == 0:
            print("  ".join("-" * widths[i] for i in range(len(HEAD))))
    print()
    for r in results:
        if r.get("error"):
            print(f"OSD {r['role']} {r['run_id']}: non mesurable "
                  f"({r['error']})")
            continue
        o, b = r["osd"], r["band"]
        band_txt = "VIDE" if b["empty"] else "NON VIDE"
        where = f"y{b['y0']}-{b['y1']}" if b.get("present") else "absente"
        print(f"OSD {r['role']} FPS={fmt(o['fps'], 0)} MIN={fmt(o['min'], 0)} "
              f"AVG={fmt(o['avg'], 0)} MAX={fmt(o['max'])} "
              f"rouge={b['red_px']}px bande={band_txt} ({where}) "
              f"capture={r['shot']}")
    print()
    base = next((r for r in results if r["role"] == "B"), None)
    for r in results:
        if r["role"] == "B":
            continue
        if base is None or base.get("error") or r.get("error"):
            print(f"ECART {r['role']}-B: n/a (run non mesure)")
            continue
        print(f"ECART {r['role']}-B  p50={fmt(gap(r, base, 'p50'), 1, ' ms')}  "
              f">=50/m={fmt(gap(r, base, 'ge_50_per_min'))}  "
              f">=60/m={fmt(gap(r, base, 'ge_60_per_min'))}")
    detail = " ; ".join(reasons) if reasons else "tous les seuils"
    print(f"VERDICT {verdict} — {detail}")


# ------------------------------------------------------------------- selftest

def mk(vmod, p50, ge50m, ge60m, red_px, n_ge50=0, n_ge60=0):
    m = {"n": 3000, "fps": 25.0, "p50": p50, "p95": 44.0, "p99": 61.0,
         "le_33_4_pct": 20.0, "ge_50": n_ge50, "ge_60": n_ge60,
         "ge_50_per_min": ge50m, "ge_60_per_min": ge60m, "max": 71.0}
    band = {"red_px": red_px, "empty": red_px <= vmod.DEFAULT_BAND_MIN_PX,
            "present": True, "y0": 336, "y1": 365}
    osd = {"fps": 25.0, "min": 35.0, "avg": 39.0, "max": 114.5}
    v, checks, reasons = vmod.judge(m, osd, band)
    return {"role": "V1", "run_id": "syn", "measure": m, "band": band,
            "osd": osd, "verdict": v, "checks": checks, "reasons": reasons}


def selftest():
    vmod = load_verdict()
    ok = True

    def case(name, results, want, needle=None):
        nonlocal ok
        got, _checks, reasons = combine(results)
        detail = " ; ".join(reasons)
        bad = got != want or (needle and needle not in detail)
        print(f"{'OK  ' if not bad else 'KO  '}{name}: {got} — {detail}")
        if bad:
            ok = False

    good_base = mk(vmod, 38.5, 4.0, 0.0, 120)
    good_base["role"] = "B"
    case("passe (V p50 37,5 - B p50 38,5)", [mk(vmod, 37.5, 4.0, 0.0, 40),
                                            good_base], "OK")
    case("echoue >=60/min", [mk(vmod, 37.5, 4.0, 1.0, 40, n_ge60=3),
                             good_base], "KO", ">=60/min")
    case("echoue >=50/min", [mk(vmod, 37.5, 5.0, 0.0, 40, n_ge50=15),
                             good_base], "KO", ">=50/min")
    case("echoue p50 40 > 39", [mk(vmod, 40.0, 4.0, 0.0, 40),
                                good_base], "KO", "p50")
    case("echoue bande 900 px", [mk(vmod, 37.5, 4.0, 0.0, 900),
                                 good_base], "KO", "bande")
    bad_base = mk(vmod, 43.0, 9.0, 2.0, 40)
    bad_base["role"] = "B"
    case("echoue base (2e run)", [mk(vmod, 37.5, 4.0, 0.0, 40),
                                  bad_base], "KO", "B:")
    second = mk(vmod, 43.0, 4.0, 0.0, 60)
    second["role"] = "V2"
    case("echoue 2e session variante",
         [mk(vmod, 37.5, 4.0, 0.0, 40), second, good_base], "KO", "V2")
    case("echoue capture absente",
         [dict(mk(vmod, 37.5, 4.0, 0.0, 40), error="artefact introuvable"),
          good_base], "KO", "artefact")

    d = gap(mk(vmod, 37.5, 4.0, 0.0, 40), good_base, "p50")
    if d is None or abs(d - (-1.0)) > 1e-6:
        print(f"KO   ecart p50: {d} != -1.0")
        ok = False
    else:
        print(f"OK   ecart p50: {d:+.1f} ms")
    print("selftest OK" if ok else "selftest KO")
    return 0 if ok else 1


# ----------------------------------------------------------------------- main

def main(argv):
    ap = argparse.ArgumentParser(
        description="Tableau pair variante/base (critere pre-enregistre).")
    ap.add_argument("--variant", action="append", default=[],
                    help="run id de la variante (1 ou 2, repetable)")
    ap.add_argument("--base", help="run id de la base")
    ap.add_argument("--forge-url", default=None, help="defaut: $FORGE_URL")
    ap.add_argument("--window", type=float, default=None,
                    help="fenetre en secondes (defaut 180)")
    ap.add_argument("--log-dir", default=None)
    ap.add_argument("--shot-dir", default=None)
    ap.add_argument("--band-min-px", type=int, default=None,
                    help="seuil « bande vide » (defaut 500)")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args(argv)

    if args.selftest:
        return selftest()
    if not args.variant or not args.base:
        ap.error("--variant (1 ou 2) et --base sont requis")
    if len(args.variant) > 2:
        ap.error("--variant : au plus 2 sessions")

    vmod = load_verdict()
    args.window = vmod.DEFAULT_WINDOW if args.window is None else args.window
    args.log_dir = args.log_dir or vmod.DEFAULT_LOG_DIR
    args.shot_dir = args.shot_dir or vmod.DEFAULT_SHOT_DIR
    args.band_min_px = (vmod.DEFAULT_BAND_MIN_PX if args.band_min_px is None
                        else args.band_min_px)
    base_url = (args.forge_url or os.environ.get("FORGE_URL")
                or vmod.DEFAULT_URL).rstrip("/")

    results = []
    for i, run_id in enumerate(args.variant):
        results.append(measure_run(vmod, run_id, f"V{i + 1}", args, base_url))
    results.append(measure_run(vmod, args.base, "B", args, base_url))

    verdict, checks, reasons = combine(results)
    pay = {
        "window_s": args.window,
        "band_min_px": args.band_min_px,
        "criterion": {"ge_60_per_min": 0, "ge_50_per_min_lt": 5,
                      "p50_le": 39.0, "band_max_px": args.band_min_px},
        "runs": results,
        "gaps": {r["role"]: {"p50": gap(r, results[-1], "p50"),
                             "ge_50_per_min": gap(r, results[-1], "ge_50_per_min"),
                             "ge_60_per_min": gap(r, results[-1], "ge_60_per_min")}
                 for r in results[:-1]},
        "verdict": verdict, "checks": checks, "reasons": reasons,
    }
    if args.json:
        print(json.dumps(pay, indent=2, ensure_ascii=False))
    else:
        print_text(results, verdict, checks, reasons)
    return 0 if all(not r.get("error") for r in results) else 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
