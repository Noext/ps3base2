#!/usr/bin/env python3
"""Vérifie la file de test Xbox sur le partage NAS — en flux, une commande.

Usage :
  xbox-nas-verify.py [ID ...] [--queue FICHIER] [--json]
  xbox-nas-verify.py                 # sans ID : toute la file par défaut

Sans ID : lit `docs/perf/XBOX-TEST-QUEUE.md` (défaut, ou `--queue`). Avec
des IDs (build-ids, suffixe `.dll` toléré) : vérifie exactement ceux-là,
en enrichissant md5/taille/interdiction depuis la file si elle est lue.

Pour chaque entrée, lit la DLL sur le NAS en flux (`smbclient get
… /dev/stdout`, aucune copie locale, aucun serveur HTTP, aucun run) et
contrôle : présence, taille, md5, sentinelles de sonde (`sessionframes`,
`GOWA_FRAMES_HIST`, `env.txt`, `sessionframes armed`, ASCII + UTF-16LE)
et compteurs attendus déduits du JSON compagnon NAS (`dll`, `md5`,
`taille`/`size_bytes`, `fields_to_extract`, `strings_check`,
`hist_verify`).

Règles dures (NON-ARMABLE) :
  - objet < 1 Mo : « OBJET TROP PETIT — probablement un JSON compagnon » ;
  - JSON présent mais champ `dll` différent du nom de fichier attendu ;
  - build-id (file ou JSON) absent du nom de fichier ;
  - md5 ou taille lus différents de l'attendu (file, sinon JSON ;
    file ≠ JSON = refus aussi) ;
  - sonde requise absente : `sessionframes` + `sessionframes armed` +
    (`GOWA_FRAMES_HIST` ou `env.txt`) + tous les compteurs attendus.
    `env.txt` est rapporté mais informatif : l'armement réel est la
    sentinelle (les builds livrés ne lisent jamais env.txt).
  - ligne « interdite » de la file : jamais armable. En mode file elle
    est affichée pour mémoire et exclue du verdict global ; demandée
    explicitement, elle rend NON-ARMABLE.

Exit : 0 si tout ce qui compte est ARMABLE, 2 sinon, 1 usage/IO fatal.
NAS : `$XBOX_SMB_AUTH` ou `$SMB_AUTH` (déf. `/root/.config/xbox-smb-rw.auth`) —
sans auth lisible, `smbclient -N` ; `$XBOX_SMB_SHARE` ou `$SHARE`
(déf. `//192.168.100.100/xbox-dev`),
`$XBOX_SMB_DIR` (déf. `_candidates/gta`). Stdlib uniquement.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

ARM_NEEDLES = ("sessionframes", "GOWA_FRAMES_HIST", "env.txt",
               "sessionframes armed")
MIN_DLL = 1_000_000
DEF_SHARE = "//192.168.100.100/xbox-dev"
DEF_AUTH = "/root/.config/xbox-smb-rw.auth"
ALT_AUTH = "/root/.xbox-smb"
DEF_DIR = "_candidates/gta"
CHUNK = 1 << 20
HEX32 = re.compile(r"\b([0-9a-f]{32})\b")


class UsageParser(argparse.ArgumentParser):
    def error(self, message):  # argparse sort 2 par défaut : réservé à NON-ARMABLE
        self.print_usage(sys.stderr)
        print("%s: error: %s" % (self.prog, message), file=sys.stderr)
        raise SystemExit(1)


class IOErr(Exception):
    pass


# ---------------------------------------------------------------- NAS flux

def smb_base_args(share, auth):
    args = ["smbclient"]
    args += ["-A", auth] if auth else ["-N"]
    args.append(share)
    return args


def resolve_auth(explicit):
    """Chemin d'auth SMB ou None (-N). Explicite illisible = refus avant contact."""
    if explicit:
        if not os.access(explicit, os.R_OK):
            raise IOErr("auth SMB illisible : %s" % explicit)
        return explicit
    for cand in (DEF_AUTH, ALT_AUTH):
        if os.access(cand, os.R_OK):
            return cand
    return None


