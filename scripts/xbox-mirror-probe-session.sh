#!/usr/bin/env bash
# UNE session console SONDE mirror (mono-manche, PAS d'A/B) pour décomposer
# le mirror 100 % draw() sur Xbox : DLL unique probe-mirror-1439 (md5
# b48fdd02510f5a9aef7267082c463493, 67 978 222 o, bac unif-uwp-xl
# /workspace/probe-mirror.dll) qui porte la chaîne mirror-phases
# (perf/mirror-phases @5f862751) + les compteurs d'appels par draw/trame.
# Protocole : docs/perf/XBOX-MIRROR-SESSION.md (commit 35f69ce7, §3 preuves,
# §4 procédure, §5 décision). Modèle : xbox-bindlayout-ab-session.sh
# (verrou, portail, SMB flux, restauration prouvée) réduit à une manche.
#
# Enchaîne, dans la MÊME prise de verrou : refus si un Grove étranger tourne,
# porte d'entrée c36ba73b exigée sur le partage (md5 relu en flux tar SMB,
# aucune copie locale), nettoyage des sentinelles/sondes précédentes,
# déploiement de la DLL sonde par lien signé + pipe smbclient
# (curl | smbclient put /dev/stdin) OU fichier local durable — jamais de
# copie dans /tmp, aucun dépôt intermédiaire sur noext — md5 relu en flux
# avant lancement, sentinelles ledger + call_counters (vides) et
# fps_overlay=3 + vpad `ly-@0.20:62` déposés et relus (LocalState),
# lancement Grove (paquet local.privategrove.unif via portail
# https://192.168.100.6:11443), nav cross@ jusqu'au monde
# (draws > 1 000 000 ET flips > 2 000) avec build-id journalisé vérifié
# (probe-mirror-1439) et sentinelles vues armées dans le log, marche
# mesurée 60 s (captures t0/t30/t60), arrêt du seul paquet unif,
# récupération ps3base.log (final, après arrêt : y figurent l'aggregate
# mirrorphases et le rapport de cohérence callperf atexit),
# mirrorphases.csv + callperf.csv (requis), critpath.bin seulement s'il
# est petit (<= CRITPATH_MAX_BYTES, défaut 50 Mo) sinon seule sa taille
# est comptée dans critpath-size.txt et le fichier local est jeté,
# suppression des sentinelles ledger/call_counters, RESTAURATION
# c36ba73b prouvée par md5 relu en flux, « aucun Grove » confirmé,
# verrou rendu. La restauration est rejouée en trap EXIT (INT/TERM/HUP)
# sur toute erreur ; non prouvée ⇒ code 3 et alarme. Aucun fichier
# >50 Mo hors artefacts durables (/root/Dev/ps3/artifacts,
# /root/Dev/ps3/xbox-proof) ; temporaires de session purgés en trap EXIT.
#
# VALIDATION POST-SESSION (extractible hors console par --validate-only) :
# refuse (INVALIDE, code 4) si — build id != probe-mirror-1439 dans le log ;
# sentinelles ledger/call_counters jamais vues armées ; lignes
# mirrorphases/callperf absentes ; résidu mirrorphases.csv non ≈ 0
# (|residual_ns| > RESIDUAL_MAX_PCT % du total cumulé, défaut 1 %) ;
# cohérence callperf != OK (ECART) ; callperf.csv sans lignes de données ;
# mirrorphases.csv sans ligne window/aggregate à draws > 0 ; DEVICE LOST.
# critpath absent du log = simple WARN (témoin d'occupation, §4 du
# protocole mirror : la décision se prend sur les deux CSV).
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR (la doc
#   XBOX-MIRROR-SESSION.md §7 ne vaut pas autorisation). Ne construit rien :
#   la DLL sonde est déjà construite (bac unif-uwp-xl), son md5 est FIXE ci-dessous.
#
# Usage :
#   xbox-mirror-probe-session.sh [--dry-run] [--validate-only DIR] [source] [tag]
#   source   : lien signé http(s) (pipe smbclient, md5 attendu requis via
#              $PROBE_MD5, défaut b48fdd02… = probe-mirror-1439) ou DLL locale
#              durable (md5/taille calculés et comparés aux attendus).
#              Omis : /root/Dev/ps3/artifacts/xbox/ps3base_uwp-probe-mirror-1439.dll
#   --dry-run : pré-contrôles seuls (fichiers, md5, outils), AUCUN contact
#              console/SMB, aucun verrou pris ; source absente/illisible ou
#              md5 manquant pour un lien ⇒ exit 2. Affiche le plan.
#   --validate-only DIR : rejoue la validation post-session sur un dossier
#              déjà récupéré (ps3base.log, mirrorphases.csv, callperf.csv),
#              AUCUN contact ; écrit DIR/validation.txt + DIR/verdict.json.
# Options (variables d'environnement) :
#   PROBE_MD5=b48fdd02510f5a9aef7267082c463493 PROBE_SIZE=67978222
#   EXPECT_PROBE_ID=probe-mirror-1439
#   RESIDUAL_MAX_PCT=1  CRITPATH_MAX_BYTES=52428800
#   A_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll (md5/taille
#       c36ba73bee…/69076418 FIXES, validés contre le fichier)
#   NAV_SECONDS=300  BUDGET=1200 (une manche)  WALK_SCHED='ly-@0.20:62'
#   OUT=/root/Dev/ps3/xbox-proof/mirror-probe-session[-tag]
#   BASE=https://192.168.100.6:11443  PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
#   AUMID=local.privategrove.unif_6w2t429x7kbpe!App
#   SMB_AUTH (défaut : /root/.xbox-smb passé en direct à smbclient -A)
# Sorties : $OUT/{session.log,prev-md5.txt,share-md5.txt,ps3base.log,
#               mirrorphases.csv,callperf.csv,critpath.bin|critpath-size.txt,
#               t0.png,t30.png,t60.png,validation.txt,verdict.json}
# Codes retour : 0 session ok + validation VALIDE (exploitable, protocole §5) ;
#   1 abort en cours (restauration tentée par le trap) ;
#   2 pré-contrôle refusé (rien touché, aucun contact si --dry-run) ;
#   3 restauration c36ba73b NON prouvée (alarme) ;
#   4 validation INVALIDE (sonde non prouvée : build-id, sentinelles,
#     résidu, cohérence — manche à refaire, jamais un résultat neutre).
#
# Restauration manuelle si la machine est perdue en cours de route :
#   smbclient -A /root/.xbox-smb //192.168.100.100/xbox-dev \
#     -D gta-unif -c "put /root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll ps3base_uwp.dll"
#   puis relire le md5 du partage par flux (aucune copie locale) :
#   smbclient -A /root/.xbox-smb //192.168.100.100/xbox-dev -D gta-unif \
#     -Tc - ps3base_uwp.dll | tar -xOf - | md5sum
#   doit valoir c36ba73beeb2ce327c031a3249c4a6ff (69 076 418 octets).
#   Sans cette preuve, NE PAS relancer de session.
set -uo pipefail
export LC_ALL=C

# ---- arguments / options ------------------------------------------------------
DRY_RUN=0
PROBE_SRC_ARG=""
TAG=""
VALIDATE_ONLY=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --validate-only)   VALIDATE_ONLY="${2:?--validate-only attend un dossier}"; shift ;;
        --validate-only=*) VALIDATE_ONLY="${1#--validate-only=}" ;;
        -h|--help)
            awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
            exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *)
            if [ -z "$PROBE_SRC_ARG" ]; then PROBE_SRC_ARG="$1"
            elif [ -z "$TAG" ]; then TAG="$1"
            else echo "arguments en trop: $1" >&2; exit 2; fi ;;
    esac
    shift
