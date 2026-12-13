#!/usr/bin/env bash
# forge-abba.sh — exécuteur ABBA forge pas à pas (scénario gta_drive).
#
# Une invocation = exactement une action, puis le script rend la main :
# jamais d'enchaînement automatique submit→wait→download, jamais de retry
# (un submit = un POST via forge-client.py, qui pose un Idempotency-Key).
# Bras A : frames-hist-vb2-0838 (témoin) ; bras B : mirror-vb2-0902
# (mirror-lite exact-vb). Ordre ABBA : submit A puis wait/download,
# submit B puis wait/download, submit B2 puis wait/download, submit A2
# puis wait/download — chaque étape relancée à la main par l'opérateur.
#
# Usage :
#   forge-abba.sh submit  <A|B|B2|A2> [--dry-run]
#   forge-abba.sh wait    <run-id> [--timeout SEC] [--dry-run]
#   forge-abba.sh download <run-id> [--exclude-dll] [--force] [--dry-run]
#   forge-abba.sh status  [run-id] [--dry-run]
# Env : FORGE_URL (déf. http://192.168.100.184:8000), FORGE_TOKEN (jeton,
#       env seul), FORGE_ABBA_STATE (déf. forge-runs/abba-state.json sous
#       le cwd), FORGE_ABBA_RUNS (déf. forge-runs sous le cwd),
#       FORGE_ABBA_CANDIDATES (dir local _candidates/gta ; md5/taille/commit
#       lus dans les *.json locaux, jamais via smbclient),
#       FORGE_ABBA_CLIENT (forge-client.py explicite).
# Gardes (submit, fail-closed) : refuse si un run perf-gta est déjà actif
#   (queued/running/…) sur le serveur, ou si le même build+scénario a une
#   soumission non terminale côté serveur ou dans l'historique d'état.
#   --dry-run : lectures GET autorisées, aucun POST, aucune écriture.
# Sorties : 0 ok · 1 run failed · 2 aborted · 3 timeout wait · 4
#   injoignable · 5 auth · 6 introuvable · 7 garde (file/doublon) · 8
#   artefact/épinglage · 64 usage. Voir docs/perf/FORGE-ABBA.md.
set -uo pipefail
export LC_ALL=C

TEAM=perf-gta
SCENARIO=gta_drive
MAX_DURATION=300
PRIORITY=1
GAME=gta
ACTIFS=" queued running deploying collecting "
TERMINAUX=" done failed aborted "
DEFAULT_TIMEOUT=2700
POLL_INTERVAL=5

# Épingles (point 3 du brief) : recoupées contre les JSON candidats locaux.
A_BUILD=frames-hist-vb2-0838
A_MD5=bcd3b1aec8c8050fd6978519c431e589
A_SIZE=63596032
A_COMMIT=400a9b02
B_BUILD=mirror-vb2-0902
B_MD5=c65006824d3d798625c5666285bfbba4
B_SIZE=63613440
B_COMMIT=c261db25
DESC_A="bras A de mesure : reference 76ae9448 + hist portable + GVBS1 exact (vb non estimes)"
EXP_A="vb exacts, pas de levier ; sert de temoin A"
DESC_B="bras B de mesure : mirror-lite + hist portable + GVBS1 exact (vb non estimes)"
EXP_B="mirror-lite exact-vb ; levier mesure contre temoin A"

usage() { sed -n '2,40p' "$0" | sed 's/^# \{0,1\}//'; }
err() { echo "forge-abba: $*" >&2; }
die() { local code=$1; shift; err "$*"; exit "$code"; }

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

# --- arguments ---------------------------------------------------------------
[ $# -ge 1 ] || { usage >&2; exit 64; }
CMD=$1; shift
case $CMD in -h|--help) usage; exit 0;; esac
case $CMD in submit|wait|download|status) ;; *) err "commande inconnue: $CMD"; usage >&2; exit 64;; esac

