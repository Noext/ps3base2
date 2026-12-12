#!/usr/bin/env bash
# UNE session console A/B pour valider le layout réfléchi par masque
# (bindlayout) sur Xbox, contre la référence c36ba73b.
# Deux manches dans la MÊME prise de verrou (protocole
# docs/perf/XBOX-BINDLAYOUT-PROTOCOL.md §2/§5) : A = c36ba73b (défaut),
# B = bindlayout-clean-1435. Ordre par défaut A puis B, sans pause entre
# les manches ; ORDER=BA possible (voir options). Chaque manche :
# verrou console.lock (fd 9, flock -n), refus si un Grove étranger tourne,
# déploiement de la DLL de la manche par lien signé + pipe smbclient
# (curl | smbclient put /dev/stdin) ou fichier local durable — jamais de
# copie dans /tmp, aucun dépôt intermédiaire sur noext — md5 relu par flux
# tar sur SMB (smbclient -Tc - | tar -xOf - | md5sum, aucune copie locale),
# fps_overlay=3 + vpad `ly-@0.20:62` déposés et relus (LocalState),
# lancement Grove (paquet local.privategrove.unif via portail
# https://192.168.100.6:11443), nav cross@ jusqu'au monde
# (draws > 1 000 000 ET flips > 2 000) avec build-id journalisé vérifié
# (A=unversioned, B=bindlayout-clean-1435), marche mesurée 60 s
# (captures t0/t30/t60), récupération ps3base.log (requis ; frameprof.csv /
# critpath.bin doivent être ABSENTS — DLL prod, leur présence = manche
# contaminée, abort), arrêt du seul paquet unif, RESTAURATION c36ba73b
# prouvée par md5 relu en flux, « aucun Grove » confirmé sur la liste des
# processus du portail. La restauration est rejouée après CHAQUE manche
# et en trap EXIT (INT/TERM/HUP) ; non prouvée ⇒ code 3 et alarme.
# En fin de session : refus si les build-id des deux logs sont identiques
# (même binaire des deux côtés), puis verdict automatique
#   python3 xbox-metrics.py --paired A/ps3base.log B/ps3base.log
# (adopte/neutre/rejete/invalide, critère protocole §5 : fps +2 % stable
# ou draw −0,5 ms/img, 0 crash). Aucun fichier >50 Mo hors artefacts
# durables (/root/Dev/ps3/artifacts, /root/Dev/ps3/xbox-proof) ; les
# temporaires de session sont purgés en trap EXIT.
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR (checklist
#   XBOX-GO-CHECKLIST.md : ce script lève le bloquant « aucun script
#   session A/B », il ne vaut pas autorisation). Ne construit rien.
#
# Usage :
#   xbox-bindlayout-ab-session.sh [--dry-run] [--order AB|BA] [B-source] [tag]
#   B-source   : lien signé http(s) (pipe smbclient, md5 attendu requis via
#                $B_MD5, défaut 587b4646… = clean-1435) ou DLL locale durable
#                (md5/taille calculés et comparés aux attendus).
#                Omis : /root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll
#   --dry-run  : pré-contrôles seuls (fichiers, md5, outils), AUCUN contact
#                console/SMB, aucun verrou pris ; source B absente/illisible
#                ou md5 manquant pour un lien ⇒ exit 2. Affiche le plan.
#   --order AB : A (c36ba73b) puis B (bindlayout-clean-1435), défaut.
#                BA : B puis A (porte d'entrée : c36ba73b exigée quand même).
# Options (variables d'environnement) :
#   B_DLL B_MD5=587b4646ac44bceacf97ffc9d9621b49 B_SIZE=63689728
#   A_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll (md5/taille
#       c36ba73bee…/69076418 FIXES, validés contre le fichier)
#   EXPECT_A_ID=unversioned  EXPECT_B_ID=bindlayout-clean-1435
#   ORDER=AB|BA  NAV_SECONDS=300  BUDGET=2400 (deux manches)
#   WALK_SCHED='ly-@0.20:62'  OUT=/root/Dev/ps3/xbox-proof/bindlayout-session[-tag]
#   METRICS_PY (défaut : /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py,
#       sinon xbox-metrics.py à côté de ce script)
#   BASE=https://192.168.100.6:11443  PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
#   AUMID=local.privategrove.unif_6w2t429x7kbpe!App
#   SMB_AUTH (défaut : /root/.xbox-smb passé en direct à smbclient -A)
# Sorties : $OUT/{session.log,prev-md5.txt,verdict.json,verdict.md,
#               A|B/{ps3base.log,t0.png,t30.png,t60.png,share-md5.txt,nav.log}}
# Codes retour : 0 session ok + verdict adopte/neutre/rejete ;
#   1 abort en cours (restauration tentée par le trap) ;
#   2 pré-contrôle refusé (rien touché, aucun contact si --dry-run) ;
#   3 restauration c36ba73b NON prouvée (alarme) ;
#   4 verdict invalide/indeterminé (build-id identiques inclus).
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
B_SRC=""
TAG=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --order)   ORDER="${2:?--order attend AB ou BA}"; shift ;;
        --order=*) ORDER="${1#--order=}" ;;
        -h|--help)
            awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
            exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *)
            if [ -z "$B_SRC" ]; then B_SRC="$1"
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
OUT="${OUT:-/root/Dev/ps3/xbox-proof/bindlayout-session${TAG:+-$TAG}}"
AGENT="bindlayout-ab${TAG:+:$TAG}"
WALK_SCHED="${WALK_SCHED:-ly-@0.20:62}"
NAV_SECONDS="${NAV_SECONDS:-300}"
BUDGET="${BUDGET:-2400}"
DEADLINE=0
ORDER="${ORDER:-AB}"
case "$ORDER" in AB|BA) ;; *) echo "ORDER invalide: $ORDER (AB ou BA)" >&2; exit 2 ;; esac

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
EXPECT_A_ID="${EXPECT_A_ID:-unversioned}"
B_DLL_DEFAULT=/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll
B_SRC="${B_SRC:-${B_DLL:-$B_DLL_DEFAULT}}"
# '-' sans ':' : un B_MD5 explicitement vide doit refuser (lien sans md5),
# pas retomber silencieusement sur le défaut.
B_MD5="${B_MD5-587b4646ac44bceacf97ffc9d9621b49}"
B_SIZE="${B_SIZE-63689728}"
EXPECT_B_ID="${EXPECT_B_ID:-bindlayout-clean-1435}"

