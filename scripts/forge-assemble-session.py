#!/usr/bin/env python3
"""Assemble une session ABBA maison depuis quatre runs forge — aucun run, aucune console.

Usage :
  forge-assemble-session.py --tag TAG --a1 ID1 --b1 ID2 --b2 ID3 --a2 ID4
      [--runs-root DIR] [--out-root DIR] [--force] [--json]

Chaque ID désigne un dossier `forge-runs/<id8>/` (les 8 premiers caractères
de l'id suffisent ; un chemin direct est accepté) contenant, par run :
`frames/frames.bin`, `logs/ps3base.log`, `traces/frametimeline.csv`,
`screenshots/`, plus `manifest.json` / `metrics.json` si le serveur les a
fournis.

Produit `<out-root défaut forge-sessions>/<tag>/` :

    A1/ B1/ B2/ A2/          frames.bin, ps3base.log, frametimeline.csv
                             (copies réelles, jamais de lien dur ni
                             symbolique — le NAS NFS ne garantit pas les
                             liens, cf. docs/perf/FORGE-ASSEMBLE.md),
                             + captures *.png de screenshots/ à plat, et
                             tout *.txt présent dans traces/ ou logs/
                             (buckets hist_* relus par xbox-vb-dist)
    session.json             run ids, build-ids, md5, scénario, durées,
                             verdicts forge (manifest/metrics si présents,
                             sinon « donnée absente »)
    session.log              minimal : une ligne par manche + sources

`--force` écrase une session existante. Sans `--force`, un dossier non vide
fait échouer (exit 7, comme `forge download`). Tout artefact absent est
signalé (« donnée absente ») dans session.json/session.log et par manche,
jamais inventé : l'assemblage réussit dès qu'au moins un artefact par run
est copiable — les outils de verdict disent ensuite « donnée absente »
sans planter (frames.bin absent → repli csv/log selon l'outil ;
frametimeline.csv seul → source csv estimée pour vb-dist/load-adjusted,
span signalé ; log sans `mirrorlite:` → mécanisme indéterminé).

Exit : 0 = session assemblée, 1 = IO, 7 = destination occupée.
Stdlib uniquement, lecture seule sur les runs sources.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import sys
from datetime import datetime, timezone

NA = "n/a"
LEG_ORDER = ("A1", "B1", "B2", "A2")
# ps3base.log d'abord (canonique), repli nav.log / ps3base-session.log.
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
IMG_EXTS = (".png", ".jpg", ".jpeg")

RE_BUILD = re.compile(r"build:\s*id\s+(\S+)")
RE_SCENARIO = re.compile(r"scenario(?:_code)?[\"':=\s]+([A-Za-z0-9_\-]+)", re.I)


def md5_of(path):
    h = hashlib.md5()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def copy_file(src, dst):
    """Copie réelle (jamais de lien) ; retourne bytes copiés."""
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(src, dst)
    return os.path.getsize(dst)


def first_json(paths):
    """Premier JSON lisible parmi paths : (obj|None, path|None)."""
    for p in paths:
        if p and os.path.isfile(p):
            try:
                with open(p, encoding="utf-8-sig") as fh:
                    obj = json.load(fh)
                if isinstance(obj, dict):
                    return obj, p
            except Exception:
                continue
    return None, None


def dig(obj, *keys):
    """obj[k1][k2]... tolérant ; None si absent."""
    cur = obj
    for k in keys:
        if not isinstance(cur, dict):
            return None
        cur = cur.get(k)
    return cur


def parse_iso(s):
    """ISO-8601 forge ('...Z' ou avec offset) → epoch s ; None si illisible."""
    if not s or not isinstance(s, str):
        return None
    txt = s.strip()
    if txt.endswith("Z"):
        txt = txt[:-1] + "+00:00"
    # forge ajoute parfois '[UTC]' en fin de chaîne (submit-A.json).
    txt = re.sub(r"\[[^\]]*\]\s*$", "", txt)
    try:
        dt = datetime.fromisoformat(txt)
    except ValueError:
        return None
    if dt.tzinfo is None:
        dt = dt.replace(tzinfo=timezone.utc)
    return dt.timestamp()


def duration_s(meta, metrics):
    """Durée du run : result.total_s/run_s, sinon finished−created, sinon None."""
    for obj in (meta, metrics):
        for keys in (("result", "total_s"), ("result", "run_s"),
                     ("elapsed_s",), ("duration_s",)):
            v = dig(obj, *keys) if obj else None
            if isinstance(v, (int, float)) and v >= 0:
                return float(v)
            if isinstance(v, str):
                try:
                    return float(v)
                except ValueError:
                    pass
    if meta:
        t0 = parse_iso(meta.get("created_at") or meta.get("started_at"))
        t1 = parse_iso(meta.get("finished_at") or meta.get("ended_at"))
        if t0 is not None and t1 is not None and t1 >= t0:
            return round(t1 - t0, 3)
    return None


def forge_verdict(run_obj, metrics):
    """Verdict forge : metrics.verdict.code, sinon run.verdict ; dict ou None."""
    v = None
    if metrics:
        v = metrics.get("verdict")
        if v is None and metrics.get("run"):
            v = dig(metrics, "run", "verdict")
    if v is None and run_obj:
        v = run_obj.get("verdict")
    if isinstance(v, dict):
        return {"code": v.get("code") or v.get("verdict") or NA,
                "reasons": v.get("reasons") or []}
    if isinstance(v, str):
        return {"code": v, "reasons": []}
    return None


def run_meta(run_obj):
    """(run_id, build_id, md5, scenario) depuis un objet run forge."""
    run_id = build_id = md5 = scenario = None
    if run_obj:
        run_id = run_obj.get("id") or run_obj.get("run_id")
        build_id = (dig(run_obj, "dll", "build_id") or run_obj.get("build_id")
                    or run_obj.get("observed_build_id"))
        md5 = dig(run_obj, "dll", "md5") or run_obj.get("dll_md5")
        scenario = (run_obj.get("scenario_code") or run_obj.get("scenario"))
    return run_id, build_id, md5, scenario


def meta_from_metrics(metrics):
    if not metrics:
        return None, None, None, None
    run_id = metrics.get("run_id")
    if run_id is None and isinstance(metrics.get("run"), dict):
        run_id = metrics["run"].get("id")
    build_id = dig(metrics, "dll", "build_id") or metrics.get("build_id")
    scenario = metrics.get("scenario_code") or metrics.get("scenario")
    return run_id, build_id, None, scenario


def build_id_from_log(path):
    """`build: id X` dans le log (repli si manifest/metrics absents)."""
    if not path or not os.path.isfile(path):
        return None
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                m = RE_BUILD.search(line)
                if m:
                    return m.group(1).strip().strip(",;\"'")
    except Exception:
        return None
    return None


def scenario_from_log(path):
    if not path or not os.path.isfile(path):
        return None
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                m = RE_SCENARIO.search(line)
                if m:
                    return m.group(1)
    except Exception:
        return None
    return None


def resolve_run(arg, runs_root):
    """arg → dossier de run : chemin direct, ou runs_root/<id8>[/...]."""
    if os.path.isabs(arg) and os.path.isdir(arg):
        return os.path.abspath(arg)
    cand = os.path.join(runs_root, arg)
    if os.path.isdir(cand) and not os.path.isabs(arg):
        return os.path.abspath(cand)
    if os.path.isdir(arg):
        return os.path.abspath(arg)
    # préfixe : <id8> pour un id complet, ou id complet dans runs_root.
    hits = []
    try:
        names = os.listdir(runs_root)
    except OSError:
        names = []
    for name in names:
        full = os.path.join(runs_root, name)
        if os.path.isdir(full) and (name.startswith(arg) or arg.startswith(name)):
            hits.append(full)
    if len(hits) == 1:
        return os.path.abspath(hits[0])
    return None


def find_first(run_dir, rels):
    for rel in rels:
        p = os.path.join(run_dir, rel)
        if os.path.isfile(p):
            return p
    return None


def collect_txt(run_dir):
    """*.txt de traces/ puis logs/ (buckets hist_*), triés, dédupliqués."""
    out = []
    seen = set()
    for sub in ("traces", "logs"):
        base = os.path.join(run_dir, sub)
        try:
            names = sorted(os.listdir(base))
        except OSError:
            continue
        for name in names:
            if name.lower().endswith(".txt") and name not in seen:
                p = os.path.join(base, name)
                if os.path.isfile(p):
                    seen.add(name)
                    out.append(p)
    return out


def collect_images(run_dir):
    """Captures de screenshots/ (et png nus à la racine du run), triées."""
    out = []
    for base in (os.path.join(run_dir, "screenshots"), run_dir):
        try:
            names = sorted(os.listdir(base))
        except OSError:
            continue
        for name in names:
            if name.lower().endswith(IMG_EXTS):
                p = os.path.join(base, name)
                if os.path.isfile(p) and p not in out:
                    out.append(p)
    return out


def assemble_leg(run_dir, leg_dst):
    """Copie les artefacts d'un run dans leg_dst. Retourne le détail manche."""
    detail = {"frames_bin": None, "ps3base_log": None,
              "frametimeline_csv": None, "extra_txt": [], "images": [],
              "absents": []}
    os.makedirs(leg_dst, exist_ok=True)

    frames_src = find_first(run_dir, ("frames/frames.bin", "frames.bin"))
    if frames_src:
        dst = os.path.join(leg_dst, "frames.bin")
        n = copy_file(frames_src, dst)
        detail["frames_bin"] = {"src": os.path.abspath(frames_src),
                                "bytes": n, "md5": md5_of(dst)}
    else:
        detail["absents"].append("frames.bin (donnée absente)")

    log_src = find_first(run_dir, tuple("logs/" + n for n in LOG_CANDIDATES)
                         + LOG_CANDIDATES)
    log_name = None
    if log_src:
        log_name = os.path.basename(log_src)
        dst = os.path.join(leg_dst, log_name)
        n = copy_file(log_src, dst)
        detail["ps3base_log"] = {"src": os.path.abspath(log_src),
                                 "name": log_name, "bytes": n,
                                 "md5": md5_of(dst)}
    else:
        detail["absents"].append("ps3base.log (donnée absente)")

    csv_src = find_first(run_dir, ("traces/frametimeline.csv",
                                   "frametimeline.csv"))
    if csv_src:
        dst = os.path.join(leg_dst, "frametimeline.csv")
        n = copy_file(csv_src, dst)
        detail["frametimeline_csv"] = {"src": os.path.abspath(csv_src),
                                       "bytes": n, "md5": md5_of(dst)}
    else:
        detail["absents"].append("frametimeline.csv (donnée absente)")

    for src in collect_txt(run_dir):
        name = os.path.basename(src)
        if name == "ps3base.log":
            continue
        dst = os.path.join(leg_dst, name)
        if os.path.abspath(src) != os.path.abspath(dst):
            copy_file(src, dst)
        detail["extra_txt"].append(name)

    for src in collect_images(run_dir):
        name = os.path.basename(src)
        dst = os.path.join(leg_dst, name)
        if os.path.abspath(src) != os.path.abspath(dst):
            copy_file(src, dst)
        detail["images"].append(name)

    detail["log_path"] = (os.path.join(leg_dst, log_name)
                          if log_name else None)
    return detail


