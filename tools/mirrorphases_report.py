#!/usr/bin/env python3
"""Rapport de dépouillement post-session : mirrorphases.csv + callperf.csv.

USAGE
    python3 tools/mirrorphases_report.py [--csv-dir DIR]
        [--mirrorphases PATH] [--callperf PATH] [--log PATH]
        [--json PATH] [--markdown PATH] [--check]
        [--residual-max-pct PCT]

Lit les CSV de la sonde mirror (cf. docs/perf/XBOX-MIRROR-SESSION.md §2-§3,
émis par runtime/src/gpu/wgpu_backend.cpp, branche perf/mirror-phases
@5f862751 + patch compteurs de la DLL probe-mirror-1439) :

  * mirrorphases.csv — SANS en-tête. Une ligne par fenêtre de 3 s
    (kind=window) + une ligne finale (kind=aggregate) au shutdown,
    format `kind,draws=N,total_us_draw=X.XXX,residual_ns=N,...` :
    10 spans disjoints pre/pipeline/guard/begin/vert/index/units/
    bindgrp/draw/tail en µs/draw (*_us), sous-totaux sub_uni_us /
    sub_upload_us (DANS units, jamais additionnés), octets/draw
    (verts/index/uni/uni_stage/tex/tex_wb_bytes_draw), appels/draw
    (ring_uploads/ring_reserves/wbuf/uni_wb/set_vb/set_ib/set_bind/
    set_pipe/drawindexed/pipe_lookups/pipe_hits/pipe_creates/
    pipe_compares/bg_creates/bg_hits/bg_misses/bg_skips/tex_calls/
    tex_hit/tex_miss/sampler_calls/view_hits/view_creates/
    hash_cmp_draw, content_cmp_bytes_draw), chunk_flush_*_draw,
    et frame_flush_us + frame_flush_calls + end_calls (ABSUNS, pas
    par draw — le flush de trame n'est jamais attribué à un draw).
  * callperf.csv — en-tête `frame,draws,passes,set_bind,create_bind,
    set_vb,set_ib,set_pipe,draw_indexed,submit,poll,clear,
    wtex,wbuf` (+ colonnes viewcrea/bufcrea/enccrea/passcrea dans la
    DLL sonde, tolérées : lecture par nom de colonne). Une ligne/trame,
    deltas par trame des compteurs d'appels.
  * ps3base.log (optionnel mais requis pour la cohérence) — porte la
    ligne `callperf: coherence ... : OK|ECART` (somme des lignes CSV
    == globaux au dernier présent) et les totaux par draw.

RAPPORT
  Tableau phase/µs/draw/% trié décroissant (moyenne pondérée par
  draws sur les lignes window ; le régime post-snapshot), section
  octets/draw, section appels/draw, totaux callperf/draw, résidu
  pire ligne, décision OK/KO. Sortie console + --json + --markdown.

CHECKS (--check : exit 1 si KO)
  - résidu : |residual_ns| / (total_us_draw * draws * 1000) * 100
    ≤ --residual-max-pct (défaut 1 %) sur CHAQUE ligne, comme la
    validation du script de session (RESIDUAL_MAX_PCT).
  - cohérence callperf : ligne `coherence ... : OK` dans ps3base.log
    (auto-détecté dans --csv-dir, ou --log). Absente ou ECART = KO.
  - présence : CSV non vides, ≥1 ligne window/aggregate à draws>0.

Sans --check, exit 0 dès que les fichiers sont lisibles (le rapport
affiche KO mais ne bloque pas). Exit 2 : usage/fichier absent.
Fixture de test : tools/test_mirrorphases_report.py.
"""
import argparse
import csv
import json
import os
import re
import sys

PHASES = ["pre", "pipeline", "guard", "begin", "vert", "index",
          "units", "bindgrp", "draw", "tail"]
SUB_IN_UNITS = ["sub_uni", "sub_upload"]
BYTES_FIELDS = ["verts_bytes_draw", "index_bytes_draw", "uni_bytes_draw",
                "uni_stage_bytes_draw", "tex_bytes_draw", "tex_wb_bytes_draw",
                "content_cmp_bytes_draw"]