DRY=0; FORCE=0; EXCLDLL=0; TIMEOUT=$DEFAULT_TIMEOUT; ARG=""
while [ $# -gt 0 ]; do
    case $1 in
        --dry-run) DRY=1; shift ;;
        --force) FORCE=1; shift ;;
        --exclude-dll) EXCLDLL=1; shift ;;
        --timeout)
            [ $# -ge 2 ] || die 64 "--timeout sans valeur"
            TIMEOUT=$2; shift 2 ;;
        --timeout=*) TIMEOUT=${1#--timeout=}; shift ;;
        -h|--help) usage; exit 0 ;;
        --*) err "option inconnue: $1"; exit 64 ;;
        *) [ -z "$ARG" ] || die 64 "argument superflu: $1"; ARG=$1; shift ;;
    esac
done
case $TIMEOUT in (*[!0-9]*|'') die 64 "--timeout invalide: $TIMEOUT";; esac

# --- chemins -----------------------------------------------------------------
find_first_file() { local c; for c in "$@"; do [ -n "$c" ] && [ -f "$c" ] && { printf '%s\n' "$c"; return 0; }; done; return 1; }
find_first_dir() { local c; for c in "$@"; do [ -n "$c" ] && [ -d "$c" ] && { printf '%s\n' "$c"; return 0; }; done; return 1; }

CLIENT=${FORGE_ABBA_CLIENT:-}
[ -n "$CLIENT" ] || CLIENT=$(find_first_file \
    "$SCRIPT_DIR/forge-client.py" \
    /root/Dev/ps3/xbox-proof/scripts/forge-client.py \
    /root/Dev/ps3/moteur/scripts/forge-client.py \
    /root/Dev/ps3/moteur/ps3base2/scripts/forge-client.py) \
    || die 64 "forge-client.py introuvable (FORGE_ABBA_CLIENT)"
[ -f "$CLIENT" ] || die 64 "forge-client.py absent: $CLIENT"

CANDIDATES=${FORGE_ABBA_CANDIDATES:-}
[ -n "$CANDIDATES" ] || CANDIDATES=$(find_first_dir \
    "$PWD/_candidates/gta" \
    /root/Dev/ps3/moteur/_candidates/gta \
    /root/Dev/ps3/xbox-proof/_candidates/gta \
    "$SCRIPT_DIR/../_candidates/gta") \
    || die 64 "_candidates/gta local introuvable (FORGE_ABBA_CANDIDATES)"
[ -d "$CANDIDATES" ] || die 64 "dir candidats absente: $CANDIDATES"

RUNS_DIR=${FORGE_ABBA_RUNS:-$PWD/forge-runs}
RUNS_PARENT=$(dirname "$RUNS_DIR")
STATE=${FORGE_ABBA_STATE:-$RUNS_DIR/abba-state.json}

py_get() { # fichier clé → valeur ("" si absent) ; args: $1 fichier, $2 clé
    python3 -c 'import json,sys
try:
    d=json.load(open(sys.argv[1],encoding="utf-8"))
    v=d.get(sys.argv[2]) if isinstance(d,dict) else None
    print("" if v is None else v)
except Exception:
    print("")' "$1" "$2"
}

client() { # délègue à forge-client.py depuis la racine des runs
    (cd "$RUNS_PARENT" 2>/dev/null || cd "$PWD" || exit 1; python3 "$CLIENT" "$@")
}

is_active() { case $ACTIFS in *" $1 "*) return 0;; *) return 1;; esac; }
is_terminal() { case $TERMINAUX in *" $1 "*) return 0;; *) return 1;; esac; }

