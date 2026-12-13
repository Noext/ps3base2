#!/usr/bin/env python3
"""Client HTTP forge (service http://192.168.100.184:8000, API /api/runs).

Règles dures : une soumission = un run (POST exécuté exactement une fois,
aucun retry de soumission, même en cas d'erreur transport — vérifier la
file avant toute resoumission explicite), jeton uniquement via FORGE_TOKEN
(env), écritures uniquement sous forge-runs/. Voir docs/perf/FORGE-CLIENT.md.
Sorties : 0 ok/done · 1 failed/rejeté 422 · 2 aborted (wait) · 3 timeout
local de wait · 4 service injoignable · 5 auth · 6 introuvable · 7 conflit ·
8 protocole/artefact corrompu · 64 usage.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
from pathlib import Path

DEFAULT_URL = "http://192.168.100.184:8000"
TERMINAL_DONE = "done"
TERMINAL_FAILED = "failed"
TERMINAL_ABORTED = "aborted"
KIND_DIRS = {
    "screenshot": "screenshots", "shot": "screenshots", "image": "screenshots",
    "photo": "screenshots", "log": "logs", "logs": "logs",
    "frames": "frames", "frame": "frames", "frames_bin": "frames",
    "trace": "traces", "tracés": "traces", "frametimeline": "traces",
    "frametimeline_csv": "traces", "mirrorphases": "traces", "timeline": "traces",
    "report": "reports", "rapport": "reports", "manifest": "reports",
    "summary": "reports", "other": "reports", "dll": "reports",
}


class ForgeError(Exception):
    def __init__(self, exit_code, code, message, http_status=None):
        super().__init__(message)
        self.exit_code = exit_code
        self.code = code
        self.message = message
        self.http_status = http_status


class UsageParser(argparse.ArgumentParser):
    def error(self, message):
        print(f"forge-client: erreur d'usage: {message}", file=sys.stderr)
        raise SystemExit(64)


def base_url(args) -> str:
    url = getattr(args, "url", None) or os.environ.get("FORGE_URL") or DEFAULT_URL
    return url.rstrip("/")


def token() -> str:
    return (os.environ.get("FORGE_TOKEN") or "").strip()


def exit_for_http(status: int) -> int:
    if status in (401, 403):
        return 5
    if status == 404:
        return 6
    if status == 409:
        return 7
    if status == 422:
        return 1
    if status == 400:
        return 64
    if status == 408 or status == 429 or status >= 500:
        return 4
    return 8


def code_for_http(status: int) -> str:
    return {5: "UNAUTHORIZED", 6: "NOT_FOUND", 7: "CONFLICT", 1: "VALIDATION_FAILED",
            64: "USAGE", 4: "SERVICE_UNREACHABLE"}.get(exit_for_http(status), "PROTOCOL_ERROR")


def http_request(args, method, path, body_obj=None, binary=False):
    """Un seul essai HTTP. Retourne (status, données) ; lève ForgeError sinon."""
    url = base_url(args) + path
    data = None
    headers = {"Accept": "application/json"}
    tok = token()
    if tok:
        headers["Authorization"] = f"Bearer {tok}"
    if body_obj is not None:
        data = json.dumps(body_obj).encode("utf-8")
        headers["Content-Type"] = "application/json"
        headers["Idempotency-Key"] = str(uuid.uuid4())
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    timeout = max(1, int(getattr(args, "http_timeout", 30) or 30))
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            status = resp.status
            if binary:
                return resp  # contexte fermé par l'appelant via with externe non possible : lu ci-dessous
            raw = resp.read()
    except urllib.error.HTTPError as e:
        raw = e.read() if hasattr(e, "read") else b""
        detail = ""
        try:
            parsed = json.loads(raw.decode("utf-8", "replace"))
            detail = str(parsed.get("error") or parsed.get("message") or parsed)[:500]
        except Exception:
            detail = raw.decode("utf-8", "replace")[:500]
        raise ForgeError(exit_for_http(e.code), code_for_http(e.code),
                         f"HTTP {e.code} sur {method} {path}: {detail}", e.code) from e
    except (urllib.error.URLError, TimeoutError, OSError) as e:
        ambiguous = "POST" in method
        hint = (" POST ambigu : le run a pu être créé ; vérifiez `runs` avant toute resoumission."
                if ambiguous else "")
        raise ForgeError(4, "SERVICE_UNREACHABLE",
                         f"service injoignable ({url}) : {e}.{hint}") from e
    if binary:
        raise ForgeError(8, "PROTOCOL_ERROR", "réponse binaire inattendue")
    if not raw:
        return status, None
    try:
        return status, json.loads(raw.decode("utf-8"))
    except Exception as e:
        raise ForgeError(8, "PROTOCOL_ERROR", f"réponse non JSON de {path}") from e


def http_get_json(args, path):
    return http_request(args, "GET", path)[1]


def emit(data, args, code_hint=None):
    """--json : un seul objet JSON sur stdout. Sinon impression humaine de repli."""
    if getattr(args, "json", False):
        print(json.dumps(data, ensure_ascii=False))
    else:
        print(json.dumps(data, ensure_ascii=False, indent=2) if isinstance(data, (dict, list))
              else str(data))


def emit_error(err: ForgeError, args):
    payload = {"schema_version": 1,
               "error": {"code": err.code, "message": err.message,
                         "exit_code": err.exit_code, "http_status": err.http_status}}
    if getattr(args, "json", False):
        print(json.dumps(payload, ensure_ascii=False))
    else:
        print(f"forge-client: {err.message}", file=sys.stderr)


def run_dir_name(run_id: str) -> str:
    rid = str(run_id).strip()
    if re.fullmatch(r"[0-9a-fA-F]{8}-[0-9a-fA-F-]{27,}", rid):  # UUID : <id8> du guide
        return rid[:8]
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", rid)[:120] or "run"


def forge_runs_root() -> Path:
    return Path.cwd() / "forge-runs"


def ensure_inside(path: Path, root: Path) -> Path:
    rp, rr = path.resolve(), root.resolve()
    if rp != rr and rr not in rp.parents:
        raise ForgeError(64, "USAGE", f"écriture hors forge-runs/ refusée : {path}")
    return path


def save_json_under_forge_runs(rel_parts, obj, args) -> Path:
    root = forge_runs_root()
    dest = ensure_inside(root.joinpath(*rel_parts), root)
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return dest


def scenario_snake(value: str) -> str:
    allowed = {"boot-menu": "boot_menu", "gta-drive": "gta_drive", "gta-walk": "gta_walk",
               "gta-boot-walk": "gta_boot_walk", "lego-gestures": "lego_gestures",
               "boot_menu": "boot_menu", "gta_drive": "gta_drive", "gta_walk": "gta_walk",
               "gta_boot_walk": "gta_boot_walk", "lego_gestures": "lego_gestures"}
    return allowed.get(value, (value or "").replace("-", "_"))


def validate_submit(args) -> dict:
    if getattr(args, "from_file", None):
        try:
            payload = json.loads(Path(args.from_file).read_text(encoding="utf-8"))
        except Exception as e:
            raise ForgeError(64, "USAGE", f"--from-file illisible ou JSON invalide : {e}") from e
        if not isinstance(payload, dict):
            raise ForgeError(64, "USAGE", "--from-file : objet JSON attendu")
        return payload
    has_path = bool(args.dll_path)
    has_url_file = bool(args.dll_url_file)
    if has_path == has_url_file:
        raise ForgeError(64, "USAGE", "exactement une source : --dll-path ou --dll-url-file")
    game = args.game or ""
    scenario = scenario_snake(args.scenario or "")
    max_duration = args.max_duration if args.max_duration is not None else 180
    if not (5 <= int(max_duration) <= 3600):
        raise ForgeError(64, "USAGE", "--max-duration ∈ [5,3600]")
    if int(args.priority) not in (0, 1, 2):
        raise ForgeError(64, "USAGE", "--priority ∈ {0,1,2}")
    submitted_by = args.submitted_by or os.environ.get("FORGE_SUBMITTED_BY") or "forge-client"
    payload = {"max_duration_s": int(max_duration), "priority": int(args.priority),
               "submitted_by": submitted_by, "probes": []}
    if args.description is not None:
        payload["change_description"] = args.description
    if args.commit:
        payload["commit"] = args.commit
    if args.expected:
        payload["expected"] = args.expected
    if has_path:
        payload["dll_path"] = args.dll_path
        if game:
            payload["game"] = game
        if args.build_id:
            payload["build_id"] = args.build_id
        if scenario:
            payload["scenario_code"] = scenario
        return payload
    # repli URL (Harbor) : l'URL lue dans le fichier ne transite jamais en argument ni en sortie
    if not game or game not in ("gta", "lego"):
        raise ForgeError(64, "USAGE", "--game gta|lego requis avec --dll-url-file")
    if not args.md5 or not re.fullmatch(r"[0-9a-fA-F]{32}", args.md5):
        raise ForgeError(64, "USAGE", "--md5 (32 hex) requis avec --dll-url-file")
    if not args.build_id:
        raise ForgeError(64, "USAGE", "--build-id requis avec --dll-url-file")
    if not args.size or int(args.size) <= 0:
        raise ForgeError(64, "USAGE", "--size > 0 requis avec --dll-url-file")
    if not scenario:
        raise ForgeError(64, "USAGE", "--scenario requis avec --dll-url-file")
    try:
        dll_url = Path(args.dll_url_file).read_text(encoding="utf-8").strip()
    except Exception as e:
        raise ForgeError(64, "USAGE", f"--dll-url-file illisible : {e}") from e
    if not dll_url:
        raise ForgeError(64, "USAGE", "--dll-url-file vide")
    payload.update({"game": game, "scenario_code": scenario,
                    "dll": {"url": dll_url, "md5": args.md5.lower(),
                            "size_bytes": int(args.size), "build_id": args.build_id}})
    return payload


def check_scenario_game(payload):
    game = payload.get("game") or ""
    scen = payload.get("scenario_code") or ""
    if game and scen:
        ok = ((game == "gta" and scen.startswith("gta_")) or
              (game == "lego" and scen == "lego_gestures") or scen == "boot_menu")
        if not ok:
            raise ForgeError(64, "USAGE", f"scénario {scen} incompatible avec game {game}")


def cmd_submit(args) -> int:
    payload = validate_submit(args)
    check_scenario_game(payload)
    status, data = http_request(args, "POST", "/api/runs", payload)  # un essai, jamais de retry
    saved = None
    if isinstance(data, dict):
        run = data.get("run") if isinstance(data.get("run"), dict) else data
        rid = run.get("id") if isinstance(run, dict) else None
        if rid and not getattr(args, "no_save", False):
            saved = save_json_under_forge_runs([run_dir_name(str(rid)), "submit.json"], data, args)
        elif not getattr(args, "no_save", False):
            stamp = str(int(time.time()))
            saved = save_json_under_forge_runs(["submissions", f"submit-{stamp}.json"], data, args)
    emit(data, args)
    if saved is not None:
        print(f"forge-client: réponse sauvegardée dans {saved}", file=sys.stderr)
    return 0


def cmd_status(args) -> int:
    data = http_get_json(args, f"/api/runs/{urllib.parse.quote(args.run_id, safe='')}")
    emit(data, args)
    return 0


def cmd_wait(args) -> int:  # poll GET uniquement ; jamais de POST ici
    interval = max(0.5, float(args.interval or 2))
    timeout = float(args.timeout) if args.timeout is not None else 2700.0
    deadline = None if timeout == 0 else time.monotonic() + timeout
    path = f"/api/runs/{urllib.parse.quote(args.run_id, safe='')}"
    consecutive_errors = 0
    last = None
    while True:
        try:
            data = http_get_json(args, path)
            consecutive_errors = 0
        except ForgeError as e:
            if e.exit_code in (5, 6):
                raise
            consecutive_errors += 1
            if consecutive_errors >= 5:
                raise
            if deadline is not None and time.monotonic() >= deadline:
                raise ForgeError(3, "TIMEOUT", f"timeout local ({timeout:g}s), run toujours actif : {args.run_id}")
            time.sleep(interval)
            continue
        run = data.get("run") if isinstance(data, dict) and isinstance(data.get("run"), dict) else data
        status = (run or {}).get("status") if isinstance(run, dict) else None
        if not getattr(args, "json", False) and status != last:
            print(f"forge-client: {args.run_id} -> {status}", file=sys.stderr)
            last = status
        if status == TERMINAL_DONE:
            emit(data, args)
            return 0
        if status == TERMINAL_FAILED:
            emit(data, args)
            return 1
        if status == TERMINAL_ABORTED:
            emit(data, args)
            return 2
        if deadline is not None and time.monotonic() >= deadline:
            raise ForgeError(3, "TIMEOUT", f"timeout local ({timeout:g}s), run toujours actif : {args.run_id}")
        time.sleep(interval)


def extract_list(data):
    if isinstance(data, dict) and isinstance(data.get("data"), list):
        return data["data"]
    if isinstance(data, list):
        return data
    return []


def cmd_runs(args) -> int:
    # Le serveur ignore les filtres de liste : filtrage client, ordre serveur conservé.
    data = http_get_json(args, "/api/runs")
    items = extract_list(data)
    if args.game:
        items = [r for r in items if r.get("game") == args.game]
    if args.status:
        items = [r for r in items if r.get("status") == args.status]
    if args.submitted_by:
        items = [r for r in items if r.get("submitted_by") == args.submitted_by]
    if args.build_id:
        items = [r for r in items if ((r.get("dll") or {}).get("build_id") == args.build_id
                                      or r.get("build_id") == args.build_id)]
    limit = int(args.limit) if args.limit is not None else 20
    if limit > 0:
        items = items[:limit]
    if getattr(args, "json", False):
        out = dict(data) if isinstance(data, dict) else {"data": items}
        out["data"] = items
        out["count"] = len(items)
        print(json.dumps(out, ensure_ascii=False))
    else:
        for r in items:
            dll = r.get("dll") or {}
            print(f"{r.get('id')}  {r.get('status')}  {r.get('game')}  "
                  f"{dll.get('build_id','')}  {r.get('submitted_by','')}  {r.get('created_at','')}")
        print(f"forge-client: {len(items)} run(s)", file=sys.stderr)
    return 0


def cmd_artifacts(args) -> int:
    data = http_get_json(args, f"/api/runs/{urllib.parse.quote(args.run_id, safe='')}/artifacts")
    items = extract_list(data)
    if args.kind:
        items = [a for a in items if str(a.get("kind", "")).lower() == args.kind.lower()]
    if getattr(args, "json", False):
        out = dict(data) if isinstance(data, dict) else {"data": items}
        out["data"] = items
        out["count"] = len(items)
        print(json.dumps(out, ensure_ascii=False))
    else:
        for a in items:
            print(f"{a.get('id')}  {a.get('kind')}  {a.get('name') or a.get('filename')}  "
                  f"{a.get('size_bytes', a.get('size'))}")
        print(f"forge-client: {len(items)} artefact(s)", file=sys.stderr)
    return 0


def kind_dir(artifact) -> str:
    kind = str(artifact.get("kind") or "").lower()
    if kind in KIND_DIRS:
        return KIND_DIRS[kind]
    name = str(artifact.get("name") or artifact.get("filename") or "").lower()
    if name.endswith((".png", ".jpg", ".jpeg", ".webp")):
        return "screenshots"
    if name.endswith((".log", ".txt")):
        return "logs"
    if name.endswith(".csv"):
        return "traces"
    if name.endswith(".bin"):
        return "frames"
    if name.endswith((".json", ".md")):
        return "reports"
    return "reports"


def cmd_download(args) -> int:
    rid = args.run_id
    data = http_get_json(args, f"/api/runs/{urllib.parse.quote(rid, safe='')}/artifacts")
    items = extract_list(data)
    if args.kind:
        wanted = {k.lower() for k in args.kind}
        items = [a for a in items if str(a.get("kind", "")).lower() in wanted]
    if args.limit and int(args.limit) > 0:
        items = items[:int(args.limit)]
    root = forge_runs_root()
    run_dir = ensure_inside(root / run_dir_name(rid), root)
    if run_dir.exists() and any(run_dir.iterdir()) and not args.force:
        raise ForgeError(7, "CONFLICT",
                         f"destination non vide : {run_dir} (rejouer avec --force pour écraser)")
    manifest = {"run_id": rid, "source": base_url(args) + f"/api/runs/{rid}/artifacts",
                "files": [], "skipped": [], "errors": []}
    exit_code = 0
    downloaded_bytes = 0
    for a in items:
        aid = a.get("id")
        kind = str(a.get("kind") or "other")
        name = Path(str(a.get("name") or a.get("filename") or f"artifact-{aid}")).name
        if kind.lower() == "dll" and getattr(args, "exclude_dll", False):
            manifest["skipped"].append({"id": aid, "kind": kind, "name": name,
                                        "reason": "dll exclue (--exclude-dll)"})
            continue
        sub = run_dir / kind_dir(a)
        sub.mkdir(parents=True, exist_ok=True)
        dest = ensure_inside(sub / name, root)
        part = dest.with_suffix(dest.suffix + ".part")
        url = base_url(args) + f"/api/runs/{urllib.parse.quote(rid, safe='')}/artifacts/{urllib.parse.quote(str(aid), safe='')}/content"
        req = urllib.request.Request(url, headers={"Accept": "*/*",
                                                  **({"Authorization": f"Bearer {token()}"} if token() else {})})
        sha = hashlib.sha256()
        size = 0
        try:
            with urllib.request.urlopen(req, timeout=max(1, int(args.http_timeout or 30))) as resp, \
                    open(part, "wb") as fh:
                while True:
                    chunk = resp.read(262144)
                    if not chunk:
                        break
                    fh.write(chunk)
                    sha.update(chunk)
                    size += len(chunk)
        except urllib.error.HTTPError as e:
            part.unlink(missing_ok=True)
            manifest["errors"].append({"id": aid, "name": name, "http_status": e.code})
            exit_code = exit_for_http(e.code)
            continue
        except (urllib.error.URLError, TimeoutError, OSError) as e:
            part.unlink(missing_ok=True)
            manifest["errors"].append({"id": aid, "name": name, "error": str(e)})
            exit_code = 4
            continue
        expected_sha = str(a.get("sha256") or "").lower()
        verified = (not expected_sha) or (len(expected_sha) == 64 and sha.hexdigest() == expected_sha)
        if not verified:
            exit_code = 8
            manifest["errors"].append({"id": aid, "name": name, "error": "sha256 mismatch"})
        part.replace(dest)
        downloaded_bytes += size
        manifest["files"].append({"id": aid, "kind": kind, "name": name,
                                  "path": str(dest.relative_to(root)), "size_bytes": size,
                                  "sha256": sha.hexdigest(), "verified": verified})
    run_dir.mkdir(parents=True, exist_ok=True)
    (run_dir / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                           encoding="utf-8")
    summary = {"run_id": rid, "path": str(run_dir), "files": len(manifest["files"]),
               "skipped": len(manifest["skipped"]), "errors": manifest["errors"],
               "bytes": downloaded_bytes}
    emit(summary, args)
    return exit_code


def add_common(p):
    p.add_argument("--url", default=None, help="base Forge (défaut : $FORGE_URL sinon http://192.168.100.184:8000)")
    p.add_argument("--http-timeout", type=int, default=30, help="timeout par requête HTTP (secondes)")
    p.add_argument("--json", action="store_true", help="stdout : un seul objet JSON")


def build_parser():
    parser = UsageParser(prog="forge-client.py",
                         description="Client forge (submit/status/wait/artifacts/download/runs). Jeton : env FORGE_TOKEN uniquement.")
    sub = parser.add_subparsers(dest="command")

    p = sub.add_parser("submit", help="soumettre un run (un POST, aucun retry)")
    p.add_argument("--game", choices=["gta", "lego"], default=None)
    p.add_argument("--dll-path", default=None, help="candidate NAS _candidates/<jeu>/<build-id>.dll")
    p.add_argument("--dll-url-file", default=None, help="fichier contenant l'URL signée (jamais en argument)")
    p.add_argument("--md5", default=None)
    p.add_argument("--size", type=int, default=None)
    p.add_argument("--build-id", default=None)
    p.add_argument("--description", default=None)
    p.add_argument("--scenario", default=None, help="boot-menu|gta-drive|gta-walk|lego-gestures (snake accepté)")
    p.add_argument("--max-duration", type=int, default=180)
    p.add_argument("--priority", type=int, default=0)
    p.add_argument("--submitted-by", default=None)
    p.add_argument("--commit", default=None)
    p.add_argument("--expected", default=None)
    p.add_argument("--from-file", default=None, help="payload JSON verbatim (un seul POST)")
    p.add_argument("--no-save", action="store_true", help="ne pas sauvegarder la réponse sous forge-runs/")
    add_common(p)
    p.set_defaults(func=cmd_submit)

    p = sub.add_parser("status", help="état d'un run (lecture seule)")
    p.add_argument("run_id")
    add_common(p)
    p.set_defaults(func=cmd_status)

    p = sub.add_parser("wait", help="attendre un run terminal (poll, aucune soumission)")
    p.add_argument("run_id")
    p.add_argument("--timeout", type=float, default=2700, help="secondes ; 0 = infini")
    p.add_argument("--interval", type=float, default=2)
    add_common(p)
    p.set_defaults(func=cmd_wait)

    p = sub.add_parser("artifacts", help="lister les artefacts d'un run")
    p.add_argument("run_id")
    p.add_argument("--kind", default=None)
    add_common(p)
    p.set_defaults(func=cmd_artifacts)

    p = sub.add_parser("download", help="rapatrier les artefacts sous forge-runs/<run>/")
    p.add_argument("run_id")
    p.add_argument("--kind", action="append", default=None, help="kind à rapatrier (répétable)")
    p.add_argument("--exclude-dll", action="store_true", help="exclure l'artefact dll (63 Mo typ.) ; défaut : tous les artefacts")
    p.add_argument("--limit", type=int, default=0)
    p.add_argument("--force", action="store_true", help="écraser une destination non vide")
    add_common(p)
    p.set_defaults(func=cmd_download)

    p = sub.add_parser("runs", help="lister/filtrer les runs (filtrage client)")
    p.add_argument("--game", default=None)
    p.add_argument("--status", default=None)
    p.add_argument("--submitted-by", default=None)
    p.add_argument("--build-id", default=None)
    p.add_argument("--limit", type=int, default=20, help="0 = tout")
    add_common(p)
    p.set_defaults(func=cmd_runs)
    return parser


def main(argv=None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if not getattr(args, "func", None):
        parser.print_help(sys.stderr)
        return 64
    # --json peut être passé avant la sous-commande via les sous-parsers seulement ; valeur par défaut sûre.
    if not hasattr(args, "json"):
        args.json = False
    try:
        return args.func(args)
    except ForgeError as e:
        emit_error(e, args)
        return e.exit_code


if __name__ == "__main__":
    raise SystemExit(main())