CALLS_FIELDS = ["ring_uploads_draw", "ring_reserves_draw", "wbuf_draw",
                "uni_wb_draw", "set_vb_draw", "set_ib_draw", "set_bind_draw",
                "set_pipe_draw", "drawindexed_draw", "pipe_lookups_draw",
                "pipe_hits_draw", "pipe_creates_draw", "pipe_compares_draw",
                "bg_creates_draw", "bg_hits_draw", "bg_misses_draw",
                "bg_skips_draw", "tex_calls_draw", "tex_hit_draw",
                "tex_miss_draw", "sampler_calls_draw", "view_hits_draw",
                "view_creates_draw", "hash_cmp_draw", "chunk_flush_calls_draw"]
ABS_FIELDS = ["frame_flush_us", "frame_flush_calls", "end_calls"]


def num(s, default=0.0):
    try:
        return float(s)
    except (TypeError, ValueError):
        return default


def parse_mirrorphases(path):
    """Retourne (rows, warnings). Lignes sans en-tête, key=value."""
    rows, warns = [], []
    with open(path, encoding="utf-8", errors="replace") as f:
        for i, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            parts = line.split(",")
            kind = parts[0].strip()
            if kind not in ("window", "aggregate"):
                warns.append("ligne %d ignorée (kind=%r)" % (i, kind))
                continue
            kv = {}
            for tok in parts[1:]:
                if "=" in tok:
                    k, v = tok.split("=", 1)
                    kv[k.strip()] = v.strip()
            draws = int(num(kv.get("draws", 0)))
            total = num(kv.get("total_us_draw", 0))
            res = int(round(num(kv.get("residual_ns", 0))))
            if total > 0 and draws > 0:
                pct = abs(res) / (total * draws * 1000.0) * 100.0
            else:
                pct = 0.0 if res == 0 else 999.0
            row = {"kind": kind, "draws": draws, "total_us_draw": total,
                   "residual_ns": res, "residual_pct": pct,
                   "phases": {p: num(kv.get(p + "_us")) for p in PHASES},
                   "sub": {p: num(kv.get(p + "_us")) for p in SUB_IN_UNITS},
                   "bytes": {b: num(kv.get(b)) for b in BYTES_FIELDS},
                   "calls": {c: num(kv.get(c)) for c in CALLS_FIELDS},
                   "chunk_flush_us_draw": num(kv.get("chunk_flush_us_draw")),
                   "abs": {a: num(kv.get(a)) for a in ABS_FIELDS}}
            rows.append(row)
    return rows, warns


def weighted_ref(rows):
    """Reférence du tableau : pondéré par draws sur les window (régime
    post-snapshot), sinon l'aggregate. Le C++ écrit aggregate = delta
    depuis la dernière fenêtre, donc pas le total : la somme pondérée
    des windows est la lecture fidèle quand elles existent."""
    wins = [r for r in rows if r["kind"] == "window" and r["draws"] > 0]
    aggs = [r for r in rows if r["kind"] == "aggregate" and r["draws"] > 0]
    src = wins or aggs
    if not src:
        return None, "aucune ligne à draws>0"
    td = sum(r["draws"] for r in src)
    def wavg(get):
        return sum(get(r) * r["draws"] for r in src) / td if td else 0.0
    ref = {"source": "window (pondéré)" if wins else "aggregate",
           "draws": td,
           "total_us_draw": wavg(lambda r: r["total_us_draw"]),
           "phases": {p: wavg(lambda r, p=p: r["phases"][p]) for p in PHASES},
           "sub": {p: wavg(lambda r, p=p: r["sub"][p]) for p in SUB_IN_UNITS},
           "bytes": {b: wavg(lambda r, b=b: r["bytes"][b]) for b in BYTES_FIELDS},
           "calls": {c: wavg(lambda r, c=c: r["calls"][c]) for c in CALLS_FIELDS},
           "chunk_flush_us_draw": wavg(lambda r: r["chunk_flush_us_draw"]),
           "agg_draws": aggs[-1]["draws"] if aggs else None,
           "n_window": len(wins), "n_aggregate": len(aggs)}
    return ref, None