done

BASE="${BASE:-https://192.168.100.6:11443}"
PFN="${PFN:-local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe}"
AUMID="${AUMID:-local.privategrove.unif_6w2t429x7kbpe!App}"
LOCK=/root/Dev/ps3/console.lock
SHARE=//192.168.100.100/xbox-dev
SHARE_DIR=gta-unif
OUT="${OUT:-/root/Dev/ps3/xbox-proof/mirror-probe-session${TAG:+-$TAG}}"
AGENT="mirror-probe${TAG:+:$TAG}"
WALK_SCHED="${WALK_SCHED:-ly-@0.20:62}"
NAV_SECONDS="${NAV_SECONDS:-300}"
BUDGET="${BUDGET:-1200}"   # une manche (protocole mirror §1)
DEADLINE=0

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
PROBE_DLL_DEFAULT=/root/Dev/ps3/artifacts/xbox/ps3base_uwp-probe-mirror-1439.dll
PROBE_SRC="${PROBE_SRC_ARG:-${PROBE_DLL:-$PROBE_DLL_DEFAULT}}"
# '-' sans ':' : un PROBE_MD5 explicitement vide doit refuser (lien sans md5),
# pas retomber silencieusement sur le défaut.
PROBE_MD5="${PROBE_MD5-b48fdd02510f5a9aef7267082c463493}"
PROBE_SIZE="${PROBE_SIZE-67978222}"
EXPECT_PROBE_ID="${EXPECT_PROBE_ID:-probe-mirror-1439}"
RESIDUAL_MAX_PCT="${RESIDUAL_MAX_PCT:-1}"
CRITPATH_MAX_BYTES="${CRITPATH_MAX_BYTES:-52428800}"