def nas_ls(name, share, auth, nas_dir):
    """Taille NAS de `name` (int), None si absent ; IOErr si listing impossible."""
    d, base = os.path.split(name)
    directory = d if d else nas_dir
    cmd = smb_base_args(share, auth) + ["-D", directory, "-c", "ls %s" % base]
    try:
        p = subprocess.run(cmd, capture_output=True, timeout=60, stdin=subprocess.DEVNULL)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise IOErr("ls NAS impossible (%s)" % exc)
    text = (p.stdout + p.stderr).decode("utf-8", "replace")
    if p.returncode != 0:
        if "NO_SUCH_FILE" in text or "OBJECT_NAME_NOT_FOUND" in text:
            return None
        raise IOErr("ls NAS refusé pour %s (rc=%d)" % (base, p.returncode))
    for line in text.splitlines():
        m = re.match(r"\s+(\S+)\s+A\s+(\d+)\s", line)
        if m and m.group(1).lower() == base.lower():
            return int(m.group(2))
    return None


def nas_get_stream(name, share, auth, nas_dir):
    """Processus smbclient écrivant le fichier NAS sur stdout (flux)."""
    d, base = os.path.split(name)
    directory = d if d else nas_dir
    cmd = smb_base_args(share, auth) + ["-D", directory, "-c",
                                        "get %s /dev/stdout" % base]
    try:
        return subprocess.Popen(cmd, stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL,
                                stdin=subprocess.DEVNULL)
    except OSError as exc:
        raise IOErr("smbclient illisible (%s)" % exc)


def nas_get_json(stem, share, auth, nas_dir):
    """JSON compagnon NAS : (doc ou None, présent). Petit fichier, lu en entier."""
    proc = nas_get_stream(stem + ".json", share, auth, nas_dir)
    out = proc.stdout.read((5 << 20) + 1) if proc.stdout else b""
    rc = proc.wait()
    if rc != 0 or not out or len(out) > (5 << 20):
        return None, False
    try:
        doc = json.loads(out.decode("utf-8", "replace"))
    except ValueError:
        return None, True
    return (doc if isinstance(doc, dict) else None), True


def scan_stream_md5(fobj, needles):
    """md5 + comptages (ascii, utf16le) par chaîne, blocs avec recouvrement."""
    enc = [(n.encode("ascii", "replace"), n.encode("utf-16-le"))
           for n in needles]
    maxlen = max(len(b) for pair in enc for b in pair) if enc else 1
    counts = {n: [0, 0] for n in needles}
    h = hashlib.md5()
    tail = b""
    total = 0
    while True:
        chunk = fobj.read(CHUNK)
        if not chunk:
            break
        total += len(chunk)
        h.update(chunk)
        buf = tail + chunk
        for i, n in enumerate(needles):
            for j, nb in enumerate(enc[i]):
                counts[n][j] += buf.count(nb) - tail.count(nb)
        tail = buf[-(maxlen - 1):] if maxlen > 1 else b""
    return counts, total, h.hexdigest()


# ---------------------------------------------------------------- file

def cell_build_id(cell):
    m = re.search(r"`([^`]+)`", cell)
    if m:
        return m.group(1).strip()
    tok = cell.strip().strip("`")
    if tok and not tok.startswith("—") and re.fullmatch(r"[A-Za-z0-9_.-]+", tok):
        return tok
    return None


def parse_queue(path):
    """Entrées des tableaux markdown : build-id, md5 attendu, taille, section."""
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            lines = fh.read().splitlines()
    except OSError as exc:
        raise IOErr("file illisible %s (%s)" % (path, exc))
    entries = []
    section = ""
    header = None
    for line in lines:
        s = line.strip()
        if s.startswith("## "):
            section = s[3:].strip().lower()
            header = None
            continue
        if not s.startswith("|"):
            continue
        cells = [c.strip() for c in s.strip("|").split("|")]
        low = [c.lower() for c in cells]
        if any("---" in c for c in cells):
            continue
        if any("build" in c for c in low):
            header = low
            continue
        if header is None:
            continue

        def idx(*keys):
            for i, h in enumerate(header):
                if any(h.startswith(k) for k in keys):
                    return i
            return None

        i_id = idx("build")
        if i_id is None or i_id >= len(cells):
            continue
        i_md5, i_size = idx("md5"), idx("taille")
        md5_att = md5_note = None
        if i_md5 is not None and i_md5 < len(cells):
            cell = cells[i_md5]
            m = HEX32.search(cell)
            if m:
                first = cell.strip().strip("`").split()[0] if cell.strip() else ""
                if first.lower() == m.group(1):
                    md5_att = m.group(1)
                else:
                    md5_note = m.group(1)
        size_att = None
        if i_size is not None and i_size < len(cells):
            m = re.search(r"(\d[\d ]*)", cells[i_size])
            if m:
                size_att = int(m.group(1).replace(" ", ""))
        i_var = idx("variante")
        entries.append({
            "id": cell_build_id(cells[i_id]),
            "variante": cells[i_var] if i_var is not None and i_var < len(cells) else "",
            "md5_attendu": md5_att,
            "md5_note": md5_note,
            "taille_attendue": size_att,
            "statut": cells[-1],
            "interdite": ("interdit" in section or "obsolète" in section
                          or "obsolete" in section),
            "section": section,
        })
    return entries