def parse_callperf(path):
    """Somme par colonne + par draw. Lecture par nom (tolère les
    colonnes sonde viewcrea/bufcrea/enccrea/passcrea)."""
    with open(path, encoding="utf-8", errors="replace", newline="") as f:
        rdr = csv.DictReader(f)
        cols = rdr.fieldnames or []
        rows = [r for r in rdr if any((v or "").strip() for v in r.values())]
    sums = {}
    for c in cols:
        if c == "frame":
            continue
        sums[c] = sum(num(r.get(c)) for r in rows)
    td = sums.get("draws", 0.0)
    per_draw = {k: (v / td if td else 0.0) for k, v in sums.items() if k != "draws"}
    return {"columns": cols, "frames": len(rows), "total_draws": td,
            "sums": sums, "per_draw": per_draw}


def parse_log(path):
    out = {"present": False, "coherence": None, "coherence_line": "",
           "device_lost": False}
    if not path or not os.path.exists(path):
        return out
    out["present"] = True
    txt = open(path, encoding="utf-8", errors="replace").read()
    out["device_lost"] = "DEVICE LOST" in txt
    coh = re.findall(r"callperf: coherence[^\n]*: (OK|ECART)", txt)
    if coh:
        out["coherence"] = coh[-1]
        m = [l for l in txt.splitlines() if "callperf: coherence" in l]
        out["coherence_line"] = m[-1] if m else ""
    return out


def build_report(csv_dir, mp_path, cp_path, log_path, res_pct):
    res = {"source_dir": os.path.abspath(csv_dir), "residual_max_pct": res_pct}
    warns = []
    if not os.path.exists(mp_path):
        res["mirrorphases"] = {"present": False}
        res["checks"] = [{"name": "mirrorphases.csv présent", "ok": False,
                          "detail": "absent: %s" % mp_path}]
        return res, warns
    rows, w = parse_mirrorphases(mp_path)
    warns += w
    ref, ref_err = weighted_ref(rows)
    worst = max(rows, key=lambda r: r["residual_pct"]) if rows else None
    res["mirrorphases"] = {
        "present": True, "n_rows": len(rows),
        "n_window": sum(1 for r in rows if r["kind"] == "window"),
        "n_aggregate": sum(1 for r in rows if r["kind"] == "aggregate"),
        "rows": [{k: r[k] for k in ("kind", "draws", "total_us_draw",
                                     "residual_ns", "residual_pct")}
                 for r in rows],
        "worst_residual_pct": worst["residual_pct"] if worst else None,
        "worst_row": ("%s draws=%d residual_ns=%d (%.4f %%)" %
                      (worst["kind"], worst["draws"], worst["residual_ns"],
                       worst["residual_pct"])) if worst else "",
        "reference": ref, "reference_error": ref_err}
    # Cohérence interne : somme des spans vs total annoncé (tolérance
    # d'arrondi d'impression %.3f : ≤ 0,01 µs/draw).
    if ref:
        s = sum(ref["phases"].values())
        ref["span_sum_us_draw"] = s
        ref["span_vs_total_us"] = s - ref["total_us_draw"]
    # callperf
    cp = {"present": False}
    if os.path.exists(cp_path):
        cp = parse_callperf(cp_path)
        cp["present"] = True
    res["callperf"] = cp
    # log / cohérence
    log = parse_log(log_path)
    res["log"] = log
    # checks (mêmes critères que validate_probe du script de session)
    checks = []
    checks.append({"name": "mirrorphases.csv lignes à draws>0",
                   "ok": bool(ref),
                   "detail": ref_err or ("%d lignes, %d draws régime" %
                                         (len(rows), ref["draws"]))})
    checks.append({"name": "résidu mirror ≤ %.3f %%" % res_pct,
                   "ok": bool(worst) and worst["residual_pct"] <= res_pct,
                   "detail": res["mirrorphases"]["worst_row"]})
    checks.append({"name": "callperf.csv header + lignes de données",
                   "ok": bool(cp.get("present")) and cp.get("frames", 0) >= 1,
                   "detail": ("%s lignes de données" % cp["frames"]) if cp.get("present") else "absent"})
    checks.append({"name": "cohérence callperf OK (ps3base.log)",
                   "ok": log["coherence"] == "OK",
                   "detail": log["coherence_line"] or
                             ("ps3base.log absent" if not log["present"] else "ligne coherence absente")})
    checks.append({"name": "aucun DEVICE LOST (log)",
                   "ok": not log["device_lost"],
                   "detail": "ps3base.log présent" if log["present"] else "non vérifiable (log absent)"})
    res["checks"] = checks
    res["ok"] = all(c["ok"] for c in checks)
    res["warnings"] = warns
    return res, warns