# ---- validation post-session (définie tôt : --validate-only l'appelle seul) ----
# $1=dossier récupéré -> 0 VALIDE, 4 INVALIDE ; écrit validation.txt + verdict.json.
# Refuse si la sonde n'a pas tourné (build id, sentinelles armées, lignes
# mirrorphases/callperf), si le résidu n'est pas ≈ 0, ou si la cohérence
# callperf n'est pas OK. Aucun contact console/SMB ici.
validate_probe() {
    local dir="$1"
    python3 - "$dir" "$EXPECT_PROBE_ID" "$RESIDUAL_MAX_PCT" <<'PY'
import json, os, re, sys
d, expect_id, res_pct = sys.argv[1], sys.argv[2], float(sys.argv[3])
checks = {}
def chk(name, ok, detail=""):
    checks[name] = {"ok": bool(ok), "detail": detail}
logp = os.path.join(d, "ps3base.log")
log = ""
if os.path.exists(logp):
    log = open(logp, encoding="utf-8", errors="replace").read()
chk("ps3base.log présent et non vide", len(log) > 0,
    "%d octets" % len(log) if log else "absent/vide")
m = re.search(r"build:\s*id\s+(\S+)", log)
bid = m.group(1) if m else ""
chk("build id == %s" % expect_id, bid == expect_id, "vu: %s" % (bid or "rien"))
chk("sentinelle ledger armée", "ledger found" in log and "ARMED" in log,
    "PS3BASE_LEDGER_PROBE ARMED exigé (preuve 2, protocole §3)")
chk("sentinelle call_counters armée", "call_counters found" in log and "ARMED" in log,
    "call counters ARMED exigé (preuve 3, protocole §3)")
chk("mirrorphases journalisé", "mirrorphases window" in log or "mirrorphases aggregate" in log,
    "lignes window/aggregate exigées (preuve 4)")
chk("callperf CSV annoncé", "callperf: CSV" in log, "preuve 4")
coh = re.findall(r"callperf: coherence[^\n]*: (OK|ECART)", log)
chk("cohérence callperf OK", bool(coh) and coh[-1] == "OK" and "ECART" not in coh,
    "vu: %s" % (coh or "rien"))
chk("aucun DEVICE LOST", "DEVICE LOST" not in log, "")
# mirrorphases.csv : résidu ≈ 0 sur chaque ligne window/aggregate
rows = []
mp = os.path.join(d, "mirrorphases.csv")
if os.path.exists(mp):
    for line in open(mp, encoding="utf-8", errors="replace"):
        if not line.strip():
            continue
        rm = re.search(r"residual_ns=(-?\d+)", line)
        dm = re.search(r"draws=(\d+)", line)
        tm = re.search(r"total_us_draw=([0-9.]+)", line)
        if rm and dm:
            res, dr = int(rm.group(1)), int(dm.group(1))
            tot = float(tm.group(1)) if tm else 0.0
            pct = abs(res) / (tot * dr * 1000.0) * 100.0 if tot > 0 and dr > 0 else (0.0 if res == 0 else 999.0)
            rows.append((line.split(",")[0], dr, res, pct))
chk("mirrorphases.csv lignes à draws>0", any(r[1] > 0 for r in rows),
    "%d lignes window/aggregate" % len(rows))
if rows:
    worst = max(rows, key=lambda r: r[3])
    chk("résidu mirror ≈ 0 (≤ %.3f %%)" % res_pct, worst[3] <= res_pct,
        "pire ligne %s draws=%d residual_ns=%d (%.4f %% du total)" % worst)
else:
    chk("résidu mirror ≈ 0 (≤ %.3f %%)" % res_pct, False, "mirrorphases.csv absent/inexploitable")
# callperf.csv : en-tête + au moins une ligne de données
cp = os.path.join(d, "callperf.csv")
cp_ok, cp_det = False, "absent"
if os.path.exists(cp):
    lines = [l for l in open(cp, encoding="utf-8", errors="replace").read().splitlines() if l.strip()]
    cp_ok = bool(lines) and lines[0].startswith("frame,") and len(lines) >= 2
    cp_det = "%d lignes de données" % (len(lines) - 1) if lines else "vide"
chk("callperf.csv header + lignes de données", cp_ok, cp_det)
warns = []
if "critpath: critical-path recording on" not in log:
    warns.append("critpath non confirmé dans le log (preuve 5) — témoin seulement, non bloquant")
invalide = [k for k, v in checks.items() if not v["ok"]]
verdict = "valide" if not invalide else "invalide"
with open(os.path.join(d, "validation.txt"), "w") as f:
    for k, v in checks.items():
        f.write("%s %s %s\n" % ("PASS" if v["ok"] else "FAIL", k, v["detail"]))
    for w in warns:
        f.write("WARN %s\n" % w)
    f.write("validation: %s\n" % verdict)
with open(os.path.join(d, "verdict.json"), "w") as f:
    json.dump({"validation": verdict, "checks": checks, "warnings": warns}, f, indent=1, sort_keys=True)
print(open(os.path.join(d, "validation.txt")).read(), end="")
sys.exit(0 if verdict == "valide" else 4)
PY
}

# ---- mode --validate-only : aucun contact, validation seule --------------------
if [ -n "$VALIDATE_ONLY" ]; then
    [ -d "$VALIDATE_ONLY" ] || { echo "REFUS: dossier absent: $VALIDATE_ONLY" >&2; exit 2; }
    command -v python3 >/dev/null || { echo "REFUS: python3 absent" >&2; exit 2; }
    validate_probe "$VALIDATE_ONLY"
    exit $?
fi

# ---- pré-contrôles : AUCUN contact console/SMB (exit 2 si refus) --------------
preflight_fail() { echo "REFUS: $*" >&2; exit 2; }
[ -r "$A_DLL" ] || preflight_fail "référence A absente/illisible: $A_DLL"
a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
[ "$a_md5" = "$A_MD5" ] || preflight_fail "référence A $A_DLL md5=$a_md5 != $A_MD5"
a_size=$(stat -c %s "$A_DLL")
[ "$a_size" = "$A_SIZE" ] || preflight_fail "référence A $A_DLL taille=$a_size != $A_SIZE"

