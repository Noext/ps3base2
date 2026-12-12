#!/usr/bin/env python3
"""Rapport par image d'un frames.bin de la sonde GFRM1 (session GOWA_SESSION=1).

USAGE
    python3 tools/frames_report.py PATH [--json F] [--markdown F] [--csv F]
        [--threshold MS] [--top N] [--from SEC] [--to SEC]

PATH est un frames.bin ou un dossier de session le contenant. Le résumé
Markdown est toujours imprimé sur stdout ; --json/--markdown/--csv écrivent
en plus ces fichiers. Exit 0 si le fichier est lisible, 2 sinon — y compris
fichier tronqué : magic absent, moins de 2 enregistrements complets
(durée indéfinie) ou valeur non finie. Une queue partielle (< 80 o) est
signalée et ignorée seulement si >= 2 enregistrements complets subsistent.

FORMAT (vérifié dans le code, pas de mémoire)
  runtime/src/gpu/rsx_renderer.cpp:5993-6033 (fonction rsx::present) :
  magic 8 octets 'G','F','R','M','1',0,0,0 puis des enregistrements natifs
  little-endian de 80 octets (double + 12 float + 6 uint32, sans padding :
  '<d12f6I') :

    t        double  uptime (s) au moment de l'écriture
    gap      float   ms entre deux appels present (ticks TSC, 1000/tick_hz)
    draw     float   delta draw_ticks (draw() complet)
    tex      float   delta tex_ticks
    vertices float   delta phase[3]   (inclus dans draw)
    indices  float   delta phase[1]   (inclus dans draw)
    bind     float   delta phase[7]   (inclus dans tex/draw)
    record   float   delta phase[6]   (inclus dans draw)
    copy     float   delta copy_ticks (copy engine, hors draw)
    complete float   delta complete_ticks (frame_complete)
    present  float   delta present_ticks (appel present_image)
    fence    float   last_fence_wait_ms()  -- INSTANTANÉ, pas un delta
    gpu      float   last_gpu_ms()         -- INSTANTANÉ, pas un delta
    draws, skipped, uploads (upload_frame), upload_kb ((upload_bytes)>>10,
    tronqué au KiB), pipelines, copies : deltas uint32 des compteurs Stats.

  Un enregistrement par appel rsx::present() après le premier (garde
  last==0), écrit seulement si session::open("frames.bin") a réussi, donc
  avec GOWA_SESSION. Flush tous les 120 enregistrements : une queue de
  moins de 120 images peut manquer en cas de crash.

LIMITES (détaillées dans docs/perf/FRAMES-REPORT-TOOL.md)
  - fence/gpu ne sont posés que par le présentateur Vulkan
    (runtime/src/gpu/presenter.cpp:544,557, dans begin_frame) : sur un
    build D3D12-seul (Xbox) ils restent à 0.0 ; l'outil le détecte.
  - Les compteurs Stats (draw/tex/present/copy/complete/phases, uploads,
    copies) sont remis à zéro tous les 60 présents (rsx_renderer.cpp:6067+) :
    le delta du présent suivant déborde. Ces enregistrements sont marqués
    reset_boundary et exclus des stats draw et des tops uploads/copies.
  - tex/vertices/indices/bind/record sont des sous-postes de draw : ne
    jamais les additionner à draw.
  - Temps stockés en float32, compteurs delta tronqués en uint32.
"""
import argparse
import csv
import json
import math
import os
import struct
import sys

MAGIC = b"GFRM1\x00\x00\x00"
REC = struct.Struct("<d12f6I")  # 80 octets, cf. docstring
FIELDS = ["t", "gap", "draw", "tex", "vertices", "indices", "bind", "record",
          "copy", "complete", "present", "fence", "gpu",
          "draws", "skipped", "uploads", "upload_kb", "pipelines", "copies"]
MS_FIELDS = ["gap", "draw", "tex", "vertices", "indices", "bind", "record",
             "copy", "complete", "present", "fence", "gpu"]