# --- état (forge-runs/abba-state.json) ---------------------------------------
# Modes python : ensure (amorce depuis submit-A.json si absent), record
# (leg+run_id depuis l'env), setstatus (run_id → statut), legs (vue texte),
# dumatches (historique même dll_path+scénario → run_ids, un par ligne).
state_py() {
    STATE_FILE="$STATE" python3 - "$@" <<'PYEOF'
import json, os, sys, tempfile
from datetime import datetime, timezone

path = os.environ["STATE_FILE"]
mode = sys.argv[1]

def load():
    try:
        with open(path, encoding="utf-8") as fh:
            d = json.load(fh)
        return d if isinstance(d, dict) else {}
    except Exception:
        return {}

def save(d):
    d.setdefault("schema", 1)
    d.setdefault("team", "perf-gta")
    d.setdefault("scenario_code", "gta_drive")
    d.setdefault("legs", {})
    d.setdefault("history", [])
    parent = os.path.dirname(os.path.abspath(path))
    os.makedirs(parent, exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=".abba-state-", dir=parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as fh:
            json.dump(d, fh, ensure_ascii=False, indent=1)
            fh.write("\n")
        os.replace(tmp, path)
    except Exception:
        try: os.unlink(tmp)
        except OSError: pass
        raise

if mode == "ensure":
    if os.path.exists(path):
        sys.exit(0)
    d = load()
    d.setdefault("legs", {})
    d.setdefault("history", [])
    d.setdefault("arms", {})
    seed = os.path.join(os.path.dirname(os.path.abspath(path)), "submit-A.json")
    try:
        with open(seed, encoding="utf-8") as fh:
            s = json.load(fh)
        dll = s.get("dll") or {}
        entry = {"run_id": s.get("id"), "status": s.get("status") or "failed",
                 "build_id": dll.get("build_id"), "md5": dll.get("md5"),
                 "size_bytes": dll.get("size_bytes"),
                 "dll_path": s.get("dll_path") or "_candidates/gta/%s.dll" % dll.get("build_id"),
                 "scenario_code": s.get("scenario_code") or "gta_drive",
                 "submitted_by": s.get("submitted_by") or "perf-gta",
                 "submitted_at": s.get("created_at"),
                 "source": "forge-runs/submit-A.json"}
        if entry["run_id"]:
            d["legs"]["A1"] = entry
            d["history"] = [entry]
            d["arms"]["A"] = {"build_id": entry["build_id"], "md5": entry["md5"],
                              "size_bytes": entry["size_bytes"], "commit": dll.get("commit"),
                              "dll_path": entry["dll_path"]}
    except Exception:
        pass
    save(d)
elif mode == "record":
    d = load()
    entry = {"run_id": os.environ["ABBA_RUN_ID"], "leg": os.environ["ABBA_LEG"],
             "status": os.environ.get("ABBA_STATUS") or "queued",
             "build_id": os.environ.get("ABBA_BUILD"), "md5": os.environ.get("ABBA_MD5"),
             "size_bytes": int(os.environ.get("ABBA_SIZE") or 0) or None,
             "dll_path": os.environ["ABBA_DLL_PATH"],
             "scenario_code": os.environ["ABBA_SCENARIO"],
             "submitted_by": os.environ.get("ABBA_TEAM") or "perf-gta",
             "submitted_at": datetime.now(timezone.utc).isoformat(),
             "source": "forge-abba.sh submit"}
    d["legs"][entry["leg"]] = entry
    d.setdefault("history", []).append(entry)
    arms = d.setdefault("arms", {})
    key = "A" if entry["leg"] in ("A1", "A2") else "B"
    arms[key] = {"build_id": entry["build_id"], "md5": entry["md5"],
                 "size_bytes": entry["size_bytes"], "dll_path": entry["dll_path"]}
    save(d)
elif mode == "setstatus":
    rid, st = sys.argv[2], sys.argv[3]
    d = load()
    for leg in (d.get("legs") or {}).values():
        if leg.get("run_id") == rid:
            leg["status"] = st
    for h in (d.get("history") or []):
        if h.get("run_id") == rid:
            h["status"] = st
    save(d)
elif mode == "legs":
    d = load()
    for name in ("A1", "B1", "B2", "A2"):
        leg = (d.get("legs") or {}).get(name)
        if leg:
            print("%s %s %s %s" % (name, leg.get("run_id") or "-",
                                   leg.get("status") or "?", leg.get("build_id") or "-"))
        else:
            print("%s - -" % name)
elif mode == "dumatches":
    dll_path, scen = sys.argv[2], sys.argv[3]
    d = load()
    for h in (d.get("history") or []):
        if h.get("dll_path") == dll_path and h.get("scenario_code") == scen \
                and h.get("run_id"):
            print(h["run_id"])
elif mode == "legid":
    d = load()
    leg = (d.get("legs") or {}).get(sys.argv[2]) or {}
    print(leg.get("run_id") or "")
PYEOF
}

ensure_state() { [ -d "$RUNS_DIR" ] || mkdir -p "$RUNS_DIR" 2>/dev/null || true; state_py ensure || true; }
[ "$DRY" = 0 ] && ensure_state

# --- lectures serveur (GET seuls ; aucun retry) ------------------------------
fetch_runs() { # → stdout JSON de la file complète ; rc du client sinon
    client runs --limit 0 --json 2>/dev/null
}

run_status_of() { # $1 id, $2 fichier JSON de file → statut ou "" si absent
    python3 -c 'import json,sys
try:
    d=json.load(open(sys.argv[2],encoding="utf-8"))
    items=d.get("data") if isinstance(d,dict) else d
    for r in (items or []):
        if isinstance(r,dict) and r.get("id")==sys.argv[1]:
            print(r.get("status") or ""); break
except Exception:
    pass' "$1" "$2"
}

get_one_status() { # $1 id → statut via GET /api/runs/<id> (vide si échec)
    local out
    out=$(client status "$1" --json 2>/dev/null) || return 1
    printf '%s' "$out" | python3 -c 'import json,sys
try:
    d=json.load(sys.stdin)
    r=d.get("run") if isinstance(d,dict) and isinstance(d.get("run"),dict) else d
    print((r or {}).get("status") or "")
except Exception:
    pass'
}

# --- submit ------------------------------------------------------------------
cmd_submit() {
    case ${ARG:-} in
        A) SLOT=A1; BUILD=$A_BUILD; E_MD5=$A_MD5; E_SIZE=$A_SIZE; E_COMMIT=$A_COMMIT; DESC=$DESC_A; EXP=$EXP_A ;;
        B) SLOT=B1; BUILD=$B_BUILD; E_MD5=$B_MD5; E_SIZE=$B_SIZE; E_COMMIT=$B_COMMIT; DESC=$DESC_B; EXP=$EXP_B ;;
        B2) SLOT=B2; BUILD=$B_BUILD; E_MD5=$B_MD5; E_SIZE=$B_SIZE; E_COMMIT=$B_COMMIT; DESC=$DESC_B; EXP=$EXP_B ;;
        A2) SLOT=A2; BUILD=$A_BUILD; E_MD5=$A_MD5; E_SIZE=$A_SIZE; E_COMMIT=$A_COMMIT; DESC=$DESC_A; EXP=$EXP_A ;;
        *) die 64 "submit: bras attendu A|B|B2|A2 (reçu: ${ARG:-vide})" ;;
    esac

    local jf="$CANDIDATES/$BUILD.json"
    [ -f "$jf" ] || die 8 "JSON candidat absent en local: $jf"
    local j_build j_md5 j_size j_commit j_dll
    j_build=$(py_get "$jf" build_id); j_md5=$(py_get "$jf" md5)
    j_size=$(py_get "$jf" taille);    j_commit=$(py_get "$jf" commit)
    j_dll=$(py_get "$jf" dll)
    [ -n "$j_dll" ] || j_dll="$BUILD.dll"
    local dll_path="_candidates/gta/$j_dll"

    # Épingles : le JSON local doit recoller md5/taille/commit du brief.
    [ "$j_build" = "$BUILD" ] || die 8 "épingle build_id: $jf dit '$j_build' (attendu $BUILD)"
    [ "${j_md5,,}" = "$E_MD5" ] || die 8 "épingle md5 $BUILD: local $j_md5 ≠ $E_MD5 — refus"
    [ "$j_size" = "$E_SIZE" ] || die 8 "épingle taille $BUILD: local $j_size ≠ $E_SIZE — refus"
    if [ -n "$j_commit" ] && [ "$j_commit" != "$E_COMMIT" ]; then
        err "avertissement: commit JSON $j_commit ≠ épingle $E_COMMIT (md5/taille concordants)"
    fi

    # File serveur (une lecture) : gardes équipe + doublon, fail-closed.
    local tmp; tmp=$(mktemp "${TMPDIR:-/tmp/opencode}/forge-abba-runs.XXXXXX") \
        || die 8 "mktemp impossible"
    trap 'rm -f "$tmp"' RETURN 2>/dev/null || true
    if ! fetch_runs > "$tmp"; then
        rm -f "$tmp"; trap - RETURN 2>/dev/null || true
        die 4 "file serveur illisible (GET /api/runs) — soumission refusée, aucun POST"
    fi
    local busy dup
    busy=$(python3 - "$tmp" "$TEAM" "$ACTIFS" <<'PYEOF'
import json, sys
try:
    d = json.load(open(sys.argv[1], encoding="utf-8"))
except Exception:
    sys.exit(2)
items = d.get("data") if isinstance(d, dict) else d
actifs = set(sys.argv[3].split())
for r in (items or []):
    if isinstance(r, dict) and r.get("submitted_by") == sys.argv[2] \
            and r.get("status") in actifs:
        dll = r.get("dll") or {}
        print("%s %s %s" % (r.get("id"), r.get("status"), dll.get("build_id") or "-"))
PYEOF
) || { rm -f "$tmp"; trap - RETURN 2>/dev/null || true; die 8 "file serveur non JSON — refus"; }
    if [ -n "$busy" ]; then
        rm -f "$tmp"; trap - RETURN 2>/dev/null || true
        err "garde file équipe: run(s) $TEAM déjà actif(s) :"
        printf '%s\n' "$busy" | while IFS= read -r l; do err "  $l"; done
        die 7 "soumission refusée (un run de l'équipe est déjà en file/cours)"
    fi
    # Doublon : même build+scénario actif côté serveur, ou même
    # dll_path+scénario non terminal dans l'historique d'état local.
    dup=$(python3 - "$tmp" "$BUILD" "$SCENARIO" "$TEAM" "$ACTIFS" <<'PYEOF'
import json, sys
try:
    d = json.load(open(sys.argv[1], encoding="utf-8"))
except Exception:
    sys.exit(2)
items = d.get("data") if isinstance(d, dict) else d
actifs = set(sys.argv[5].split())
for r in (items or []):
    if not isinstance(r, dict):
        continue
    dll = r.get("dll") or {}
    bid = dll.get("build_id") or r.get("build_id")
    if r.get("submitted_by") == sys.argv[4] and bid == sys.argv[2] \
            and (r.get("scenario_code") or "") == sys.argv[3] \
            and r.get("status") in actifs:
        print(r.get("id") or "")
PYEOF
) || { rm -f "$tmp"; trap - RETURN 2>/dev/null || true; die 8 "file serveur non JSON — refus"; }
    if [ -n "$dup" ]; then
        rm -f "$tmp"; trap - RETURN 2>/dev/null || true
        die 7 "doublon: $BUILD/$SCENARIO déjà actif côté serveur ($dup) — refus"
    fi
    rm -f "$tmp"; trap - RETURN 2>/dev/null || true

    local h; h=$(state_py dumatches "$dll_path" "$SCENARIO" 2>/dev/null || true)
    if [ -n "$h" ]; then
        local rid st2
        while IFS= read -r rid; do
            [ -n "$rid" ] || continue
            st2=$(get_one_status "$rid") || st2=""
            if [ -z "$st2" ]; then
                die 7 "doublon incertain: statut de $rid illisible — refus (fail-closed)"
            fi
            if ! is_terminal "$st2"; then
                die 7 "doublon: $dll_path + $SCENARIO déjà soumis et non terminal ($rid $st2) — refus"
            fi
        done <<EOF