def fmt_table(rep):
    mp = rep.get("mirrorphases") or {}
    ref = mp.get("reference")
    L = []
    L.append("== mirrorphases_report ==")
    L.append("dossier : %s" % rep["source_dir"])
    if not mp.get("present"):
        L.append("mirrorphases.csv ABSENT — manche invalide (à refaire).")
        return "\n".join(L)
    L.append("lignes : %d window, %d aggregate ; référence : %s (%s draws)" %
             (mp["n_window"], mp["n_aggregate"],
              ref["source"] if ref else "?", ref["draws"] if ref else 0))
    if ref and ref.get("agg_draws"):
        L.append("aggregate draws=%d (delta depuis dernière fenêtre — "
                 "pas le total régime)" % ref["agg_draws"])
    if ref:
        tot = ref["total_us_draw"] or sum(ref["phases"].values()) or 1.0
        order = sorted(PHASES, key=lambda p: -ref["phases"][p])
        L.append("")
        L.append("phase      µs/draw     %")
        L.append("---------  --------  -------")
        for p in order:
            L.append("%-9s  %8.3f  %6.2f" % (p, ref["phases"][p],
                                             ref["phases"][p] / tot * 100.0))
        L.append("%-9s  %8.3f  %6.2f" % ("TOTAL", ref["total_us_draw"], 100.0))
        L.append("(somme des spans %.3f µs/draw, sub_uni %.3f + sub_upload "
                 "%.3f µs/draw DANS units ; chunk_flush %.3f µs/draw)" %
                 (ref.get("span_sum_us_draw", 0), ref["sub"]["sub_uni"],
                  ref["sub"]["sub_upload"], ref["chunk_flush_us_draw"]))
        L.append("")
        L.append("octets/draw : " + "  ".join(
            "%s %.0f" % (b.replace("_bytes_draw", ""), ref["bytes"][b])
            for b in BYTES_FIELDS))
        L.append("appels/draw : " + "  ".join(
            "%s %.3f" % (c.replace("_draw", ""), ref["calls"][c])
            for c in CALLS_FIELDS))
    L.append("")
    L.append("résidu : pire ligne %s (seuil %.3f %%)" %
             (mp["worst_row"], rep["residual_max_pct"]))
    cp = rep.get("callperf") or {}
    if cp.get("present"):
        L.append("callperf : %d trames, %d draws ; par draw : %s" %
                 (cp["frames"], int(cp["total_draws"]),
                  "  ".join("%s %.3f" % (k, v) for k, v in
                            sorted(cp["per_draw"].items()))))
    else:
        L.append("callperf.csv ABSENT")
    log = rep.get("log") or {}
    L.append("cohérence callperf (log) : %s%s" %
             (log.get("coherence") or "NON VÉRIFIABLE",
              (" — " + log["coherence_line"]) if log.get("coherence_line") else ""))
    L.append("")
    for c in rep.get("checks", []):
        L.append("%s %s %s" % ("PASS" if c["ok"] else "FAIL", c["name"],
                               ("— " + c["detail"]) if c["detail"] else ""))
    L.append("verdict : %s" % ("OK — CSV exploitables" if rep.get("ok")
                               else "KO — manche invalide, à refaire"))
    return "\n".join(L)