# ---- pré-contrôles : AUCUN contact console/SMB (exit 2 si refus) --------------
preflight_fail() { echo "REFUS: $*" >&2; exit 2; }
[ -r "$A_DLL" ] || preflight_fail "référence A absente/illisible: $A_DLL"
a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
[ "$a_md5" = "$A_MD5" ] || preflight_fail "référence A $A_DLL md5=$a_md5 != $A_MD5"
a_size=$(stat -c %s "$A_DLL")
[ "$a_size" = "$A_SIZE" ] || preflight_fail "référence A $A_DLL taille=$a_size != $A_SIZE"

B_KIND=local
case "$B_SRC" in
    http://*|https://*)
        B_KIND=url
        [ -n "$B_MD5" ] || preflight_fail "lien signé B sans md5 attendu (\$B_MD5 vide)"
        case "$B_MD5" in *[!0-9a-f]*|'') preflight_fail "B_MD5 malformé: $B_MD5" ;; esac
        [ "${#B_MD5}" -eq 32 ] || preflight_fail "B_MD5 doit faire 32 hex: $B_MD5 ($B_SRC)"
        ;;
    '')
        preflight_fail "source B manquante (aucun lien signé ni fichier local)" ;;
    *)
        [ -r "$B_SRC" ] || preflight_fail "DLL B illisible: $B_SRC (lien/fichier manquant)"
        b_md5=$(md5sum "$B_SRC" | cut -d' ' -f1)
        b_size=$(stat -c %s "$B_SRC")
        [ "$b_md5" = "$B_MD5" ] || preflight_fail "DLL B $B_SRC md5=$b_md5 != attendu $B_MD5"
        [ -z "$B_SIZE" ] || [ "$b_size" = "$B_SIZE" ] || preflight_fail "DLL B taille=$b_size != attendue $B_SIZE"
        ;;