COUNT_FIELDS = ["draws", "skipped", "uploads", "upload_kb", "pipelines", "copies"]
HUGE_MS = 1e6          # ms physiquement impossible sur une image : overflow
HUGE_COUNT = 2 ** 31   # delta uint32 négatif replié : compteur impossible
DOMINANT_CANDIDATES = [("draw", "draw"), ("gpu", "gpu"),
                       ("fence", "fence"), ("present", "present")]


def load_frames(path):
    """Lit path (fichier ou dossier). Retourne (frames, partial_bytes)."""
    if os.path.isdir(path):
        path = os.path.join(path, "frames.bin")
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 8 or data[:8] != MAGIC:
        raise ValueError("%s : magic GFRM1 absent (lu %r)" % (path, data[:8]))
    body = data[8:]
    n = len(body) // REC.size
    partial = len(body) % REC.size
    if n < 2:
        raise ValueError("%s : fichier tronqué (%d enregistrement(s) "
                         "complet(s), queue partielle de %d o) : au moins 2 "
                         "enregistrements exigés pour une durée définie"
                         % (path, n, partial))
    frames = []
    for i in range(n):
        row = dict(zip(FIELDS, REC.unpack_from(body, i * REC.size)))
        row["idx"] = i
        for k in MS_FIELDS + ["t"]:
            row[k] = round(float(row[k]), 4)
        for k in COUNT_FIELDS:
            row[k] = int(row[k])
        for k in MS_FIELDS + ["t"]:
            if not math.isfinite(row[k]):
                raise ValueError("%s : enregistrement %d, champ %s non fini "
                                 "(%r) : fichier tronqué/corrompu"
                                 % (path, i, k, row[k]))
        row["reset_boundary"] = is_reset_boundary(row)
        row["dominant"] = dominant_poste(row)
        frames.append(row)
    return frames, partial, path


def is_reset_boundary(f):
    """Delta après la remise à zéro des Stats tous les 60 présents : les
    champs en ms débordent (uint64 soustrait) et uploads/copies/upload_kb
    se replient en u32. gap, draws, pipelines, skipped restent valides."""
    if any(f[k] > HUGE_MS for k in MS_FIELDS[1:]):  # gap exclu : toujours valide
        return True
    return any(f[k] > HUGE_COUNT for k in ("uploads", "upload_kb", "copies"))


def dominant_poste(f):
    """Plus gros de (draw, gpu, fence, present) s'il pèse >= gap/3, sinon
    'autre'. Les champs débordés (reset_boundary) sont ignorés."""
    cands = [(f[k], label) for k, label in DOMINANT_CANDIDATES
             if not (f["reset_boundary"] and (k == "draw" or f[k] > HUGE_MS))]
    if not cands:
        return "autre"
    value, label = max(cands)
    return label if value >= f["gap"] / 3.0 else "autre"


def percentile(sorted_vals, p):
    """Interpolation linéaire sur le rang p*(n-1) (définition type numpy)."""
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    rank = (p / 100.0) * (len(sorted_vals) - 1)
    lo = int(rank)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = rank - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def stats(vals):
    if not vals:
        return {"n": 0, "min": None, "mean": None, "median": None,
                "p95": None, "p99": None, "max": None}
    s = sorted(vals)
    return {"n": len(s), "min": round(s[0], 4),
            "mean": round(sum(s) / len(s), 4),
            "median": round(percentile(s, 50), 4),
            "p95": round(percentile(s, 95), 4),
            "p99": round(percentile(s, 99), 4),
            "max": round(s[-1], 4)}


def pearson(xs, ys):
    n = len(xs)
    if n < 2:
        return None
    mx = sum(xs) / n
    my = sum(ys) / n
    sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    sxx = sum((x - mx) ** 2 for x in xs)
    syy = sum((y - my) ** 2 for y in ys)
    if sxx <= 0 or syy <= 0:
        return None
    return round(sxy / (sxx * syy) ** 0.5, 4)


def mean_or_none(vals):
    return round(sum(vals) / len(vals), 4) if vals else None