def fmt_markdown(rep):
    mp = rep.get("mirrorphases") or {}
    ref = mp.get("reference")
    L = ["# Rapport mirror (mirrorphases + callperf)", "",
         "Dossier : `%s`" % rep["source_dir"]]
    if not mp.get("present"):
        L += ["", "mirrorphases.csv ABSENT — manche invalide."]
        return "\n".join(L) + "\n"
    L += ["", "Lignes : %d window, %d aggregate. Référence : %s (%d draws)." %
          (mp["n_window"], mp["n_aggregate"], ref["source"] if ref else "?",
           ref["draws"] if ref else 0)]
    if ref:
        tot = ref["total_us_draw"] or sum(ref["phases"].values()) or 1.0
        L += ["", "| phase | µs/draw | % |", "|---|---:|---:|"]
        for p in sorted(PHASES, key=lambda p: -ref["phases"][p]):
            L.append("| %s | %.3f | %.2f |" % (p, ref["phases"][p],
                                                 ref["phases"][p] / tot * 100.0))
        L.append("| **total** | %.3f | 100.00 |" % ref["total_us_draw"])
        L += ["", "Sous-totaux dans `units` : sub_uni %.3f µs/draw, "
              "sub_upload %.3f µs/draw. chunk_flush %.3f µs/draw." %
              (ref["sub"]["sub_uni"], ref["sub"]["sub_upload"],
               ref["chunk_flush_us_draw"]), "",
              "Octets/draw : " + " · ".join(
                  "%s %.0f" % (b.replace("_bytes_draw", ""), ref["bytes"][b])
                  for b in BYTES_FIELDS), "",
              "Appels/draw : " + " · ".join(
                  "%s %.3f" % (c.replace("_draw", ""), ref["calls"][c])
                  for c in CALLS_FIELDS)]
    L += ["", "Résidu pire ligne : %s (seuil %.3f %%)." %
          (mp["worst_row"], rep["residual_max_pct"])]
    cp = rep.get("callperf") or {}
    if cp.get("present"):
        L += ["", "callperf : %d trames, %d draws. Par draw : %s." %
              (cp["frames"], int(cp["total_draws"]),
               " · ".join("%s %.3f" % (k, v) for k, v in
                          sorted(cp["per_draw"].items())))]
    log = rep.get("log") or {}
    L += ["", "Cohérence callperf (log) : **%s**." %
          (log.get("coherence") or "non vérifiable"), "",
          "## Checks", ""]
    for c in rep.get("checks", []):
        L.append("- %s %s — %s" % ("PASS" if c["ok"] else "FAIL", c["name"],
                                   c["detail"]))
    L += ["", "**Verdict : %s.**" % ("OK" if rep.get("ok") else "KO"), ""]
    return "\n".join(L)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Dépouille mirrorphases.csv + callperf.csv "
                    "(résidu, cohérence, tableau phase/µs/%)")
    ap.add_argument("--csv-dir", default=".",
                    help="dossier contenant les CSV (défaut : .)")
    ap.add_argument("--mirrorphases", default=None, help="chemin explicite")
    ap.add_argument("--callperf", default=None, help="chemin explicite")
    ap.add_argument("--log", default=None,
                    help="ps3base.log (défaut : <csv-dir>/ps3base.log si présent)")
    ap.add_argument("--json", default=None, help="écrire le résumé JSON ici")
    ap.add_argument("--markdown", default=None, help="écrire le rapport MD ici")
    ap.add_argument("--check", action="store_true",
                    help="exit 1 si résidu > seuil ou cohérence != OK")
    ap.add_argument("--residual-max-pct", type=float, default=1.0,
                    help="seuil résidu en %% du total (défaut 1)")
    a = ap.parse_args(argv)
    d = a.csv_dir
    mp = a.mirrorphases or os.path.join(d, "mirrorphases.csv")
    cp = a.callperf or os.path.join(d, "callperf.csv")
    logp = a.log or os.path.join(d, "ps3base.log")
    if not os.path.exists(d):
        print("REFUS: dossier absent: %s" % d, file=sys.stderr)
        return 2
    rep, _warns = build_report(d, mp, cp, logp, a.residual_max_pct)
    if not (rep.get("mirrorphases") or {}).get("present"):
        print(fmt_table(rep))
        if a.check:
            return 1
        return 2
    print(fmt_table(rep))
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(rep, f, indent=1, sort_keys=True, ensure_ascii=False)
            f.write("\n")
    if a.markdown:
        with open(a.markdown, "w", encoding="utf-8") as f:
            f.write(fmt_markdown(rep))
    if a.check:
        return 0 if rep.get("ok") else 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