esac
[ "$B_MD5" != "$A_MD5" ] || preflight_fail "B et A ont le même md5 ($B_MD5) — build-id forcément identiques, A/B invalide d'avance"

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"

METRICS_PY="${METRICS_PY:-}"
if [ -z "$METRICS_PY" ]; then
    for cand in /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py \
                "$(dirname "$0")/xbox-metrics.py"; do
        if [ -r "$cand" ]; then METRICS_PY="$cand"; break; fi
    done
fi
[ -n "$METRICS_PY" ] && [ -r "$METRICS_PY" ] || preflight_fail "xbox-metrics.py introuvable (\$METRICS_PY, xbox-proof/scripts/, à côté de ce script)"

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r /root/.xbox-smb ] || preflight_fail "auth SMB absente: ni \$SMB_AUTH ni /root/.xbox-smb"
fi

if [ "$DRY_RUN" = 1 ]; then
    echo "DRY-RUN bindlayout A/B — aucun contact console/SMB, aucun verrou pris"
    echo "  ordre des manches : $ORDER (A=c36ba73b d'abord si AB)"
    echo "  A : $A_DLL md5=$A_MD5 size=$A_SIZE build-id attendu '$EXPECT_A_ID'"
    if [ "$B_KIND" = url ]; then
        echo "  B : lien signé $B_SRC (pipe curl|smbclient) md5 attendu=$B_MD5 size=${B_SIZE:-?} build-id attendu '$EXPECT_B_ID'"
    else
        echo "  B : $B_SRC md5=$B_MD5 size=${B_SIZE:-$b_size} build-id attendu '$EXPECT_B_ID'"
    fi
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR budget=${BUDGET}s nav=${NAV_SECONDS}s marche='$WALK_SCHED' 60s"
    echo "  sortie : $OUT/{A,B}/ verdict : $METRICS_PY --paired A/ps3base.log B/ps3base.log"
    echo "  garde-fous : flock -n fd9, porte d'entrée c36ba73b exigée, md5 relu par flux"
    echo "               avant/après chaque manche, restauration A après chaque manche + trap EXIT,"
    echo "               build-id identiques refusés, frameprof.csv/critpath.bin interdits (DLL prod)"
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
SMB_AUTH="${SMB_AUTH:-/root/.xbox-smb}"
die() { say "ABORT: $*"; exit 1; }