def default_queue_candidates(script_dir):
    cands = []
    env = os.environ.get("XBOX_TEST_QUEUE")
    if env:
        cands.append(env)
    cands.append(os.path.join(script_dir, "..", "docs", "perf",
                              "XBOX-TEST-QUEUE.md"))
    cands.append(os.path.join("docs", "perf", "XBOX-TEST-QUEUE.md"))
    cands.append(os.path.join(script_dir, "..", "..", "docs", "perf",
                              "XBOX-TEST-QUEUE.md"))
    return cands


def find_queue(explicit, script_dir):
    if explicit:
        return explicit
    for cand in default_queue_candidates(script_dir):
        if cand and os.path.exists(cand):
            return os.path.normpath(cand)
    return None


# ---------------------------------------------------------------- JSON

def expected_counters(doc, build_id):
    """Compteurs attendus : préfixe de log (fte), env PS3BASE_* revendiqués, build-id."""
    out = []

    def add(tok):
        tok = (tok or "").strip().strip("`'\"")
        if tok and tok not in out and tok not in ARM_NEEDLES:
            out.append(tok)

    fte = doc.get("fields_to_extract")
    texts = []
    if isinstance(fte, dict):
        texts.append(str(fte.get("log_prefix") or ""))
        texts.append(str(fte.get("line") or ""))
    elif isinstance(fte, list):
        texts += [x for x in fte if isinstance(x, str)]
    for text in texts:
        m = re.match(r"\s*([A-Za-z][\w]*:)", text)
        if m:
            add(m.group(1))
    for key in ("strings_check", "hist_verify"):
        for tok in re.findall(r"\b(PS3BASE_[A-Z][A-Z0-9_]*)\b",
                              str(doc.get(key) or "")):
            add(tok)
    if build_id:
        add(build_id)
    return out[:8]


def doc_size(doc):
    for k in ("taille", "size_bytes", "size"):
        v = doc.get(k)
        if isinstance(v, int) and v > 0:
            return v
    return None


# ---------------------------------------------------------------- vérif

def sentinel_view(counts):
    view = {}
    for n in ARM_NEEDLES:
        a, u = counts.get(n, (0, 0))
        view[n] = {"ascii": a, "utf16": u, "present": (a + u) > 0}
    return view