$h
EOF
    fi

    local prev; prev=$(state_py legid "$SLOT" 2>/dev/null || true)
    if [ -n "$prev" ]; then
        err "note: manche $SLOT déjà pourvue ($prev, terminale) — nouvelle soumission explicite, $SLOT sera remplacée"
    fi

    if [ "$DRY" = 1 ]; then
        echo "DRY-RUN submit $ARG → POST /api/runs (aucun POST émis)"
        echo "  dll_path=$dll_path build_id=$BUILD md5=$j_md5 taille=$j_size commit=$j_commit"
        echo "  scenario_code=$SCENARIO max_duration_s=$MAX_DURATION priority=$PRIORITY submitted_by=$TEAM"
        echo "  gardes OK (file équipe libre, pas de doublon actif) ; état non modifié : $STATE"
        return 0
    fi

    local out rc=0
    out=$(client submit --game "$GAME" --dll-path "$dll_path" --build-id "$BUILD" \
        --commit "$E_COMMIT" --description "$DESC" --expected "$EXP" \
        --scenario "$SCENARIO" --max-duration "$MAX_DURATION" \
        --priority "$PRIORITY" --submitted-by "$TEAM" --json) || rc=$?
    if [ $rc -ne 0 ]; then
        err "POST refusé/échoué (client rc=$rc) — aucun retry, aucun état écrit ; vérifier: forge-abba.sh status"
        [ -n "$out" ] && printf '%s\n' "$out" >&2
        return $rc
    fi
    local newid newst
    newid=$(printf '%s' "$out" | python3 -c 'import json,sys
try:
    d=json.load(sys.stdin); r=d.get("run") if isinstance(d,dict) and isinstance(d.get("run"),dict) else d
    print((r or {}).get("id") or "")
except Exception: pass')
    newst=$(printf '%s' "$out" | python3 -c 'import json,sys
try:
    d=json.load(sys.stdin); r=d.get("run") if isinstance(d,dict) and isinstance(d.get("run"),dict) else d
    print((r or {}).get("status") or "queued")
except Exception: print("queued")')
    [ -n "$newid" ] || { err "réponse POST sans id — vérifier la file avant toute resoumission"; return 8; }
    ABBA_RUN_ID=$newid ABBA_LEG=$SLOT ABBA_STATUS=$newst ABBA_BUILD=$BUILD \
    ABBA_MD5=$j_md5 ABBA_SIZE=$j_size ABBA_DLL_PATH=$dll_path \
    ABBA_SCENARIO=$SCENARIO ABBA_TEAM=$TEAM state_py record
    echo "soumis: $SLOT $newid ($newst) — étape suivante: forge-abba.sh wait $newid"
    echo "état: $STATE"
    return 0
}

# --- wait --------------------------------------------------------------------
cmd_wait() {
    [ -n "$ARG" ] || die 64 "wait: run-id requis"
    if [ "$DRY" = 1 ]; then
        local st; st=$(get_one_status "$ARG") || st=""
        echo "DRY-RUN wait $ARG : poll GET /api/runs/$ARG toutes les ${POLL_INTERVAL}s jusqu'à terminal (timeout ${TIMEOUT}s), aucun POST"
        echo "  statut actuel: ${st:-illisible} ; état non modifié"
        return 0
    fi
    client wait "$ARG" --timeout "$TIMEOUT" --interval "$POLL_INTERVAL"
    local rc=$?
    local st; st=$(get_one_status "$ARG") || st=""
    [ -n "$st" ] && state_py setstatus "$ARG" "$st" 2>/dev/null || true
    case $rc in
        0) echo "terminal done: $ARG — étape suivante: forge-abba.sh download $ARG" ;;
        3) echo "timeout local: $ARG toujours actif (${st:-?}) — relancer: forge-abba.sh wait $ARG" ;;
        *) err "wait terminé rc=$rc statut=${st:-?} ($ARG)" ;;
    esac
    return $rc
}

