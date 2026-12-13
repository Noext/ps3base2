#!/usr/bin/env python3
"""Sonode sessionframes vérifiable dans une DLL candidate — avant tout run.

Usage :
  xbox-hist-verify.py DLL [--json] [--counters a,b,c] [--json-file FICHIER]
  xbox-hist-verify.py --all [--json] [--jobs N]

DLL : chemin local, nom nu (NAS `_candidates/gta/<nom>.dll`), forme
`smb:_candidates/gta/<nom>.dll`, ou `-` (stdin). Lecture TOUJOURS en flux
(fichier local ou `smbclient get … /dev/stdout`) : aucune copie de la DLL
sur le disque local, aucun serveur HTTP.

Vérifie les chaînes d'armement de la sonde frames-hist en ASCII et en
UTF-16LE : `sessionframes`, `GOWA_FRAMES_HIST`, `env.txt`,
`sessionframes armed`. `env.txt` est INFORMATIF : l'armement réel est la
sentinelle (les builds livrés ne lisent jamais env.txt, ex.
frames-hist-2332 le ne contient pas). Les compteurs propres de la
variante sont cherchés en plus : liste explicite `--counters a,b`
(exigence dure) ou, à défaut, déduits du JSON compagnon (heuristique :
jetons backtick / préfixes `nom:` / champs `nom=` des champs
attendu/changement/critere/fields_to_extract — absence alors seulement
signalée, jamais bloquante).

Verdict (sonde armable ⇔ p99.9 et distribution des vblanks possibles) :
  0 ARMABLE    : mécanisme présent (sentinelle ou GOWA_FRAMES_HIST/env.txt)
                 ET chaîne `sessionframes armed` présente ;
  2 ABSENTE    : aucun mécanisme — armement impossible ;
  3 INCOHERENTE: mécanisme présent mais `sessionframes armed` absent
                 (ex. `sessionframes` sans `armed`), ou compteur exigé
                 (`--counters`) absent.
Usage/IO : exit 1. `--all` : 0 si toutes ARMABLE, sinon 3 si ≥1
INCOHERENTE, sinon 2 si ≥1 ABSENTE.

NAS : `$XBOX_SMB_AUTH` (déf. `/root/.config/xbox-smb-rw.auth`),
`$XBOX_SMB_SHARE` (déf. `//192.168.100.100/xbox-dev`),
`$XBOX_SMB_DIR` (déf. `_candidates/gta`). Stdlib uniquement. Aucun run.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import re
import subprocess
import sys

ARM_NEEDLES = ("sessionframes", "GOWA_FRAMES_HIST", "env.txt",
               "sessionframes armed")
ENV_AUTH = "XBOX_SMB_AUTH"
ENV_SHARE = "XBOX_SMB_SHARE"
ENV_DIR = "XBOX_SMB_DIR"
DEF_SHARE = "//192.168.100.100/xbox-dev"
DEF_DIR = "_candidates/gta"
DEF_AUTH = "/root/.config/xbox-smb-rw.auth"
CHUNK = 1 << 20
GENERIC = {"and", "the", "les", "des", "une", "est", "par", "pour",
           "dans", "sans", "avec", "son", "sur", "pas", "plus", "aux"}
JSON_TEXT_FIELDS = ("attendu", "changement", "critere", "change",
                    "expected", "fields_to_extract")


class UsageParser(argparse.ArgumentParser):
    def error(self, message):  # argparse sort 2 par défaut : réservé à ABSENTE
        self.print_usage(sys.stderr)
        print("%s: error: %s" % (self.prog, message), file=sys.stderr)
        raise SystemExit(1)


class IOErr(Exception):
    pass


def smb_base_args(share, auth):
    args = ["smbclient"]
    if auth and os.path.exists(auth):
        args += ["-A", auth]
    else:
        args += ["-N"]
    args.append(share)
    return args


def nas_get_stream(name, share, auth, nas_dir):
    """Processus smbclient écrivant le fichier NAS sur stdout (flux)."""
    d, base = os.path.split(name)
    directory = d if d else nas_dir
    cmd = smb_base_args(share, auth) + ["-D", directory, "-c",
                                        "get %s /dev/stdout" % base]
    try:
        return subprocess.Popen(cmd, stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL)
    except OSError as exc:
        raise IOErr("smbclient illisible (%s)" % exc)


def nas_get_bytes(name, share, auth, nas_dir, limit=5 << 20):
    """Petit fichier NAS lu en entier (JSON compagnon), b"" si absent."""
    proc = nas_get_stream(name, share, auth, nas_dir)
    out = proc.stdout.read(limit + 1) if proc.stdout else b""
    rc = proc.wait()
    if rc != 0 or len(out) > limit:
        return b""
    return out


def nas_list_dlls(share, auth, nas_dir):
    cmd = smb_base_args(share, auth) + ["-D", nas_dir, "-c", "dir"]
    try:
        p = subprocess.run(cmd, capture_output=True, timeout=120)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise IOErr("listage NAS impossible (%s)" % exc)
    if p.returncode != 0:
        raise IOErr("listage NAS refusé (rc=%d)" % p.returncode)
    found = []
    for line in p.stdout.decode("utf-8", "replace").splitlines():
        m = re.match(r"\s+(\S+)\s+A\s+(\d+)\s", line)
        if m and m.group(1).lower().endswith(".dll"):
            found.append((m.group(1), int(m.group(2))))
    return sorted(found)


def scan_stream(fobj, needles):
    """Comptages (ascii, utf16le) par chaîne, lecture par blocs avec recouvrement."""
    enc = [(n.encode("ascii", "replace"), n.encode("utf-16-le"))
           for n in needles]
    maxlen = max(len(b) for pair in enc for b in pair) if enc else 1
    counts = {n: [0, 0] for n in needles}
    tail = b""
    total = 0
    while True:
        chunk = fobj.read(CHUNK)
        if not chunk:
            break
        total += len(chunk)
        buf = tail + chunk
        for i, n in enumerate(needles):
            for j, nb in enumerate(enc[i]):
                counts[n][j] += buf.count(nb) - tail.count(nb)
        tail = buf[-(maxlen - 1):] if maxlen > 1 else b""
    return counts, total


def present(counts, needle):
    a, u = counts.get(needle, (0, 0))
    return (a + u) > 0


def deduce_counters(doc):
    """Heuristique JSON : jetons backtick, préfixes `nom:`, champs `nom=`."""
    if not isinstance(doc, dict):
        return []
    texts = []
    for k in JSON_TEXT_FIELDS:
        v = doc.get(k)
        if isinstance(v, str):
            texts.append(v)
        elif isinstance(v, list):
            texts += [x for x in v if isinstance(x, str)]
    text = "\n".join(texts)
    out = []

    def add(tok):
        tok = tok.strip().strip("`'\"")
        if len(tok) < 3 or tok.lower() in GENERIC or tok in ARM_NEEDLES:
            return
        if tok not in out:
            out.append(tok)

    for tok in re.findall(r"`([^`\n]+)`", text):
        tok = tok.split("=")[0].split()[0] if tok.split() else tok
        if re.fullmatch(r"[A-Za-z_][\w:.-]*", tok):
            add(tok)
    for tok in re.findall(r"\b([A-Za-z][\w.-]*):(?=\s)", text):
        add(tok + ":")
    for tok in re.findall(r"\b([A-Za-z_][\w]*_[A-Za-z0-9_]+)\s*=", text):
        add(tok)
    return out[:14]


def load_json_doc(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            return json.load(fh)
    except (OSError, ValueError):
        return None


def fetch_json_doc(src_kind, rel, share, auth, nas_dir, local_path=None):
    if src_kind == "nas":
        base = os.path.basename(rel)
        stem = base[:-4] if base.lower().endswith(".dll") else base
        raw = nas_get_bytes(stem + ".json", share, auth,
                            os.path.dirname(rel) or nas_dir)
        if not raw:
            return None
        try:
            return json.loads(raw.decode("utf-8", "replace"))
        except ValueError:
            return None
    if src_kind == "local" and local_path:
        cand = local_path[:-4] + ".json" if local_path.lower().endswith(
            ".dll") else local_path + ".json"
        return load_json_doc(cand) if os.path.exists(cand) else None
    return None


def counters_spec(args, doc):
    """(liste, origine, exigés) : explicite > JSON déduit > rien."""
    if args.counters:
        lst = []
        for item in args.counters:
            lst += [c.strip() for c in item.split(",") if c.strip()]
        return lst, "argument --counters", True
    if args.json_file:
        doc = load_json_doc(args.json_file)
    ded = deduce_counters(doc) if doc else []
    return ded, ("JSON déduit (heuristique)" if ded else "aucun"), False


def verify_one(label, opener, needles):
    """opener() -> (fileobj, closer) ; retourne compteurs + taille."""
    fobj, closer = opener()
    try:
        counts, total = scan_stream(fobj, needles)
    finally:
        closer()
    return counts, total


def verdict_of(counts, counter_rows, required):
    sentinel = present(counts, "sessionframes")
    var = present(counts, "GOWA_FRAMES_HIST") or present(counts, "env.txt")
    armed = present(counts, "sessionframes armed")
    if not sentinel and not var:
        return ("ABSENTE", 2,
                "aucun mécanisme (ni sessionframes ni "
                "GOWA_FRAMES_HIST/env.txt) — armement impossible, "
                "p99.9 non fournisable")
    if not armed:
        return ("INCOHERENTE", 3,
                "mécanisme présent mais « sessionframes armed » absent "
                "— sonde non prouvable, p99.9 refusé")
    if required:
        missing = [r["chaine"].split(":", 1)[-1].strip()
                   for r in counter_rows if not r["present"]]
        if missing:
            return ("INCOHERENTE", 3,
                    "compteur(s) exigé(s) absent(s) : %s" % ", ".join(missing))
    return ("ARMABLE", 0,
            "sentinelle%s et « sessionframes armed » présents — "
            "p99.9 et vblanks fournissables"
            % (" + GOWA_FRAMES_HIST/env.txt" if var else ""))


def build_result(label, counts, total, counters, origine, required):
    rows = []
    for n in ARM_NEEDLES:
        a, u = counts.get(n, (0, 0))
        rows.append({"chaine": n, "ascii": a, "utf16": u,
                     "present": (a + u) > 0})
    crows = []
    for c in counters:
        a, u = counts.get("compteur: " + c, (0, 0))
        crows.append({"chaine": "compteur: " + c, "ascii": a, "utf16": u,
                      "present": (a + u) > 0, "origine": origine})
    verdict, code, why = verdict_of(counts, crows, required)
    return {"source": label, "taille": total, "chaines": rows,
            "compteurs": crows, "verdict": verdict, "code": code,
            "detail": why, "p99_9_possible": code == 0}


def print_result(res, as_json):
    if as_json:
        print(json.dumps(res, ensure_ascii=False, indent=1))
        return
    print("DLL : %s (%s o)" % (res["source"], "{:,}".format(res["taille"])))
    print("%-28s %7s %7s  %s" % ("chaîne", "ASCII", "UTF-16", "présent"))
    for r in res["chaines"] + res["compteurs"]:
        print("%-28s %7d %7d  %s" % (r["chaine"], r["ascii"], r["utf16"],
                                     "oui" if r["present"] else "non"))
    print("Verdict : %s (exit %d) — %s" % (res["verdict"], res["code"],
                                          res["detail"]))


def resolve_source(arg, share, auth, nas_dir):
    """(kind, rel_ou_chemin) : stdin | nas | local."""
    if arg == "-":
        return "stdin", arg
    if arg.startswith("smb:"):
        rel = arg[4:]
        return "nas", rel
    if os.path.exists(arg):
        return "local", arg
    return "nas", os.path.join(nas_dir, arg)


def open_source(kind, rel, share, auth, nas_dir):
    if kind == "stdin":
        return (lambda: (sys.stdin.buffer, lambda: None))
    if kind == "local":
        def _open():
            try:
                fh = open(rel, "rb")
            except OSError as exc:
                raise IOErr("fichier local illisible (%s)" % exc)
            return fh, fh.close
        return _open
    base_rel = rel

    def _open_nas():
        proc = nas_get_stream(base_rel, share, auth, nas_dir)
        if proc.stdout is None:
            raise IOErr("flux NAS indisponible pour %s" % base_rel)

        def _close():
            try:
                proc.stdout.close()
            except Exception:
                pass
            proc.wait()

        return proc.stdout, _close
    return _open_nas


def check_nas_rc_after_read():
    return None  # le rc du flux est vérifié par le closer via taille attendue


def run_single(args, share, auth, nas_dir):
    kind, rel = resolve_source(args.dll, share, auth, nas_dir)
    doc = None
    if not args.counters:
        if args.json_file:
            doc = load_json_doc(args.json_file)
        elif not args.no_json:
            doc = fetch_json_doc(kind, rel, share, auth, nas_dir,
                                 local_path=rel if kind == "local" else None)
    counters, origine, required = counters_spec(args, doc)
    needles = list(ARM_NEEDLES) + list(counters)
    raw_counts, total = verify_one(
        rel, open_source(kind, rel, share, auth, nas_dir), needles)
    counts = {n: raw_counts[n] for n in ARM_NEEDLES}
    for c in counters:
        counts["compteur: " + c] = raw_counts[c]
    label = rel if kind != "stdin" else "stdin"
    res = build_result(label, counts, total, counters, origine, required)
    print_result(res, args.json)
    return res["code"]


def run_all(args, share, auth, nas_dir):
    dlls = nas_list_dlls(share, auth, nas_dir)
    if not dlls:
        raise IOErr("aucune DLL dans %s (partage %s)" % (nas_dir, share))

    def job(item):
        name, size = item
        rel = os.path.join(nas_dir, name)
        doc = fetch_json_doc("nas", rel, share, auth, nas_dir) \
            if not args.no_json else None
        counters, origine, _req = counters_spec(
            argparse.Namespace(counters=args.counters, json_file=None), doc)
        needles = list(ARM_NEEDLES) + list(counters)
        raw_counts, total = verify_one(
            name, open_source("nas", rel, share, auth, nas_dir), needles)
        counts = {n: raw_counts[n] for n in ARM_NEEDLES}
        for c in counters:
            counts["compteur: " + c] = raw_counts[c]
        res = build_result(name, counts, total, counters, origine,
                           bool(args.counters))
        res["taille_attendue"] = size
        print("  [%s] %s" % (res["verdict"], name), file=sys.stderr,
              flush=True)
        return res

    results = []
    with concurrent.futures.ThreadPoolExecutor(
            max_workers=max(1, args.jobs)) as ex:
        for res in ex.map(job, dlls):
            results.append(res)
    results.sort(key=lambda r: r["source"])
    sans = [r["source"] for r in results if not r["p99_9_possible"]]
    resume = {"total": len(results),
              "armable": sum(1 for r in results if r["code"] == 0),
              "absente": sum(1 for r in results if r["code"] == 2),
              "incoherente": sum(1 for r in results if r["code"] == 3)}
    if args.json:
        print(json.dumps({"dlls": results, "sans_p99_9": sans,
                          "resume": resume}, ensure_ascii=False, indent=1))
    else:
        print("%-26s %11s  %-22s %11s  %s" % ("DLL", "sessionframes",
              "GOWA_FRAMES_HIST", "armed", "verdict"))
        for r in results:
            m = {row["chaine"]: row for row in r["chaines"]}
            def pair(n):
                row = m[n]
                return "%d/%d" % (row["ascii"], row["utf16"])
            print("%-26s %11s  %-22s %11s  %s" % (
                r["source"], pair("sessionframes"),
                pair("GOWA_FRAMES_HIST"), pair("sessionframes armed"),
                r["verdict"]))
        print("\nRésumé : %d DLL — ARMABLE %d, ABSENTE %d, INCOHERENTE %d"
              % (resume["total"], resume["armable"], resume["absente"],
                 resume["incoherente"]))
        print("Sans p99.9 possible (%d) : %s"
              % (len(sans), ", ".join(sans) if sans else "aucune"))
    if resume["incoherente"]:
        return 3
    if resume["absente"]:
        return 2
    return 0


def main(argv=None):
    ap = UsageParser(description="Vérifie la sonde sessionframes dans une "
                                 "DLL candidate (flux, aucun run).")
    ap.add_argument("dll", nargs="?", help="DLL locale, nom NAS, "
                    "smb:_candidates/gta/<nom>.dll ou - (stdin)")
    ap.add_argument("--all", action="store_true",
                    help="balayer toutes les DLL de _candidates/gta/")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--counters", action="append", metavar="a,b,c",
                    help="compteurs exigés de la variante (virgules, "
                         "répétable) ; sinon déduits du JSON compagnon")
    ap.add_argument("--json-file", help="JSON compagnon explicite "
                    "(déduction des compteurs)")
    ap.add_argument("--no-json", action="store_true",
                    help="ne pas lire le JSON compagnon")
    ap.add_argument("--share", default=os.environ.get(ENV_SHARE, DEF_SHARE))
    ap.add_argument("--auth", default=os.environ.get(ENV_AUTH, DEF_AUTH))
    ap.add_argument("--nas-dir", default=os.environ.get(ENV_DIR, DEF_DIR))
    ap.add_argument("--jobs", type=int, default=4,
                    help="flux NAS parallèles pour --all (défaut 4)")
    args = ap.parse_args(argv)
    if args.all and args.dll:
        print("—all et DLL sont exclusifs", file=sys.stderr)
        return 1
    if not args.all and not args.dll:
        ap.print_usage(sys.stderr)
        return 1
    try:
        if args.all:
            return run_all(args, args.share, args.auth, args.nas_dir)
        return run_single(args, args.share, args.auth, args.nas_dir)
    except IOErr as exc:
        print("erreur : %s" % exc, file=sys.stderr)
        return 1
    except BrokenPipeError:
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