PROBE_KIND=local
case "$PROBE_SRC" in
    http://*|https://*)
        PROBE_KIND=url
        [ -n "$PROBE_MD5" ] || preflight_fail "lien signé sonde sans md5 attendu (\$PROBE_MD5 vide)"
        case "$PROBE_MD5" in *[!0-9a-f]*|'') preflight_fail "PROBE_MD5 malformé: $PROBE_MD5" ;; esac
        [ "${#PROBE_MD5}" -eq 32 ] || preflight_fail "PROBE_MD5 doit faire 32 hex: $PROBE_MD5 ($PROBE_SRC)"
        ;;
    '')
        preflight_fail "source sonde manquante (aucun lien signé ni fichier local)" ;;
    *)
        [ -r "$PROBE_SRC" ] || preflight_fail "DLL sonde illisible: $PROBE_SRC (lien/fichier manquant ; bac unif-uwp-xl /workspace/probe-mirror.dll via sandbox_fetch, ou copie durable sous artifacts/)"
        p_md5=$(md5sum "$PROBE_SRC" | cut -d' ' -f1)
        p_size=$(stat -c %s "$PROBE_SRC")
        [ "$p_md5" = "$PROBE_MD5" ] || preflight_fail "DLL sonde $PROBE_SRC md5=$p_md5 != attendu $PROBE_MD5"
        [ -z "$PROBE_SIZE" ] || [ "$p_size" = "$PROBE_SIZE" ] || preflight_fail "DLL sonde taille=$p_size != attendue $PROBE_SIZE"
        ;;
esac
[ "$PROBE_MD5" != "$A_MD5" ] || preflight_fail "sonde et référence ont le même md5 ($PROBE_MD5) — build-id forcément mauvais, session invalide d'avance"

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r /root/.xbox-smb ] || preflight_fail "auth SMB absente: ni \$SMB_AUTH ni /root/.xbox-smb"
fi

if [ "$DRY_RUN" = 1 ]; then
    echo "DRY-RUN sonde mirror (manche unique) — aucun contact console/SMB, aucun verrou pris"
    if [ "$PROBE_KIND" = url ]; then
        echo "  sonde : lien signé $PROBE_SRC (pipe curl|smbclient) md5 attendu=$PROBE_MD5 size=${PROBE_SIZE:-?} build-id attendu '$EXPECT_PROBE_ID'"
    else
        echo "  sonde : $PROBE_SRC md5=$PROBE_MD5 size=${PROBE_SIZE:-$p_size} build-id attendu '$EXPECT_PROBE_ID'"
    fi
    echo "  référence A : $A_DLL md5=$A_MD5 size=$A_SIZE (restaurée et prouvée en fin de session)"
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR budget=${BUDGET}s nav=${NAV_SECONDS}s marche='$WALK_SCHED' 60s"
    echo "  sentinelles LocalState : ledger + call_counters (vides, déposées et relues, supprimées après récupération)"
    echo "  récupère : ps3base.log mirrorphases.csv callperf.csv (+ critpath.bin si <= $CRITPATH_MAX_BYTES o, sinon taille seule)"
    echo "  validation post-session : build-id, sentinelles armées, résidu ≈ 0 (≤ $RESIDUAL_MAX_PCT %), cohérence callperf OK — sinon code 4"
    echo "  sortie : $OUT/  (rejouable hors console : --validate-only $OUT)"
    echo "  garde-fous : flock -n fd9, porte d'entrée c36ba73b exigée, md5 relu par flux avant lancement,"
    echo "               restauration A prouvée + trap EXIT, aucun Grove étranger touché"
    exit 0
fi

# ---- état de session / journaux ------------------------------------------------
mkdir -p "$OUT" || exit 1
JAR="$OUT/jar"; HDR="$OUT/hdr"; LOG="$OUT/session.log"
: > "$LOG"

say() { printf '%s  %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }

LOCKED=0; APP_PID=""; TOK=""; RESULT="unknown"; LAUNCHED=0
SHARE_TOUCHED=0; RESTORED=0; CLEANUP_DONE=0
LEDGER_SEEN=0; CALL_SEEN=0
SMB_AUTH="${SMB_AUTH:-/root/.xbox-smb}"
die() { say "ABORT: $*"; exit 1; }

# ---- outillage (repris de xbox-bindlayout-ab-session.sh) -------------------------
csrf() {
    curl -sS -k --connect-timeout 10 --max-time 25 -c "$JAR" -D "$HDR" \
         "$BASE/api/app/packagemanager/packages" -o /dev/null || return 1
    TOK=$(sed -n 's/^[Ss]et-[Cc]ookie:[[:space:]]*CSRF-Token=\([^;]*\).*/\1/p' "$HDR" | tr -d '\r' | head -n1)
    [ -n "${TOK:-}" ]
}
# pid / PFN / état de chaque Grove.exe ; code 3 si la liste est illisible
grove_rows() {
    curl -sS -k --connect-timeout 10 --max-time 20 "$BASE/api/resourcemanager/processes" \
        -o "$OUT/processes.json" || return 1
    python3 - "$OUT/processes.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8-sig"))
if "Processes" not in d: raise SystemExit(3)
for p in d.get("Processes") or []:
    if (p.get("ImageName") or "").lower() == "grove.exe":
        state = "suspended" if p.get("IsRunning") is False else "running"
        print("%s\t%s\t%s" % (p.get("ProcessId") or "", p.get("PackageFullName") or "", state))