# --- download ----------------------------------------------------------------
cmd_download() {
    [ -n "$ARG" ] || die 64 "download: run-id requis"
    local st; st=$(get_one_status "$ARG") || st=""
    [ -n "$st" ] || die 4 "statut illisible pour $ARG — download refusé"
    if ! is_terminal "$st" && [ "$FORCE" = 0 ]; then
        die 7 "run non terminal ($st) — download refusé (relancer après wait, ou --force)"
    fi
    local short dest
    short=$(printf '%s' "$ARG" | sed 's/[^A-Za-z0-9_.-]/_/g' | cut -c1-120)
    dest="$RUNS_DIR/$short"
    if [ "$DRY" = 1 ]; then
        echo "DRY-RUN download $ARG (statut $st) → artefacts vers $dest"
        client artifacts "$ARG" --json 2>/dev/null \
            | python3 -c 'import json,sys
try:
    d=json.load(sys.stdin); items=d.get("data") if isinstance(d,dict) else d
    items=items or []
    print("  %d artefact(s) listé(s)" % len(items))
    for a in items[:20]:
        if isinstance(a,dict):
            print("  %s %s %s" % (a.get("kind") or "-", a.get("name") or a.get("filename") or "-", a.get("size_bytes", a.get("size"))))
except Exception:
    print("  artefacts illisibles")'
        echo "  aucun téléchargement émis ; état non modifié"
        return 0
    fi
    local extra=()
    [ "$EXCLDLL" = 1 ] && extra+=(--exclude-dll)
    [ "$FORCE" = 1 ] && extra+=(--force)
    client download "$ARG" "${extra[@]}" --json
    local rc=$?
    [ $rc -eq 0 ] && echo "téléchargé: $ARG → $dest"
    return $rc
}