def verify_entry(entry, share, auth, nas_dir, explicite):
    """entry : dict file (id/md5/taille/interdite) ; explicite=demandé en argument."""
    bid = entry.get("id")
    fname = (bid + ".dll") if bid else None
    row = {
        "id": bid, "fichier": fname, "present": None,
        "taille_attendue": entry.get("taille_attendue"),
        "taille_lue": None, "md5_attendu": entry.get("md5_attendu"),
        "md5_lu": None, "json_present": False, "json_dll": None,
        "sentinelles": {}, "compteurs": [],
        "verdict": "NON-ARMABLE", "motif": "",
        "compte_exit": bool(explicite) or not entry.get("interdite"),
    }
    if bid is None:
        row["motif"] = "aucun build-id dans la file — non livrée, rien à vérifier"
        return row
    if bid not in fname:
        row["motif"] = "nom %s sans le build-id %s" % (fname, bid)
        row["present"] = False
        return row
    print("  [%s] ls NAS…" % bid, file=sys.stderr, flush=True)
    ls_size = nas_ls(fname, share, auth, nas_dir)
    if ls_size is None:
        row["present"] = False
        row["motif"] = "ABSENT du NAS (%s/%s)" % (nas_dir, fname)
        return row
    row["present"] = True
    if entry.get("interdite"):
        row["taille_lue"] = ls_size
        row["motif"] = ("interdite — ne jamais lancer (file) ; "
                        "présence seule vérifiée, DLL non lue en flux")
        return row

    doc, json_seen = nas_get_json(bid, share, auth, nas_dir)
    row["json_present"] = json_seen
    fails = []
    counters = []
    if json_seen and doc is None:
        fails.append("JSON compagnon présent mais illisible")
    if doc is not None:
        row["json_dll"] = doc.get("dll")
        dll_field = str(doc.get("dll") or "")
        if not dll_field or os.path.basename(dll_field).lower() != fname.lower():
            fails.append("JSON dll=%r ≠ fichier %s" % (dll_field, fname))
        jbid = str(doc.get("build_id") or "")
        if jbid and jbid not in fname:
            fails.append("build-id JSON %s absent du nom %s" % (jbid, fname))
        jmd5 = str(doc.get("md5") or "").lower() or None
        if jmd5 and HEX32.fullmatch(jmd5):
            if row["md5_attendu"] and row["md5_attendu"] != jmd5:
                fails.append("md5 file %s ≠ md5 JSON %s"
                             % (row["md5_attendu"], jmd5))
            row["md5_attendu"] = row["md5_attendu"] or jmd5
        if row["taille_attendue"] is None:
            row["taille_attendue"] = doc_size(doc)
        counters = expected_counters(doc, bid)

    needles = list(ARM_NEEDLES) + [c for c in counters if c not in ARM_NEEDLES]
    if bid not in needles:
        needles.append(bid)
    print("  [%s] flux %s…" % (bid, fname), file=sys.stderr, flush=True)
    proc = nas_get_stream(fname, share, auth, nas_dir)
    if proc.stdout is None:
        raise IOErr("flux NAS indisponible pour %s" % fname)
    try:
        counts, total, md5_lu = scan_stream_md5(proc.stdout, needles)
    finally:
        try:
            proc.stdout.close()
        except Exception:
            pass
        rc_stream = proc.wait()
    row["taille_lue"] = total
    row["md5_lu"] = md5_lu
    row["sentinelles"] = sentinel_view(counts)
    row["compteurs"] = [
        {"chaine": c, "ascii": counts.get(c, (0, 0))[0],
         "utf16": counts.get(c, (0, 0))[1],
         "present": sum(counts.get(c, (0, 0))) > 0}
        for c in counters]

    if rc_stream != 0:
        fails.append("flux interrompu (smbclient rc=%d)" % rc_stream)
    if total < MIN_DLL:
        fails.append("OBJET TROP PETIT — probablement un JSON compagnon "
                     "(%d o < %d)" % (total, MIN_DLL))
    if row["md5_attendu"] and md5_lu != row["md5_attendu"]:
        fails.append("md5 lu %s ≠ attendu %s" % (md5_lu, row["md5_attendu"]))
    if row["taille_attendue"] is not None and total != row["taille_attendue"]:
        fails.append("taille lue %d ≠ attendue %d" % (total, row["taille_attendue"]))
    sv = row["sentinelles"]
    if not sv["sessionframes"]["present"]:
        fails.append("sentinelle sessionframes absente")
    if not sv["sessionframes armed"]["present"]:
        fails.append("« sessionframes armed » absent")
    if not (sv["GOWA_FRAMES_HIST"]["present"] or sv["env.txt"]["present"]):
        fails.append("ni GOWA_FRAMES_HIST ni env.txt")
    missing = [c["chaine"] for c in row["compteurs"] if not c["present"]]
    if missing:
        fails.append("compteur(s) absent(s) : %s" % ", ".join(missing))
    if bid not in fname:
        fails.append("nom %s sans le build-id %s" % (fname, bid))

    if fails:
        row["motif"] = "; ".join(fails)
    else:
        row["verdict"] = "ARMABLE"
        row["motif"] = "prêt — md5+taille conformes, sentinelles et compteurs présents"
        if doc is None:
            row["motif"] += " ; JSON absent : compteurs non vérifiés"
        if entry.get("md5_note"):
            row["motif"] += " ; md5 file en note locale : %s" % entry["md5_note"]
    return row


def sentinel_text(row):
    sv = row.get("sentinelles") or {}
    if not sv:
        return "—"

    def yn(n):
        return "+" if sv.get(n, {}).get("present") else "-"

    txt = "SF%s GOWA%s ENV%s ARM%s" % (yn("sessionframes"),
                                      yn("GOWA_FRAMES_HIST"),
                                      yn("env.txt"),
                                      yn("sessionframes armed"))
    cpt = row.get("compteurs") or []
    if cpt:
        txt += " cpt %d/%d" % (sum(1 for c in cpt if c["present"]), len(cpt))
    return txt