# ---- outillage (repris de xbox-chunk150-session.sh) -----------------------------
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
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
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
del_file() { # $1=nom distant : supprime un fichier de LocalState (nettoyage sentinelles/sondes)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $1 http %{http_code}\n" || true
}
shoot() { # $1=dossier de manche $2=nom (t0|t30|t60)
    local f="$1/$2.png" code
    for _ in 1 2 3; do
        code=$(curl -sS -k --connect-timeout 10 --max-time 40 -o "$f" -w '%{http_code}' "$BASE/ext/screenshot") || code=000
        if [ "$code" = 200 ] && [ -s "$f" ]; then say "capture $1/$2 http=200 $(stat -c %s "$f") bytes"; return 0; fi
        sleep 2
    done
    rm -f "$f"; say "capture $1/$2 FAILED http=$code"; return 1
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
# trap EXIT : arrêt de l'app, RESTAURATION c36ba73b (si le partage a été
# touché et n'est pas déjà prouvé restauré), temporaires purgés, verrou
# rendu. Les sorties de session restent sous $OUT (artefact durable).
cleanup() {
    [ "$CLEANUP_DONE" = 1 ] && return 0
    CLEANUP_DONE=1
    trap - EXIT INT TERM HUP
    if [ -n "${APP_PID:-}" ] && [ -n "${TOK:-}" ]; then
        say "cleanup: arrêt du Grove $APP_PID"
        stop_ours "$APP_PID" || say "cleanup: arrêt non confirmé"
        APP_PID=""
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
t_inj_of() { # $1=log -> horodatage de la dernière injection ly- (info, fenêtre du protocole)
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

# ---- une manche (A ou B), dans la prise de verrou courante ---------------------
# $1=label(A|B) $2=kind(local|url) $3=source $4=md5 attendu $5=taille attendue
# $6=build-id attendu dans le log $7=manches restantes après celle-ci
run_round() {
    local label="$1" kind="$2" src="$3" wmd5="$4" wsz="$5" expect="$6" left="$7"
    local rdir="$OUT/$label" reserve=$(( 300 + 600 * left ))
    say "=== manche $label (source=$src md5=$wmd5 size=${wsz:-?} build-id attendu: $expect, manches restantes après: $left) ==="
    mkdir -p "$rdir" || die "dossier de manche illisible: $rdir"

    # sentinelles/sondes d'une session précédente : hors protocole (DLL prod,
    # §2.4/§6) — on les retire pour que frameprof.csv/critpath.bin relus
    # ensuite ne puissent venir que de CETTE manche.
    del_file chunk150 >/dev/null 2>&1 || true
    del_file ledger >/dev/null 2>&1 || true
    del_file frameprof.csv >/dev/null 2>&1 || true
    del_file critpath.bin >/dev/null 2>&1 || true

    # déploiement + md5 relu en flux (avant lancement)
    if [ "$kind" = url ]; then
        put_share_url "$src" || die "déploiement manche $label par lien signé échoué 3 fois"
    else
        put_share "$src" || die "smbclient put manche $label échoué 3 fois"
    fi
    sleep 2
    local verified=0 i
    for i in 1 2 3; do
        if share_md5; then
            if [ "$SHARE_MD5" = "$wmd5" ] && { [ -z "$wsz" ] || [ "$SHARE_SIZE" = "$wsz" ]; }; then verified=1; break; fi
            say "relecture $i différente: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
        else say "relecture $i expirée"; fi
        sleep 3
    done
    [ "$verified" = 1 ] || die "md5 manche $label non vérifié sur le partage"
    say "DLL manche $label vérifiée sur le partage: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
    printf '%s\n' "$SHARE_MD5" > "$rdir/share-md5.txt"

    # fps_overlay + vpad, prouvés par relecture (aucune sentinelle de sonde)
    printf '3' > "$rdir/fps_overlay"
    seed "$rdir/fps_overlay" fps_overlay '3' || die "fps_overlay manche $label non déposé"
    printf '%s\n' "$WALK_SCHED" > "$rdir/vpad.txt"
    seed "$rdir/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad.txt manche $label non déposé"

    # lancement (seul paquet unif ; refus si Grove étranger)
    rows=$(grove_rows) || die "liste des processus illisible avant lancement manche $label"
    while IFS=$'\t' read -r pid pkg pstate; do
        [ -n "${pid:-}" ] || continue
        [ "$pkg" = "$PFN" ] || die "Grove d'un autre paquet apparu avant lancement manche $label ($pid, $pkg)"
    done <<< "$rows"
    APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
    launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$rdir/launch.out" -w '%{http_code}') || launch=000
    say "launch manche $label http=$launch (aumid=$AUMID)"
    [ "$launch" = 200 ] || die "lancement manche $label refusé"
    LAUNCHED=1
    for i in $(seq 1 30); do
        pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
    done
    [ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement manche $label"
    say "en cours manche $label pid=$APP_PID"

    # nav jusqu'au monde : draws > 1 000 000 ET flips > 2 000, build-id vérifié
    local nav_deadline=$(( $(date +%s) + NAV_SECONDS )) WORLD=no step=0 S D F seen_id=""
    while [ "$(date +%s)" -lt "$nav_deadline" ]; do
        [ "$(budget_left)" -lt "$reserve" ] && die "budget insuffisant pour finir la manche $label (reste $(budget_left)s, réserve ${reserve}s)"
        step=$(( step + 1 ))
        case $step in
            1) S='cross@1:0.6' ;;
            2) S='cross@1:0.8,cross@3:0.8' ;;
            3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
            4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
            *) S='cross@1:0.8' ;;
        esac
        printf '%s\n#n%d' "$S" "$step" > "$rdir/vpad.txt"
        code=$(put_file "$rdir/vpad.txt" vpad.txt '%5CLocalState')
        say "nav $label $step vpad http=$code schedule=$S"
        sleep 12; get_file ps3base.log "$rdir/nav.log"
        seen_id=$(build_id_of "$rdir/nav.log")
        if [ -n "$seen_id" ] && [ "$seen_id" != "$expect" ]; then
            die "build-id manche $label = '$seen_id' != attendu '$expect' — mauvaise DLL déployée, manche invalide"
        fi
        D=$(max_counter "$rdir/nav.log" 'counters: draws [0-9]+')
        F=$(max_counter "$rdir/nav.log" 'rsx: flip [0-9]+')
        say "nav $label $step draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?}"
        if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
            WORLD="yes"; break
        fi
        [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav $label"; break; }
    done
    say "monde atteint manche $label: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
    [ "$WORLD" = "yes" ] || die "monde non atteint manche $label (draws<=1M ou flips<=2000)"
    [ "$seen_id" = "$expect" ] || die "build-id '$expect' jamais journalisé manche $label (vu: '${seen_id:-rien}') — manche invalide"

    # marche mesurée : vpad ly- redéposé et relu, captures t0/t30/t60
    printf '%s\n' "$WALK_SCHED" > "$rdir/vpad.txt"
    seed "$rdir/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad de marche manche $label non relu"
    sleep 1
    shoot "$rdir" t0 || say "WARNING capture t0 manche $label manquante"
    sleep 30; shoot "$rdir" t30 || say "WARNING capture t30 manche $label manquante"
    sleep 30; shoot "$rdir" t60 || say "WARNING capture t60 manche $label manquante"

    # journaux : ps3base.log requis ; frameprof.csv/critpath.bin interdits (DLL prod)
    get_file ps3base.log "$rdir/ps3base.log"
    log_size=$(stat -c %s "$rdir/ps3base.log" 2>/dev/null || echo 0)
    say "ps3base.log manche $label $log_size octets"
    [ "$log_size" -gt 0 ] || die "ps3base.log absent/vide manche $label — manche sans preuve, on restaure quand même"
    local bid; bid=$(build_id_of "$rdir/ps3base.log")
    grep -a 'build:' "$rdir/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
    grep -a 'fps_overlay' "$rdir/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
    grep -a 'vpad file:' "$rdir/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG"
    [ "$bid" = "$expect" ] || die "build-id final manche $label = '${bid:-rien}' != '$expect' — manche invalide"
    say "build-id manche $label: $bid ; t_inj(ly-) = $(t_inj_of "$rdir/ps3base.log" || echo '?')"
    D=$(max_counter "$rdir/ps3base.log" 'counters: draws [0-9]+'); F=$(max_counter "$rdir/ps3base.log" 'rsx: flip [0-9]+')
    say "totaux fin manche $label: draws=${D:-?} flips=${F:-?}"

    local probe present=0
    for probe in frameprof.csv critpath.bin; do
        rm -f "$rdir/$probe"
        get_file "$probe" "$rdir/$probe" 180
        if [ -s "$rdir/$probe" ]; then
            say "ALARME manche $label: $probe présent ($(stat -c %s "$rdir/$probe") o) — DLL prod contaminée (sonde armée ?), manche à refaire"
            present=1
        fi
    done
    [ "$present" = 0 ] || die "manche $label contaminée (sonde active) — invalide, on restaure A"

    # arrêt du seul paquet, plus aucun Grove, restauration A prouvée
    pid=$(ours_pid)
    [ -n "$pid" ] && { stop_ours "$pid" || die "arrêt du Grove manche $label non confirmé"; }
    APP_PID=""
    rows=$(grove_rows) || die "liste des processus illisible après arrêt manche $label"
    [ -z "$rows" ] || die "Grove encore listé après arrêt manche $label: $rows"
    say "aucun Grove.exe restant après manche $label"
    LAUNCHED=0
    restore_ref || die "c36ba73b NON restaurée après manche $label — ne pas continuer"
    say "=== fin manche $label (restaurée et prouvée) ==="
}

# ---- verrou (flock -n sur fd 9) -------------------------------------------------
exec 9>>"$LOCK" || die "impossible d'ouvrir $LOCK"
if ! flock -n 9; then die "console occupée: $(tail -n 1 "$LOCK" 2>/dev/null)"; fi
LOCKED=1
printf '%s %s pid=%s ordre=%s\n' "$AGENT" "$(date -Iseconds)" "$$" "$ORDER" >&9
if [ "$(stat -c %i "$LOCK" 2>/dev/null)" != "$(stat -Lc %i "/proc/$$/fd/9" 2>/dev/null)" ]; then
    LOCKED=0; exec 9>&-; die "console.lock remplacé après la prise du verrou"
fi
DEADLINE=$(( $(date +%s) + BUDGET ))
say "verrou pris (ordre=$ORDER), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
say "A=$A_DLL md5=$A_MD5 ; B source=$B_SRC kind=$B_KIND md5=$B_MD5"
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

# ---- les deux manches, dans la même prise de verrou ----------------------------
if [ "$ORDER" = AB ]; then FIRST=A; SECOND=B; else FIRST=B; SECOND=A; fi
run_one() {
    case "$1" in
        A) run_round A local "$A_DLL" "$A_MD5" "$A_SIZE" "$EXPECT_A_ID" "$2" ;;
        B) run_round B "$B_KIND" "$B_SRC" "$B_MD5" "${B_SIZE:-}" "$EXPECT_B_ID" "$2" ;;
    esac
}
run_one "$FIRST" 1
run_one "$SECOND" 0