def analyse(frames, threshold, top):
    clean = [f for f in frames if not f["reset_boundary"]]
    gaps = [f["gap"] for f in frames]
    # 5 buckets demi-ouverts [lo,hi) <16,7/[16,7,33,4)/[33,4,50)/[50,66,7)/>=66,7
    # + legacy derives (le_33_4 = <16,7 + [16,7,33,4), ge_50 = [50,66,7)+>=66,7) ;
    # somme des 5 = total. Avant : 33,4 inclu dans le_33_4 (<=) -> somme incoherente.
    buckets = {
        "lt_16_7": {"label": "<16,7 ms", "count": sum(1 for g in gaps if g < 16.7)},
        "16_7_to_33_4": {"label": "16,7-33,4 ms",
                         "count": sum(1 for g in gaps if 16.7 <= g < 33.4)},
        "33_4_to_50": {"label": "33,4-50 ms",
                       "count": sum(1 for g in gaps if 33.4 <= g < 50.0)},
        "50_to_66_7": {"label": "50-66,7 ms",
                       "count": sum(1 for g in gaps if 50.0 <= g < 66.7)},
        "ge_66_7": {"label": ">=66,7 ms", "count": sum(1 for g in gaps if g >= 66.7)},
    }
    buckets["le_33_4"] = {"label": "<33,4 ms",
                          "count": buckets["lt_16_7"]["count"] + buckets["16_7_to_33_4"]["count"]}
    buckets["ge_50"] = {"label": ">=50 ms",
                        "count": buckets["50_to_66_7"]["count"] + buckets["ge_66_7"]["count"]}
    n = len(gaps)
    for b in buckets.values():
        b["pct"] = round(100.0 * b["count"] / n, 2) if n else 0.0
    slow = [f for f in frames if f["gap"] > threshold]
    slows = set(id(f) for f in slow)
    normal_clean = [f for f in clean if id(f) not in slows]
    slow_clean = [f for f in clean if id(f) in slows]

    def means(fs):
        return {k: mean_or_none([f[k] for f in fs])
                for k in ("draws", "uploads", "upload_kb", "pipelines", "copies")}

    sm, nm = means(slow_clean), means(normal_clean)
    ratios = {}
    for k in sm:
        ratios[k] = (round(sm[k] / nm[k], 3)
                     if sm[k] is not None and nm[k] not in (None, 0) else None)
    tops = {}
    for k in ("pipelines", "uploads", "upload_kb", "copies", "draws"):
        ranked = sorted(clean, key=lambda f: -f[k])[:top]
        tops[k] = [{"idx": f["idx"], "t": f["t"], "value": f[k], "gap": f["gap"]}
                   for f in ranked]
    corr = {}
    for label, key in (("gap_draw", "draw"), ("gap_uploads", "uploads"),
                       ("gap_pipelines", "pipelines"), ("gap_copies", "copies"),
                       ("gap_gpu", "gpu"), ("gap_fence", "fence")):
        corr[label] = pearson([f["gap"] for f in clean], [f[key] for f in clean])
    return {
        "gap": stats(gaps),
        "draw": stats([f["draw"] for f in clean]),
        "buckets": buckets,
        "slow_count": len(slow),
        "slow_vs_normal": {"slow": sm, "normal": nm, "ratio": ratios},
        "tops": tops,
        "correlations": corr,
        "slow_frames": slow,
    }


def warnings_for(frames, partial, n_total):
    warns = []
    n = len(frames)
    if n == 0:
        return ["aucun enregistrement après filtrage"]
    for key in ("fence", "gpu"):
        zeros = sum(1 for f in frames if f[key] == 0.0)
        if zeros * 10 >= 9 * n:  # >= 90 % : champ quasi constamment à 0
            warns.append("%s à 0.0 sur %d/%d images (%.1f%%) : attendu en "
                         "D3D12-seul, ce champ n'est posé que par le "
                         "présentateur Vulkan" % (key, zeros, n, 100.0 * zeros / n))
    nb = sum(1 for f in frames if f["reset_boundary"])
    if nb:
        warns.append("%d enregistrement(s) reset_boundary (remise à zéro des "
                     "Stats tous les 60 présents) : exclus des stats draw et "
                     "des tops uploads/copies" % nb)
    if partial:
        warns.append("queue partielle de %d octets ignorée (écriture coupée)"
                     % partial)
    return warns