def run_info(run_dir, leg_name, detail):
    """Métadonnées forge d'un run : manifest/metrics/logs, tolérant."""
    manifest, mpath = first_json([os.path.join(run_dir, "manifest.json")])
    metrics, metpath = first_json([os.path.join(run_dir, "metrics.json")])
    # manifest.json forge (serveur) : run_id à la racine ou sous "run".
    run_obj = manifest
    if isinstance(manifest, dict) and isinstance(manifest.get("run"), dict):
        run_obj = manifest["run"]
    run_id, build_id, md5, scenario = run_meta(run_obj)
    if run_id is None:
        run_id, _b, _m, _s = meta_from_metrics(metrics)
    if build_id is None:
        _r, build_id, _m, _s = meta_from_metrics(metrics)
    if build_id is None:
        build_id = build_id_from_log(detail.get("log_path"))
    if scenario is None:
        _r, _b, _m, scenario = meta_from_metrics(metrics)
    if scenario is None:
        scenario = scenario_from_log(detail.get("log_path"))
    verdict = forge_verdict(run_obj, metrics)

    info = {"leg": leg_name, "run_dir": os.path.abspath(run_dir),
            "run_id": run_id or NA, "build_id": build_id or NA,
            "dll_md5": md5 or NA, "scenario": scenario or NA,
            "duration_s": duration_s(run_obj, metrics),
            "forge_verdict": verdict,
            "manifest": (os.path.abspath(mpath) if mpath else None),
            "metrics": (os.path.abspath(metpath) if metpath else None),
            "artifacts": detail}
    return info


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Assemble une session ABBA (A1/B1/B2/A2) depuis quatre "
                    "runs forge (copies réelles, session.json tolérant).")
    ap.add_argument("--tag", required=True,
                    help="nom de la session assemblée (dossier sous --out-root)")
    ap.add_argument("--a1", required=True, help="run forge de la manche A1 (id8 ou chemin)")
    ap.add_argument("--b1", required=True, help="run forge de la manche B1")
    ap.add_argument("--b2", required=True, help="run forge de la manche B2")
    ap.add_argument("--a2", required=True, help="run forge de la manche A2")
    ap.add_argument("--runs-root", default="forge-runs",
                    help="racine des runs forge (défaut forge-runs)")
    ap.add_argument("--out-root", default="forge-sessions",
                    help="racine des sessions assemblées (défaut forge-sessions)")
    ap.add_argument("--force", action="store_true",
                    help="écraser une session existante")
    ap.add_argument("--json", action="store_true",
                    help="afficher session.json sur stdout")
    args = ap.parse_args(argv)

    if not args.tag or args.tag in (".", "..") or "/" in args.tag \
            or "\\" in args.tag:
        print("erreur : --tag invalide (%r)" % args.tag, file=sys.stderr)
        return 1

    legs = {"A1": args.a1, "B1": args.b1, "B2": args.b2, "A2": args.a2}
    runs_root = args.runs_root
    run_dirs = {}
    for leg, arg in legs.items():
        rd = resolve_run(arg, runs_root)
        if rd is None:
            print("erreur : run %s introuvable : %s (racine %s)" % (leg, arg, runs_root),
                  file=sys.stderr)
            return 1
        run_dirs[leg] = rd

    session_dir = os.path.join(args.out_root, args.tag)
    if os.path.islink(session_dir):
        print("erreur : destination est un lien symbolique : %s" % session_dir,
              file=sys.stderr)
        return 1
    if os.path.exists(session_dir) and os.listdir(session_dir) and not args.force:
        print("erreur : session existante non vide : %s "
              "(--force pour écraser)" % session_dir, file=sys.stderr)
        return 7
    if args.force and os.path.isdir(session_dir):
        shutil.rmtree(session_dir)
    elif args.force and os.path.exists(session_dir):
        os.remove(session_dir)
    # Copie temporaire puis promotion : jamais de session à moitié écrite.
    tmp_dir = session_dir + ".tmp"
    if os.path.isdir(tmp_dir):
        shutil.rmtree(tmp_dir)
    os.makedirs(tmp_dir, exist_ok=True)

    infos = {}
    try:
        for leg in LEG_ORDER:
            leg_dst = os.path.join(tmp_dir, leg)
            detail = assemble_leg(run_dirs[leg], leg_dst)
            # log_path doit pointer vers la session finale, pas le tmp.
            if detail.get("log_path"):
                detail["log_path"] = os.path.join(
                    os.path.dirname(detail["log_path"]).replace(
                        os.path.abspath(tmp_dir), os.path.abspath(session_dir), 1),
                    os.path.basename(detail["log_path"]))
            infos[leg] = run_info(run_dirs[leg], leg, detail)
    except Exception as exc:
        print("erreur : copie impossible (%s)" % exc, file=sys.stderr)
        shutil.rmtree(tmp_dir, ignore_errors=True)
        return 1

    session = {
        "tag": args.tag,
        "assembled_at": datetime.now(timezone.utc).isoformat(),
        "tool": "forge-assemble-session",
        "legs": {leg: infos[leg] for leg in LEG_ORDER},
        "run_ids": [infos[leg]["run_id"] for leg in LEG_ORDER],
        "build_ids": [infos[leg]["build_id"] for leg in LEG_ORDER],
        "arms": {
            "A": {"build_ids": [infos["A1"]["build_id"], infos["A2"]["build_id"]],
                  "dll_md5": [infos["A1"]["dll_md5"], infos["A2"]["dll_md5"]]},
            "B": {"build_ids": [infos["B1"]["build_id"], infos["B2"]["build_id"]],
                  "dll_md5": [infos["B1"]["dll_md5"], infos["B2"]["dll_md5"]]},
        },
        "scenario": infos["A1"]["scenario"],
        "durations_s": {leg: infos[leg]["duration_s"] for leg in LEG_ORDER},
        "forge_verdicts": {leg: infos[leg]["forge_verdict"] for leg in LEG_ORDER},
        "notes": ["copies réelles (jamais de lien dur vers le NAS) ; "
                   "artefact absent = « donnée absente », jamais inventé"],
    }
    with open(os.path.join(tmp_dir, "session.json"), "w",
              encoding="utf-8") as fh:
        json.dump(session, fh, indent=2, ensure_ascii=False)
        fh.write("\n")

    lines = ["session assemblée : %s (forge-assemble-session, %s)"
             % (session_dir, session["assembled_at"])]
    for leg in LEG_ORDER:
        inf = infos[leg]
        art = inf["artifacts"]
        parts = []
        parts.append("frames.bin=%s" % ("oui (%d o)" % art["frames_bin"]["bytes"]
                                        if art["frames_bin"] else "ABSENT"))
        parts.append("ps3base.log=%s" % ("oui (%s)" % art["ps3base_log"]["name"]
                                         if art["ps3base_log"] else "ABSENT"))
        parts.append("frametimeline.csv=%s"
                     % ("oui" if art["frametimeline_csv"] else "ABSENT"))
        parts.append("images=%d" % len(art["images"]))
        lines.append("%s run=%s build=%s md5=%s scenario=%s duree_s=%s verdict_forge=%s | %s"
                     % (leg, inf["run_id"], inf["build_id"], inf["dll_md5"],
                        inf["scenario"], inf["duration_s"],
                        (inf["forge_verdict"] or {}).get("code", NA),
                        " ; ".join(parts)))
        for ab in art["absents"]:
            lines.append("  %s : %s" % (leg, ab))
    with open(os.path.join(tmp_dir, "session.log"), "w",
              encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")

    # Promotion atomique tmp → session (même système de fichiers).
    if os.path.isdir(session_dir):
        if not args.force:
            # course : apparu entre le contrôle et la copie — ne pas écraser.
            print("erreur : session apparue entre-temps : %s" % session_dir,
                  file=sys.stderr)
            shutil.rmtree(tmp_dir, ignore_errors=True)
            return 7
        shutil.rmtree(session_dir)
    os.rename(tmp_dir, session_dir)

    total = sum(infos[leg]["artifacts"]["frames_bin"]["bytes"]
                if infos[leg]["artifacts"]["frames_bin"] else 0
                for leg in LEG_ORDER)
    print("session assemblée : %s (A1/B1/B2/A2, frames.bin total %d o)"
          % (session_dir, total))
    if args.json:
        print(json.dumps(session, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