# ---- contrôle final : plus aucun Grove, partage sur A ---------------------------
rows=$(grove_rows) || die "liste des processus illisible en fin de session"
[ -z "$rows" ] || die "Grove encore listé en fin de session: $rows"
say "aucun Grove.exe en fin de session"
share_md5 || die "relecture finale du partage impossible"
[ "$SHARE_MD5" = "$A_MD5" ] || die "partage final md5=$SHARE_MD5 != c36ba73b (restauration rejouée par le trap)"
say "partage final: c36ba73b prouvée (md5=$SHARE_MD5)"

# ---- verdict automatique (refus si build-id identiques) -------------------------
id_a=$(build_id_of "$OUT/A/ps3base.log"); id_b=$(build_id_of "$OUT/B/ps3base.log")
say "build-id A='$id_a' B='$id_b'"
if [ -n "$id_a" ] && [ "$id_a" = "$id_b" ]; then
    RESULT="verdict=invalide build-id-identiques=$id_a"
    say "VERDICT: invalide (build-id identiques: $id_a) — même binaire des deux côtés, A/B refusé"
    printf '%s\n' '{"verdict":"invalide","reasons":["build-id identiques"]}' > "$OUT/verdict.json"
    exit 4
fi
say "verdict: python3 $METRICS_PY --paired $OUT/A/ps3base.log $OUT/B/ps3base.log"
if timeout 120 python3 "$METRICS_PY" --paired "$OUT/A/ps3base.log" "$OUT/B/ps3base.log" \
        --markdown --out "$OUT/verdict.json" | tee "$OUT/verdict.md" | tee -a "$LOG"; then
    verdict=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("verdict","?"))' "$OUT/verdict.json" 2>/dev/null || echo indetermine)
else
    verdict=indetermine
    alarm "xbox-metrics.py --paired a échoué — verdict indéterminé (logs conservés sous $OUT/A et $OUT/B)"
fi
RESULT="verdict=$verdict id_a=$id_a id_b=$id_b ordre=$ORDER"
say "VERDICT: $verdict"
case "$verdict" in
    adopte|neutre|rejete) exit 0 ;;
    *) exit 4 ;;
esac