# --- status ------------------------------------------------------------------
cmd_status() {
    if [ -n "$ARG" ]; then
        if [ "$DRY" = 1 ]; then
            local st; st=$(get_one_status "$ARG") || st=""
            echo "DRY-RUN status $ARG : GET /api/runs/$ARG → ${st:-illisible} ; aucun POST, état non modifié"
            return 0
        fi
        client status "$ARG" --json
        return $?
    fi
    echo "ABBA $TEAM/$SCENARIO — état: $STATE"
    local legs line leg rid
    legs=$(state_py legs 2>/dev/null || true)
    echo "$legs" | while IFS= read -r line; do
        [ -n "$line" ] || continue
        leg=${line%% *}; rid=$(printf '%s' "$line" | awk '{print $2}')
        if [ "$rid" = "-" ] || [ -z "$rid" ]; then
            echo "  $leg : (non soumis)"
        else
            local lst; lst=$(get_one_status "$rid") || lst=""
            echo "  $leg : $rid ${lst:-statut illisible}"
            if [ "$DRY" = 0 ] && [ -n "$lst" ]; then
                state_py setstatus "$rid" "$lst" 2>/dev/null || true
            fi
        fi
    done
    local tmp; tmp=$(mktemp "${TMPDIR:-/tmp/opencode}/forge-abba-runs.XXXXXX") || tmp=""
    if [ -n "$tmp" ] && fetch_runs > "$tmp" && [ -s "$tmp" ]; then
        python3 - "$tmp" "$TEAM" "$ACTIFS" <<'PYEOF'
import json, sys
try:
    d = json.load(open(sys.argv[1], encoding="utf-8"))
except Exception:
    print("  file équipe: lecture impossible"); sys.exit(0)
items = d.get("data") if isinstance(d, dict) else d
actifs = set(sys.argv[3].split())
mine = [r for r in (items or []) if isinstance(r, dict)
        and r.get("submitted_by") == sys.argv[2] and r.get("status") in actifs]
if mine:
    print("  file équipe %s: %d actif(s)" % (sys.argv[2], len(mine)))
    for r in mine:
        dll = r.get("dll") or {}
        print("    %s %s %s" % (r.get("id"), r.get("status"), dll.get("build_id") or "-"))
else:
    print("  file équipe %s: libre (aucun queued/running)" % sys.argv[2])
PYEOF
    else
        echo "  file équipe: lecture impossible (GET /api/runs)"
    fi
    [ -n "$tmp" ] && rm -f "$tmp"
    [ "$DRY" = 1 ] && echo "DRY-RUN status : lectures GET seules, état non modifié"
    return 0
}

case $CMD in
    submit) cmd_submit ;;
    wait) cmd_wait ;;
    download) cmd_download ;;
    status) cmd_status ;;
esac