PY
}
ours_pid() { grove_rows 2>/dev/null | awk -F'\t' -v p="$PFN" '$2 == p { print $1; exit }'; }
stop_ours() {
    local pid="$1" i still rows2
    [ -n "$pid" ] || return 0
    [ -n "$TOK" ] || csrf || return 1
    curl -sS -k --connect-timeout 10 --max-time 20 -b "$JAR" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token: $TOK" \
        -X DELETE "$BASE/api/taskmanager/process?pid=$pid" \
        -o /dev/null -w ' stop %{http_code}' | tee -a "$LOG"
    echo >> "$LOG"
    for i in $(seq 1 15); do
        if rows2=$(grove_rows); then
            still=$(printf '%s\n' "$rows2" | awk -F'\t' -v p="$PFN" '$2 == p { print $1; exit }')
            [ -z "$still" ] && { APP_PID=""; return 0; }
        else say "liste des processus indisponible pendant la confirmation ($i/15)"; fi
        sleep 2
    done
    say "WARNING: notre Grove ($still) toujours listé après 30 s"; return 1
}
put_file() { # $1=fichier local $2=nom distant $3=chemin distant encodé
    curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 \
        -b "$JAR" -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -F "file=@$1;filename=$2" -o /dev/null -w '%{http_code}' \
        "$BASE/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PFN&path=$3&filename=$2" \
        2>/dev/null || echo 000
}
get_file() { # $1=nom distant $2=destination [timeout]
    curl -sS -k --connect-timeout 10 --max-time "${3:-60}" -b "$JAR" -G \
        "$BASE/api/filesystem/apps/file" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o "$2" 2>/dev/null || true
}
del_file() { # $1=nom distant : supprime un fichier de LocalState (sentinelles/sondes)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $1 http %{http_code}\n" || true
}
shoot() { # $1=nom (t0|t30|t60)
    local f="$OUT/$1.png" code
    for _ in 1 2 3; do
        code=$(curl -sS -k --connect-timeout 10 --max-time 40 -o "$f" -w '%{http_code}' "$BASE/ext/screenshot") || code=000
        if [ "$code" = 200 ] && [ -s "$f" ]; then say "capture $1 http=200 $(stat -c %s "$f") bytes"; return 0; fi
        sleep 2
    done
    rm -f "$f"; say "capture $1 FAILED http=$code"; return 1
}
max_counter() { # $1=fichier log $2=regex -> plus grande valeur
    grep -oE "$2" "$1" 2>/dev/null | grep -oE '[0-9]+$' | sort -n | tail -1
}
seed() { # $1=fichier local $2=nom distant $3=contenu attendu
    local code rb
    code=$(put_file "$1" "$2" '%5CLocalState'); say "put $2 http=$code"
    [ "$code" = 200 ] || return 1
    sleep 1; get_file "$2" "$OUT/$2.readback"
    rb=$(cat "$OUT/$2.readback" 2>/dev/null | tr -d '\r\n')
    [ "$rb" = "$3" ] || { say "relecture $2 = '$rb' (attendu '$3')"; return 1; }
    say "$2 déposé et relu = $3"; return 0
}
# auth SMB : $SMB_AUTH passé directement à smbclient -A (aucun fichier
# temporaire créé, mot de passe jamais affiché).
# taille de la DLL du partage (annoncée par ls ; vide si illisible)
share_size() {
    local sz
    sz=$(timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
            -c "ls ps3base_uwp.dll" 2>/dev/null \
        | awk '$1 == "ps3base_uwp.dll" { print $2; exit }')
    case "${sz:-}" in ''|*[!0-9]*) return 1 ;; *) echo "$sz" ;; esac
}
# md5 de la DLL du partage relu PAR FLUX (smbclient -Tc - | tar -xOf - |
# md5sum) : aucune copie locale. Renseigne SHARE_MD5 (et SHARE_SIZE si ls ok).
share_md5() {
    local i got
    for i in 1 2 3; do
        got=$(timeout 240 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -Tc - ps3base_uwp.dll 2>/dev/null \
            | tar -xOf - 2>/dev/null | md5sum | cut -d' ' -f1)
        if [ -n "$got" ] && [ "${#got}" -eq 32 ]; then
            SHARE_MD5="$got"
            SHARE_SIZE=$(share_size || true)
            return 0
        fi
        say "lecture du partage par flux $i échouée"; sleep 3
    done
    return 1
}
# déploiement PAR LIEN SIGNÉ : curl pipe dans smbclient, aucun fichier
# local, aucun dépôt intermédiaire. SHARE_TOUCHED armé dès la 1re tentative
# (un put partiel doit déclencher la restauration).
put_share_url() { # $1=lien signé
    local i
    SHARE_TOUCHED=1; RESTORED=0
    for i in 1 2 3; do
        if curl -fsL "$1" | timeout 300 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then
            return 0
        fi
        say "déploiement par lien signé tentative $i échouée"; sleep 3
    done
    return 1
}
# déploiement d'une DLL locale durable (jamais de copie dans /tmp).
put_share() { # $1=dll locale durable
    local i
    for i in 1 2 3; do
        if timeout 180 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put $1 ps3base_uwp.dll" >/dev/null 2>&1; then
            SHARE_TOUCHED=1; RESTORED=0; return 0
        fi
        say "smbclient put tentative $i échouée"; sleep 3
    done
    return 1
}
# restaure c36ba73b depuis l'artefact durable et PROUVE le md5 par relecture
# en flux tar ; 0 seulement si conforme (RESTORED=1 alors posé).
restore_ref() {
    local i
    for i in 1 2 3; do
        put_share "$A_DLL" || { say "put de restauration $i refusé"; sleep 3; continue; }
        sleep 2
        if share_md5; then
            if [ "$SHARE_MD5" = "$A_MD5" ] && { [ -z "${SHARE_SIZE:-}" ] || [ "$SHARE_SIZE" = "$A_SIZE" ]; }; then
                say "c36ba73b restaurée: md5=$SHARE_MD5 (flux, aucune copie locale)"
                RESTORED=1; return 0
            fi
            say "restauration $i non conforme: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
        else say "relecture de restauration $i expirée"; fi
        sleep 3
    done
    RESTORED=0; return 1
}
release_lock() {
    if [ "$LOCKED" = 1 ]; then
        printf 'free %s\n' "$(date -Iseconds)" >&9 2>/dev/null || true
        flock -u 9 2>/dev/null || true; exec 9>&- 2>/dev/null || true
        LOCKED=0; say "lock released result=$RESULT"
    fi
}
# trap EXIT : arrêt de l'app, suppression des sentinelles, RESTAURATION
# c36ba73b (si le partage a été touché et n'est pas déjà prouvé restauré),
# temporaires purgés, verrou rendu. Les sorties restent sous $OUT.
cleanup() {
    [ "$CLEANUP_DONE" = 1 ] && return 0
    CLEANUP_DONE=1
    trap - EXIT INT TERM HUP
    if [ -n "${APP_PID:-}" ] && [ -n "${TOK:-}" ]; then
        say "cleanup: arrêt du Grove $APP_PID"
        stop_ours "$APP_PID" || say "cleanup: arrêt non confirmé"
        APP_PID=""
    fi
    if [ -n "${TOK:-}" ]; then
        del_file ledger >/dev/null 2>&1 || true
        del_file call_counters >/dev/null 2>&1 || true
        say "cleanup: sentinelles ledger/call_counters supprimées (best-effort)"
    fi
    if [ "$SHARE_TOUCHED" = 1 ] && [ "$RESTORED" != 1 ]; then
        say "cleanup: restauration c36ba73b (lancée=$LAUNCHED)"
        restore_ref || alarm "c36ba73b NON restaurée sur $SHARE/$SHARE_DIR — intervention manuelle requise (voir l'en-tête de ce script)"
    else
        RESTORED=1   # partage intact, ou relecture déjà conforme
    fi
    rm -f "$OUT"/*.readback "$OUT"/share-current.dll "$OUT"/readback.dll \
          "$OUT"/restore-readback.dll "$OUT"/prev-ps3base_uwp.dll 2>/dev/null || true
    say "temporaires purgés (aucun dépôt intermédiaire, aucun fichier >50 Mo hors artefacts)"
    release_lock
    if [ "$RESTORED" != 1 ]; then
        say "fin de session result=$RESULT restore=FAILED"
        exit 3
    fi
    say "fin de session result=$RESULT restore=ok"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

budget_left() { echo $(( DEADLINE - $(date +%s) )); }
build_id_of() { # $1=log -> premier 'build: id <X>' (même regex que xbox-metrics.py) ou vide
    grep -a -oE 'build:[[:space:]]*id[[:space:]]+[^[:space:]]+' "$1" 2>/dev/null | head -n1 | awk '{print $NF}'
}
t_inj_of() { # $1=log -> horodatage de la dernière injection ly- (info)
    python3 - "$1" <<'PY'
import re, sys
t = ""
for l in open(sys.argv[1], encoding="utf-8", errors="replace"):
    if "vpad file: ly-" in l:
        m = re.match(r"\S+\s+([0-9.]+)", l)
        if m: t = m.group(1)
print(t)
PY
}

# ---- verrou (flock -n sur fd 9) -------------------------------------------------
exec 9>>"$LOCK" || die "impossible d'ouvrir $LOCK"
if ! flock -n 9; then die "console occupée: $(tail -n 1 "$LOCK" 2>/dev/null)"; fi
LOCKED=1
printf '%s %s pid=%s budget=%s\n' "$AGENT" "$(date -Iseconds)" "$$" "$BUDGET" >&9
if [ "$(stat -c %i "$LOCK" 2>/dev/null)" != "$(stat -Lc %i "/proc/$$/fd/9" 2>/dev/null)" ]; then
    LOCKED=0; exec 9>&-; die "console.lock remplacé après la prise du verrou"
fi
DEADLINE=$(( $(date +%s) + BUDGET ))
say "verrou pris (manche unique sonde), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
say "A=$A_DLL md5=$A_MD5 ; sonde source=$PROBE_SRC kind=$PROBE_KIND md5=$PROBE_MD5"
say "auth SMB: $SMB_AUTH en direct (-A, aucun fichier temporaire)"

csrf || die "portail injoignable (GET /api/app/packagemanager/packages)"; say "csrf ok"

# aucun Grove étranger ; le nôtre est arrêté s'il traîne
rows=$(grove_rows) || die "liste des processus illisible"
foreign=""; ours=""
while IFS=$'\t' read -r pid pkg pstate; do
    [ -n "${pid:-}" ] || continue
    if [ "$pkg" = "$PFN" ]; then ours="$ours $pid"; say "Grove précédent $pid ($pstate) — arrêt"
    else foreign="$foreign $pid($pkg)"; fi
done <<< "$rows"
[ -n "$foreign" ] && die "Grove.exe d'un autre paquet en cours:$foreign — on n'y touche pas"
for p in $ours; do stop_ours "$p" || die "arrêt du Grove précédent impossible"; done
say "aucun Grove.exe actif"

# ---- porte d'entrée : c36ba73b doit être en place (md5 relu en flux) -----------
share_md5 || die "lecture de la DLL du partage impossible"
prev_md5="$SHARE_MD5"; prev_size="${SHARE_SIZE:-}"
say "DLL du partage: md5=$prev_md5 size=${prev_size:-?}"
printf '%s  %s\n' "$prev_md5" "${prev_size:-flux-md5-seul}" > "$OUT/prev-md5.txt"
if [ "$prev_md5" != "$A_MD5" ]; then
    die "c36ba73b absente du partage (md5=$prev_md5) — sonde précédente non restaurée : restaurer avant de mesurer"
fi

# sentinelles/sondes d'une session précédente : on les retire pour que les
# fichiers relus ensuite (mirrorphases/callperf/critpath) ne puissent venir
# que de CETTE manche, et pour repartir sur des sentinelles fraîches.
for stale in ledger call_counters chunk150 frameprof.csv mirrorphases.csv callperf.csv critpath.bin; do
    del_file "$stale" >/dev/null 2>&1 || true
done
say "LocalState nettoyé des sentinelles/sondes précédentes"

# ---- déploiement de la DLL sonde + md5 relu en flux (avant lancement) ----------
if [ "$PROBE_KIND" = url ]; then
    put_share_url "$PROBE_SRC" || die "déploiement sonde par lien signé échoué 3 fois"
else
    put_share "$PROBE_SRC" || die "smbclient put sonde échoué 3 fois"
fi
sleep 2
verified=0
for i in 1 2 3; do
    if share_md5; then
        if [ "$SHARE_MD5" = "$PROBE_MD5" ] && { [ -z "$PROBE_SIZE" ] || [ "$SHARE_SIZE" = "$PROBE_SIZE" ]; }; then verified=1; break; fi
        say "relecture $i différente: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
    else say "relecture $i expirée"; fi
    sleep 3
done
[ "$verified" = 1 ] || die "md5 sonde non vérifié sur le partage"
say "DLL sonde vérifiée sur le partage: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
printf '%s\n' "$SHARE_MD5" > "$OUT/share-md5.txt"

# fps_overlay + sentinelles ledger/call_counters (vides) + vpad, prouvés par relecture
printf '3' > "$OUT/fps_overlay"
seed "$OUT/fps_overlay" fps_overlay '3' || die "fps_overlay non déposé"
: > "$OUT/ledger"
seed "$OUT/ledger" ledger '' || die "sentinelle ledger non déposée"
: > "$OUT/call_counters"
seed "$OUT/call_counters" call_counters '' || die "sentinelle call_counters non déposée"
printf '%s\n' "$WALK_SCHED" > "$OUT/vpad.txt"
seed "$OUT/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad.txt non déposé"

# ---- lancement (seul paquet unif ; refus si Grove étranger) ---------------------
rows=$(grove_rows) || die "liste des processus illisible avant lancement"
while IFS=$'\t' read -r pid pkg pstate; do
    [ -n "${pid:-}" ] || continue
    [ "$pkg" = "$PFN" ] || die "Grove d'un autre paquet apparu avant lancement ($pid, $pkg)"
done <<< "$rows"
APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
    -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
    -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$OUT/launch.out" -w '%{http_code}') || launch=000
say "launch sonde http=$launch (aumid=$AUMID)"
[ "$launch" = 200 ] || die "lancement refusé"
LAUNCHED=1
for i in $(seq 1 30); do
    pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
done
[ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement"
say "en cours pid=$APP_PID"

# ---- nav jusqu'au monde : draws > 1 000 000 ET flips > 2 000, preuves vérifiées --
nav_deadline=$(( $(date +%s) + NAV_SECONDS )); WORLD=no; step=0; S=""; D=""; F=""; seen_id=""
while [ "$(date +%s)" -lt "$nav_deadline" ]; do
    [ "$(budget_left)" -lt 300 ] && die "budget insuffisant pour finir la manche (reste $(budget_left)s, réserve restauration 300s)"
    step=$(( step + 1 ))
    case $step in
        1) S='cross@1:0.6' ;;
        2) S='cross@1:0.8,cross@3:0.8' ;;
        3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
        4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
        *) S='cross@1:0.8' ;;
    esac
    printf '%s\n#n%d' "$S" "$step" > "$OUT/vpad.txt"
    code=$(put_file "$OUT/vpad.txt" vpad.txt '%5CLocalState')
    say "nav $step vpad http=$code schedule=$S"
    sleep 12; get_file ps3base.log "$OUT/nav.log"
    seen_id=$(build_id_of "$OUT/nav.log")
    grep -aq 'ledger found' "$OUT/nav.log" 2>/dev/null && LEDGER_SEEN=1
    grep -aq 'call_counters found' "$OUT/nav.log" 2>/dev/null && CALL_SEEN=1
    if [ -n "$seen_id" ] && [ "$seen_id" != "$EXPECT_PROBE_ID" ]; then
        die "build-id = '$seen_id' != attendu '$EXPECT_PROBE_ID' — mauvaise DLL déployée, manche invalide"
    fi
    D=$(max_counter "$OUT/nav.log" 'counters: draws [0-9]+')
    F=$(max_counter "$OUT/nav.log" 'rsx: flip [0-9]+')
    say "nav $step draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?} ledger_vu=$LEDGER_SEEN call_vu=$CALL_SEEN"
    if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
        WORLD="yes"; break
    fi
    [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav"; break; }
done
say "monde atteint: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
[ "$WORLD" = "yes" ] || die "monde non atteint (draws<=1M ou flips<=2000)"
[ "$seen_id" = "$EXPECT_PROBE_ID" ] || die "build-id '$EXPECT_PROBE_ID' jamais journalisé (vu: '${seen_id:-rien}') — manche invalide"
[ "$LEDGER_SEEN" = 1 ] || die "sentinelle ledger jamais vue armée dans ps3base.log — DLL sans le patch (ou log non flushé) : manche invalide"
[ "$CALL_SEEN" = 1 ] || die "sentinelle call_counters jamais vue armée dans ps3base.log — manche invalide"

# ---- marche mesurée 60 s : vpad ly- redéposé et relu, captures t0/t30/t60 --------
printf '%s\n' "$WALK_SCHED" > "$OUT/vpad.txt"
seed "$OUT/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad de marche non relu"
sleep 1
shoot t0 || say "WARNING capture t0 manquante"
sleep 30; shoot t30 || say "WARNING capture t30 manquante"
sleep 30; shoot t60 || say "WARNING capture t60 manquante"

# ---- arrêt du seul paquet, plus aucun Grove -------------------------------------
pid=$(ours_pid)
[ -n "$pid" ] && { stop_ours "$pid" || die "arrêt du Grove non confirmé"; }
APP_PID=""
rows=$(grove_rows) || die "liste des processus illisible après arrêt"
[ -z "$rows" ] || die "Grove encore listé après arrêt: $rows"
say "aucun Grove.exe restant"
LAUNCHED=0

# ---- récupération (après arrêt : log final a aggregate + cohérence atexit) -------
get_file ps3base.log "$OUT/ps3base.log" 180
log_size=$(stat -c %s "$OUT/ps3base.log" 2>/dev/null || echo 0)
say "ps3base.log $log_size octets (final, après arrêt)"
grep -a 'build:' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a -E 'ledger found|call_counters found' "$OUT/ps3base.log" 2>/dev/null | head -4 | tee -a "$LOG" || true
grep -a 'fps_overlay' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a 'vpad file:' "$OUT/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG" || true
grep -a -E 'mirrorphases|callperf:|critpath:' "$OUT/ps3base.log" 2>/dev/null | tail -8 | tee -a "$LOG" || true
D=$(max_counter "$OUT/ps3base.log" 'counters: draws [0-9]+'); F=$(max_counter "$OUT/ps3base.log" 'rsx: flip [0-9]+')
say "totaux fin: draws=${D:-?} flips=${F:-?} ; t_inj(ly-) = $(t_inj_of "$OUT/ps3base.log" || echo '?')"

for probe in mirrorphases.csv callperf.csv; do
    rm -f "$OUT/$probe"
    get_file "$probe" "$OUT/$probe" 180
    psz=$(stat -c %s "$OUT/$probe" 2>/dev/null || echo 0)
    if [ "$psz" -gt 0 ]; then
        say "$probe $psz octets, $(wc -l < "$OUT/$probe" 2>/dev/null) lignes"
    else
        say "WARNING $probe absent/vide — la validation post-session refusera (INVALIDE)"
    fi
done
# critpath.bin : conservé seulement s'il est petit ; sinon taille comptée puis jeté
rm -f "$OUT/critpath.bin"
get_file critpath.bin "$OUT/critpath.bin" 180
if [ -s "$OUT/critpath.bin" ]; then
    csz=$(stat -c %s "$OUT/critpath.bin")
    if [ "$csz" -le "$CRITPATH_MAX_BYTES" ]; then
        say "critpath.bin $csz octets (conservé, <= $CRITPATH_MAX_BYTES)"
    else
        printf '%s\n' "$csz" > "$OUT/critpath-size.txt"
        rm -f "$OUT/critpath.bin"
        say "critpath.bin $csz octets > seuil $CRITPATH_MAX_BYTES : taille comptée dans critpath-size.txt, fichier non conservé"
    fi
else
    say "WARNING critpath.bin absent/vide (preuve 5 non confirmée ; témoin seulement)"
fi

# ---- suppression des sentinelles, restauration A prouvée -------------------------
del_file ledger
del_file call_counters
say "sentinelles ledger/call_counters supprimées de LocalState"
restore_ref || die "c36ba73b NON restaurée — ne pas relancer de manche"
say "c36ba73b restaurée et prouvée (md5 relu en flux)"

# ---- contrôle final : plus aucun Grove, partage sur A ----------------------------
rows=$(grove_rows) || die "liste des processus illisible en fin de session"
[ -z "$rows" ] || die "Grove encore listé en fin de session: $rows"
say "aucun Grove.exe en fin de session"
share_md5 || die "relecture finale du partage impossible"
[ "$SHARE_MD5" = "$A_MD5" ] || die "partage final md5=$SHARE_MD5 != c36ba73b (restauration rejouée par le trap)"
say "partage final: c36ba73b prouvée (md5=$SHARE_MD5)"

# ---- validation post-session (résidu ≈ 0, cohérence OK, sonde prouvée) ----------
say "validation post-session sur $OUT (rejouable : --validate-only $OUT)"
validate_probe "$OUT" | tee -a "$LOG"
vrc=${PIPESTATUS[0]:-0}
# NB : pipefail propage déjà l'échec dans $? via PIPESTATUS ; re-lecture explicite :
if [ "$vrc" = 0 ]; then
    RESULT="validation=valide build=$EXPECT_PROBE_ID draws=${D:-?} flips=${F:-?}"
    say "VALIDATION: VALIDE — sonde prouvée, CSV exploitables (protocole §5)"
    exit 0
fi
bid=$(build_id_of "$OUT/ps3base.log")
RESULT="validation=invalide build=${bid:-rien} sonde_md5=$PROBE_MD5"
alarm "VALIDATION: INVALIDE — voir $OUT/validation.txt (manche à refaire, pas un résultat neutre)"
exit 4