def fmt(v, digits=2):
    return "-" if v is None else ("%.*f" % (digits, v))


def markdown(meta, res, warns, top):
    lines = []
    lines.append("# Rapport frames.bin (GFRM1)")
    lines.append("")
    lines.append("- Fichier : `%s`" % meta["file"])
    lines.append("- Enregistrements : %d (taille %d o)" % (meta["n_records"], REC.size))
    lines.append("- Fenêtre analysée : %d images, t=%.2f..%.2f s, %.1f fps moyens"
                 % (meta["n_after_filter"], meta["t_first"] or 0,
                    meta["t_last"] or 0, meta["avg_fps"]))
    lines.append("- Seuil slow : %.1f ms ; images au-dessus : %d"
                 % (meta["threshold_ms"], res["slow_count"]))
    for w in warns:
        lines.append("- Limite : %s" % w)
    lines.append("")
    lines.append("## gap et draw (ms)")
    lines.append("")
    lines.append("| champ | n | min | moyenne | médiane | p95 | p99 | max |")
    lines.append("|---|--:|--:|--:|--:|--:|--:|--:|")
    for label, key in (("gap", "gap"), ("draw", "draw")):
        s = res[key]
        lines.append("| %s | %d | %s | %s | %s | %s | %s | %s |"
                     % (label, s["n"], fmt(s["min"]), fmt(s["mean"]),
                        fmt(s["median"]), fmt(s["p95"]), fmt(s["p99"]), fmt(s["max"])))
    lines.append("")
    lines.append("## Histogramme vblank (gap)")
    lines.append("")
    lines.append("| bucket | images | % |")
    lines.append("|---|--:|--:|")
    for b in res["buckets"].values():
        lines.append("| %s | %d | %.2f%% |" % (b["label"], b["count"], b["pct"]))
    lines.append("")
    lines.append("## Images > %.1f ms (les %d plus longues ; liste complète en JSON/CSV)"
                 % (meta["threshold_ms"], top))
    lines.append("")
    lines.append("| idx | t (s) | gap | dominant | draw | gpu | fence | present | draws | uploads | pipelines | copies |")
    lines.append("|--:|--:|--:|---|--:|--:|--:|--:|--:|--:|--:|--:|")
    worst = sorted(res["slow_frames"], key=lambda f: -f["gap"])[:top]
    if not worst:
        lines.append("| - | - | - | aucune | - | - | - | - | - | - | - | - |")
    for f in worst:
        lines.append("| %d | %.2f | %.2f | %s | %.2f | %.2f | %.2f | %.2f | %d | %d | %d | %d |"
                     % (f["idx"], f["t"], f["gap"], f["dominant"], f["draw"],
                        f["gpu"], f["fence"], f["present"], f["draws"],
                        f["uploads"], f["pipelines"], f["copies"]))
    lines.append("")
    lines.append("## Corrélations avec gap (pearson, images hors reset_boundary)")
    lines.append("")
    for k, v in res["correlations"].items():
        lines.append("- %s : %s" % (k, "-" if v is None else "%.3f" % v))
    lines.append("")
    lines.append("## Slow vs normal (moyennes), tops")
    lines.append("")
    sv = res["slow_vs_normal"]
    for k in ("draws", "uploads", "upload_kb", "pipelines", "copies"):
        lines.append("- %s : slow %s vs normal %s (x%s)"
                     % (k, fmt(sv["slow"][k], 1), fmt(sv["normal"][k], 1),
                        fmt(sv["ratio"][k], 2)))
    for k, entries in res["tops"].items():
        if entries:
            e = entries[0]
            lines.append("- top %s : idx %d (t=%.2f s) = %d, gap %.1f ms"
                         % (k, e["idx"], e["t"], e["value"], e["gap"]))
    lines.append("")
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Rapport par image d'un frames.bin (sonde GFRM1)")
    ap.add_argument("path", nargs="?", default="frames.bin",
                    help="frames.bin ou dossier de session le contenant")
    ap.add_argument("--json", dest="json_path", help="écrire le rapport JSON ici")
    ap.add_argument("--markdown", dest="md_path", help="écrire le rapport Markdown ici")
    ap.add_argument("--csv", dest="csv_path", help="écrire les images en CSV ici")
    ap.add_argument("--threshold", type=float, default=33.4,
                    help="seuil slow en ms (défaut 33,4)")
    ap.add_argument("--top", type=int, default=10,
                    help="taille des tops et du tableau slow (défaut 10)")
    ap.add_argument("--from", dest="from_t", type=float, default=None,
                    help="ne garder que t >= SEC (uptime)")
    ap.add_argument("--to", dest="to_t", type=float, default=None,
                    help="ne garder que t <= SEC (uptime)")
    args = ap.parse_args(argv)
    try:
        frames, partial, path = load_frames(args.path)
    except (OSError, ValueError) as e:
        print("erreur : %s" % e, file=sys.stderr)
        return 2
    n_total = len(frames)
    if args.from_t is not None:
        frames = [f for f in frames if f["t"] >= args.from_t]
    if args.to_t is not None:
        frames = [f for f in frames if f["t"] <= args.to_t]
    if not frames:
        print("erreur : aucun enregistrement dans la fenêtre demandée",
              file=sys.stderr)
        return 2
    if len(frames) < 2:
        print("erreur : fenêtre demandée trop étroite (%d enregistrement) : "
              "au moins 2 exigés" % len(frames), file=sys.stderr)
        return 2
    res = analyse(frames, args.threshold, args.top)
    warns = warnings_for(frames, partial, n_total)
    duration = frames[-1]["t"] - frames[0]["t"]
    if duration <= 0:
        print("erreur : durée nulle ou négative sur la fenêtre demandée "
              "(t %.4f..%.4f) : fichier tronqué/corrompu"
              % (frames[0]["t"], frames[-1]["t"]), file=sys.stderr)
        return 2
    meta = {
        "file": os.path.abspath(path),
        "record_size": REC.size,
        "n_records": n_total,
        "n_after_filter": len(frames),
        "partial_tail_bytes": partial,
        "t_first": frames[0]["t"],
        "t_last": frames[-1]["t"],
        "duration_s": round(duration, 4),
        "avg_fps": round((len(frames) - 1) / duration, 3) if duration > 0 else None,
        "threshold_ms": args.threshold,
        "reset_boundary_records": sum(1 for f in frames if f["reset_boundary"]),
    }
    md = markdown(meta, res, warns, args.top)
    for name, opath in (("markdown", args.md_path), ("json", args.json_path),
                        ("csv", args.csv_path)):
        if opath:
            parent = os.path.dirname(os.path.abspath(opath))
            if not os.path.isdir(parent):
                print("erreur : %s : dossier parent absent : %s"
                      % (name, parent), file=sys.stderr)
                return 2
    print(md)
    if args.md_path:
        with open(args.md_path, "w", encoding="utf-8") as f:
            f.write(md + "\n")
    if args.json_path:
        report = {
            "meta": meta,
            "warnings": warns,
            "gap_stats": res["gap"],
            "draw_stats": res["draw"],
            "buckets": res["buckets"],
            "slow_count": res["slow_count"],
            "slow_vs_normal": res["slow_vs_normal"],
            "tops": res["tops"],
            "correlations": res["correlations"],
            "slow_frames": res["slow_frames"],
            "frames": frames,
        }
        with open(args.json_path, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=1)
            f.write("\n")
    if args.csv_path:
        cols = ["idx", "t"] + MS_FIELDS + COUNT_FIELDS + ["reset_boundary", "dominant"]
        with open(args.csv_path, "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=cols)
            w.writeheader()
            for fr in frames:
                w.writerow({k: fr[k] for k in cols})
    return 0


if __name__ == "__main__":
    sys.exit(main())