def print_rows(rows, as_json, meta):
    if as_json:
        print(json.dumps(dict(meta, resultats=rows), ensure_ascii=False, indent=1))
        return
    print("Partage %s — %s (flux SMB, lecture seule)" % (meta["share"], meta["nas_dir"]))
    fmt = "%-26s %-10s %-12s %-34s %-34s %-24s %-12s %s"
    print(fmt % ("id", "présent", "taille", "md5 attendu", "md5 lu",
                 "sentinelles", "verdict", "motif"))
    for r in rows:
        if r["present"] is None:
            pres = "—"
        elif r["present"]:
            pres = "oui"
        else:
            pres = "ABSENT"
        taille = "{:,}".format(r["taille_lue"]) if r["taille_lue"] is not None else "—"
        print(fmt % (r["id"] or "(sans build-id)", pres, taille,
                     r["md5_attendu"] or "—", r["md5_lu"] or "—",
                     sentinel_text(r), r["verdict"], r["motif"]))


# ---------------------------------------------------------------- main

def main(argv=None):
    ap = UsageParser(description="Vérifie la file de test Xbox sur le NAS "
                                 "(flux, aucun run).")
    ap.add_argument("ids", nargs="*", metavar="ID",
                    help="build-ids à vérifier (défaut : toute la file)")
    ap.add_argument("--queue", help="file XBOX-TEST-QUEUE.md (défaut : "
                    "docs/perf/XBOX-TEST-QUEUE.md près du script)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--share", default=os.environ.get("XBOX_SMB_SHARE")
                    or os.environ.get("SHARE") or DEF_SHARE)
    ap.add_argument("--auth", default=os.environ.get("XBOX_SMB_AUTH")
                    or os.environ.get("SMB_AUTH"))
    ap.add_argument("--nas-dir", default=os.environ.get("XBOX_SMB_DIR") or DEF_DIR)
    args = ap.parse_args(argv)
    script_dir = os.path.dirname(os.path.abspath(__file__))
    try:
        auth = resolve_auth(args.auth)
        queue_path = find_queue(args.queue, script_dir)
        entries = []
        by_id = {}
        if queue_path or args.queue:
            if not queue_path:
                raise IOErr("file introuvable : %s" % args.queue)
            entries = parse_queue(queue_path)
            by_id = {e["id"]: e for e in entries if e["id"]}
        elif not args.ids:
            raise IOErr("aucune file trouvée (ni --queue, ni "
                        "docs/perf/XBOX-TEST-QUEUE.md)")

        wanted = []
        seen = set()
        for raw in args.ids:
            bid = os.path.basename(raw)
            if bid.lower().endswith(".dll"):
                bid = bid[:-4]
            if bid and bid not in seen:
                seen.add(bid)
                wanted.append(bid)
        if wanted:
            plan = []
            for bid in wanted:
                base = dict(by_id.get(bid) or {"id": bid})
                base["id"] = bid
                plan.append((base, True))
        else:
            plan = [(e, False) for e in entries]
        if not plan:
            raise IOErr("aucune entrée à vérifier")
        if not _which("smbclient"):
            raise IOErr("smbclient absent du PATH")

        rows = [verify_entry(e, args.share, auth, args.nas_dir, exp)
                for e, exp in plan]
    except IOErr as exc:
        print("erreur : %s" % exc, file=sys.stderr)
        return 1
    except BrokenPipeError:
        return 1

    affecting = [r for r in rows if r["compte_exit"]]
    code = 0 if affecting and all(r["verdict"] == "ARMABLE" for r in affecting) else 2
    meta = {"queue": queue_path, "share": args.share, "nas_dir": args.nas_dir,
            "auth": auth, "code": code,
            "tous_prets": code == 0,
            "resume": {"total": len(rows),
                       "armable": sum(1 for r in rows if r["verdict"] == "ARMABLE"),
                       "compte_exit": len(affecting)}}
    print_rows(rows, args.json, meta)
    if not args.json:
        print("Verdict global : %s (exit %d)" % ("PRÊT" if code == 0 else "NON PRÊT", code))
    return code


def _which(prog):
    for d in os.environ.get("PATH", "").split(os.pathsep):
        if d and os.access(os.path.join(d, prog), os.X_OK):
            return True
    return False


if __name__ == "__main__":
    raise SystemExit(main())
