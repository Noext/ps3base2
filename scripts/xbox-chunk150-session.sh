#!/usr/bin/env bash
# UNE session console pour valider PS3BASE_WGPU_CHUNK_DRAWS=150 sur Xbox.
# Enchaîne : verrou console.lock, refus si un Grove étranger tourne, contrôle
# que c36ba73b est bien en place sur le partage, déploiement de la DLL
# chunk150 (lien signé + pipe smbclient, aucun dépôt intermédiaire sur noext),
# md5 relu par flux tar sur SMB, sentinelle LocalState\chunk150 déposée et
# relue, fps_overlay=3 + vpad `ly-@0.20:62`, lancement, nav jusqu'au monde
# (draws > 1 000 000 et flips > 2 000), vérification que le log a vu la
# sentinelle chunk150, marche 60 s, captures t0/t30/t60, ps3base.log +
# frameprof.csv (+ critpath.bin si la DLL le produit), arrêt du seul paquet
# GTA, RESTAURATION c36ba73b vérifiée par md5 relu en flux, « aucun Grove »,
# verrou rendu. Aucun fichier >50 Mo n'est écrit hors des artefacts durables
# (/root/Dev/ps3/artifacts, /root/Dev/ps3/xbox-proof) ; les temporaires de
# session sont purgés en fin de course (trap EXIT).
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR. Ce script ne
#   construit rien : la DLL chunk150 doit avoir été construite par une
#   session séparée (arbre c36ba73b + patch sentinelle décrit dans
#   docs/perf/XBOX-CHUNK150-PROTOCOL.md), son md5 est journalisé avant tout
#   contact avec la console. Le déploiement se fait par lien signé
#   (sandbox_fetch depuis le bac de build Harbor, ou sandbox_repo_serve)
#   pipé dans smbclient — jamais par un fichier déposé sur noext.
#
# Usage : xbox-chunk150-session.sh <lien-signe-ou-dll-locale> [tag] [md5-attendu] [taille-attendue]
#   lien signé (http/https) : md5-attendu obligatoire (arg3 ou $CHUNK_MD5),
#   taille optionnelle (arg4 ou $CHUNK_SIZE). DLL locale : md5/taille calculés.
#   tag (optionnel) suffixe le dossier de sortie : chunk150-session-<tag>
# Sorties : /root/Dev/ps3/xbox-proof/chunk150-session/   (ou chunk150-session-<tag>/)
#   session.log  prev-md5.txt  share-md5.txt
#   ps3base.log  frameprof.csv  critpath.bin (si produit)  t0.png t30.png t60.png
#
# Référence à restaurer (OBLIGATOIRE, artefact durable) :
#   /root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll  md5 c36ba73beeb2ce327c031a3249c4a6ff
# Restauration manuelle si la machine est perdue en cours de route :
#   smbclient -A /root/.xbox-smb //192.168.100.100/xbox-dev \
#     -D gta-unif -c "put /root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll ps3base_uwp.dll"
#   puis relire le md5 du partage par flux (aucune copie locale) :
#   smbclient -A /root/.xbox-smb //192.168.100.100/xbox-dev -D gta-unif \
#     -Tc - ps3base_uwp.dll | tar -xOf - | md5sum
#   doit valoir c36ba73beeb2ce327c031a3249c4a6ff (69 076 418 octets).
#   Sans cette preuve, NE PAS relancer de session.
#
# Le script REFUSE de démarrer si le partage ne porte pas c36ba73b (sonde
# précédente non restaurée), et REFUSE de finir si la restauration n'est pas
# prouvée : code 3 et alarme, même après une erreur (trap EXIT).
set -uo pipefail
export LC_ALL=C

DLL="${1:?usage: xbox-chunk150-session.sh <lien-signe-ou-dll-locale> [tag] [md5-attendu] [taille]}"
TAG="${2:-}"
CHUNK_MD5="${3:-${CHUNK_MD5:-}}"
CHUNK_SIZE="${4:-${CHUNK_SIZE:-}}"
BASE="${BASE:-https://192.168.100.6:11443}"
PFN="${PFN:-local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe}"
AUMID="${AUMID:-local.privategrove.unif_6w2t429x7kbpe!App}"
LOCK=/root/Dev/ps3/console.lock
SHARE=//192.168.100.100/xbox-dev
SHARE_DIR=gta-unif
OUT="${OUT:-/root/Dev/ps3/xbox-proof/chunk150-session${TAG:+-$TAG}}"
AGENT="chunk150${TAG:+:$TAG}"
WALK_SCHED='ly-@0.20:62'
NAV_SECONDS="${NAV_SECONDS:-300}"
BUDGET=1200
DEADLINE=0

REF_DLL="${REF_DLL:-/root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll}"
REF_MD5=c36ba73beeb2ce327c031a3249c4a6ff
REF_SIZE=69076418
PROBE_CSV="${PROBE_CSV:-frameprof.csv}"   # écrit par une DLL sonde dans \LocalState (absent sur c36ba73b nu)

mkdir -p "$OUT" || exit 1
JAR="$OUT/jar"; HDR="$OUT/hdr"; LOG="$OUT/session.log"
: > "$LOG"

say() { printf '%s  %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }

LOCKED=0; APP_PID=""; TOK=""; RESULT="unknown"; LAUNCHED=0
SHARE_TOUCHED=0; RESTORED=0; CLEANUP_DONE=0; CHUNK150_SEEN=0
TMP_AUTH=""
die() { say "ABORT: $*"; exit 1; }

# ---- outillage ---------------------------------------------------------------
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
del_file() { # $1=nom distant : supprime un fichier de LocalState (nettoyage sentinelles)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $1 http %{http_code}\n" || true
}
shoot() {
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
# auth SMB : $SMB_AUTH si fourni, sinon /root/.xbox-smb passé directement à
# smbclient -A (même format que xbox-bindlayout-transfer.sh : aucune copie
# temporaire, aucun fichier créé). Le mot de passe n'est jamais affiché.
setup_smb_auth() {
    if [ -n "${SMB_AUTH:-}" ]; then
        [ -r "$SMB_AUTH" ] || die "auth SMB illisible: $SMB_AUTH"
        return 0
    fi
    [ -r /root/.xbox-smb ] || die "auth SMB absente: ni \$SMB_AUTH ni /root/.xbox-smb"
    SMB_AUTH=/root/.xbox-smb
    say "auth SMB: /root/.xbox-smb en direct (-A, aucun fichier temporaire)"
}
# taille de la DLL du partage ( announced par ls ; vide si illisible)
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
# déploiement de la DLL candidate PAR LIEN SIGNÉ : curl pipe dans smbclient,
# aucun fichier local, aucun dépôt intermédiaire. SHARE_TOUCHED est armé dès
# la première tentative (un put partiel doit déclencher la restauration).
put_share_url() { # $1=lien signé
    local i
    SHARE_TOUCHED=1
    for i in 1 2 3; do
        if curl -fsL "$1" | timeout 300 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then
            return 0
        fi
        say "déploiement par lien signé tentative $i échouée"; sleep 3
    done
    return 1
}
# déploiement d'une DLL locale (restauration depuis l'artefact durable sous
# /root/Dev/ps3/artifacts, ou DLL locale explicite) ; jamais de copie dans /tmp.
put_share() { # $1=dll locale durable
    local i
    for i in 1 2 3; do
        if timeout 180 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put $1 ps3base_uwp.dll" >/dev/null 2>&1; then
            SHARE_TOUCHED=1; return 0
        fi
        say "smbclient put tentative $i échouée"; sleep 3
    done
    return 1
}
# restaure c36ba73b depuis l'artefact durable et PROUVE le md5 par relecture
# en flux tar ; 0 seulement si conforme
restore_ref() {
    local i
    for i in 1 2 3; do
        put_share "$REF_DLL" || { say "put de restauration $i refusé"; sleep 3; continue; }
        sleep 2
        if share_md5; then
            if [ "$SHARE_MD5" = "$REF_MD5" ] && { [ -z "${SHARE_SIZE:-}" ] || [ "$SHARE_SIZE" = "$REF_SIZE" ]; }; then
                say "c36ba73b restaurée: md5=$SHARE_MD5 (flux, aucune copie locale)"
                return 0
            fi
            say "restauration $i non conforme: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
        else say "relecture de restauration $i expirée"; fi
        sleep 3
    done
    return 1
}
release_lock() {
    if [ "$LOCKED" = 1 ]; then
        printf 'free %s\n' "$(date -Iseconds)" >&9 2>/dev/null || true
        flock -u 9 2>/dev/null || true; exec 9>&- 2>/dev/null || true
        LOCKED=0; say "lock released result=$RESULT"
    fi
}
# trap EXIT : arrêt de l'app, RESTAURATION c36ba73b, temporaires purgés,
# verrou rendu. Les sorties de session (logs, captures) restent sous $OUT
# (artefact durable) ; seuls les fichiers-volants de session sont supprimés.
cleanup() {
    [ "$CLEANUP_DONE" = 1 ] && return 0
    CLEANUP_DONE=1
    trap - EXIT INT TERM HUP
    if [ -n "${APP_PID:-}" ] && [ -n "${TOK:-}" ]; then
        say "cleanup: arrêt du Grove $APP_PID"
        stop_ours "$APP_PID" || say "cleanup: arrêt non confirmé"
        APP_PID=""
    fi
    if [ "$SHARE_TOUCHED" = 1 ]; then
        say "cleanup: restauration c36ba73b (chunk150 lancée=$LAUNCHED)"
        if restore_ref; then RESTORED=1; else alarm "c36ba73b NON restaurée sur $SHARE/$SHARE_DIR — intervention manuelle requise (voir l'en-tête de ce script)"; fi
    else
        RESTORED=1   # le partage n'a jamais été modifié
    fi
    [ -n "${TMP_AUTH:-}" ] && rm -f "$TMP_AUTH"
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

# ---- pré-contrôles (aucune modification, aucun contact console/SMB) ----------
[ -r "$REF_DLL" ] || { echo "référence absente: $REF_DLL" >&2; exit 2; }
ref_md5=$(md5sum "$REF_DLL" | cut -d' ' -f1)
[ "$ref_md5" = "$REF_MD5" ] || { echo "référence $REF_DLL md5=$ref_md5 != $REF_MD5" >&2; exit 2; }
ref_size=$(stat -c %s "$REF_DLL")
[ "$ref_size" = "$REF_SIZE" ] || { echo "référence $REF_DLL taille=$ref_size != $REF_SIZE" >&2; exit 2; }
IS_URL=0
case "$DLL" in
    http://*|https://*)
        IS_URL=1
        [ -n "$CHUNK_MD5" ] || { echo "lien signé : md5 attendu requis (arg3 ou \$CHUNK_MD5)" >&2; exit 2; }
        want_md5="$CHUNK_MD5"; want_size="$CHUNK_SIZE"
        ;;
    *)
        [ -r "$DLL" ] || { echo "DLL chunk150 illisible: $DLL" >&2; exit 2; }
        want_md5=$(md5sum "$DLL" | cut -d' ' -f1); want_size=$(stat -c %s "$DLL")
        ;;
esac
say "chunk150 source=$DLL md5=$want_md5 size=${want_size:-?}"
say "référence à restaurer $REF_MD5 ($REF_SIZE octets) depuis $REF_DLL"
[ "$want_md5" = "$REF_MD5" ] && die "la DLL à déployer EST la référence c36ba73b — ce n'est pas la DLL chunk150"
command -v smbclient >/dev/null || die "smbclient absent du PATH"
command -v curl >/dev/null || die "curl absent du PATH"
command -v python3 >/dev/null || die "python3 absent du PATH"
setup_smb_auth

# ---- verrou (flock -n sur fd 9) -----------------------------------------------
exec 9>>"$LOCK" || die "impossible d'ouvrir $LOCK"
if ! flock -n 9; then die "console occupée: $(tail -n 1 "$LOCK" 2>/dev/null)"; fi
LOCKED=1
printf '%s %s pid=%s\n' "$AGENT" "$(date -Iseconds)" "$$" >&9
if [ "$(stat -c %i "$LOCK" 2>/dev/null)" != "$(stat -Lc %i "/proc/$$/fd/9" 2>/dev/null)" ]; then
    LOCKED=0; exec 9>&-; die "console.lock remplacé après la prise du verrou"
fi
DEADLINE=$(( $(date +%s) + BUDGET ))
say "verrou pris, budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"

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

# ---- porte d'entrée : c36ba73b doit être en place (md5 relu en flux) --------
share_md5 || die "lecture de la DLL du partage impossible"
prev_md5="$SHARE_MD5"; prev_size="${SHARE_SIZE:-}"
say "DLL du partage: md5=$prev_md5 size=${prev_size:-?}"
printf '%s  %s\n' "$prev_md5" "${prev_size:-flux-md5-seul}" > "$OUT/prev-md5.txt"
if [ "$prev_md5" != "$REF_MD5" ]; then
    die "c36ba73b absente du partage (md5=$prev_md5) — sonde précédente non restaurée : restaurer avant de mesurer"
fi

# ---- déploiement de la DLL chunk150 (lien signé + pipe) + md5 relu en flux --
if [ "$IS_URL" = 1 ]; then
    put_share_url "$DLL" || die "déploiement chunk150 par lien signé échoué 3 fois"
else
    put_share "$DLL" || die "smbclient put de la DLL chunk150 échoué 3 fois"
fi
sleep 2
verified=0
for i in 1 2 3; do
    if share_md5; then
        if [ "$SHARE_MD5" = "$want_md5" ] && { [ -z "$want_size" ] || [ "$SHARE_SIZE" = "$want_size" ]; }; then verified=1; break; fi
        say "relecture $i différente: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
    else say "relecture $i expirée"; fi
    sleep 3
done
[ "$verified" = 1 ] || die "md5 de la DLL chunk150 non vérifié sur le partage"
say "DLL chunk150 vérifiée sur le partage: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
printf '%s\n' "$SHARE_MD5" > "$OUT/share-md5.txt"

# ---- sentinelles + fps_overlay + vpad, prouvés par relecture -----------------
printf '3' > "$OUT/fps_overlay"
seed "$OUT/fps_overlay" fps_overlay '3' || die "fps_overlay non déposé (LocalAppData absent ? lancer une fois, arrêter, redéposer)"
# sentinelle chunk150 : arme PS3BASE_WGPU_CHUNK_DRAWS=150 dans uwp_entry (patch
# minimal décrit dans docs/perf/XBOX-CHUNK150-PROTOCOL.md). Contenu indifférent.
: > "$OUT/chunk150"
seed "$OUT/chunk150" chunk150 '' || die "sentinelle chunk150 non déposée"
# sentinelle ledger (optionnelle) : arme PS3BASE_LEDGER_PROBE si la DLL
# embarque le patch e90c75af ; sans lui, chunkpost est indisponible (WARNING).
# Sur c36ba73b nu le fichier est ignoré — le déposer ne change rien au rendu.
: > "$OUT/ledger"
seed "$OUT/ledger" ledger '' || say "WARNING ledger non déposé (ventilation chunkpost indisponible)"
printf '%s\n' "$WALK_SCHED" > "$OUT/vpad.txt"
seed "$OUT/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad.txt ($WALK_SCHED) non déposé"

# ---- lancement --------------------------------------------------------------
rows=$(grove_rows) || die "liste des processus illisible avant lancement"
while IFS=$'\t' read -r pid pkg pstate; do
    [ -n "${pid:-}" ] || continue
    [ "$pkg" = "$PFN" ] || die "Grove d'un autre paquet apparu avant lancement ($pid, $pkg)"
done <<< "$rows"
APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
    -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
    -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$OUT/launch.out" -w '%{http_code}') || launch=000
say "launch http=$launch (aumid=$AUMID)"
[ "$launch" = 200 ] || die "lancement refusé"
LAUNCHED=1
for i in $(seq 1 30); do
    pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
done
[ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement"
say "en cours pid=$APP_PID"

# ---- nav jusqu'au monde : draws > 1 000 000 ET flips > 2 000 -----------------
nav_deadline=$(( $(date +%s) + NAV_SECONDS )); WORLD="no"; step=0
while [ "$(date +%s)" -lt "$nav_deadline" ]; do
    [ "$(budget_left)" -lt 240 ] && die "budget insuffisant pour finir la manche"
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
    grep -aq 'chunk150' "$OUT/nav.log" 2>/dev/null && CHUNK150_SEEN=1
    D=$(max_counter "$OUT/nav.log" 'counters: draws [0-9]+')
    F=$(max_counter "$OUT/nav.log" 'rsx: flip [0-9]+')
    say "nav $step draws=${D:-?} flips=${F:-?} chunk150_vu=$CHUNK150_SEEN"
    if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
        WORLD="yes"; break
    fi
    [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav"; break; }
done
say "monde atteint: $WORLD (draws=${D:-?} flips=${F:-?})"
[ "$WORLD" = "yes" ] || die "monde non atteint (draws<=1M ou flips<=2000)"
[ "$CHUNK150_SEEN" = 1 ] || die "sentinelle chunk150 jamais vue dans ps3base.log — la DLL déployée n'embarque pas le patch (ou le log n'a pas flush) : manche invalide"

# ---- marche mesurée : ly-@0.20:62 redéposé et relu --------------------------
printf '%s\n' "$WALK_SCHED" > "$OUT/vpad.txt"
seed "$OUT/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad de marche non relu"
sleep 1
shoot t0
sleep 30; shoot t30
sleep 30; shoot t60

# ---- journaux : ps3base.log (requis) + frameprof.csv / critpath.bin (si produits)
get_file ps3base.log "$OUT/ps3base.log"
log_size=$(stat -c %s "$OUT/ps3base.log" 2>/dev/null || echo 0)
say "ps3base.log $log_size octets"
[ "$log_size" -gt 0 ] || die "ps3base.log absent/vide — manche sans preuve, on restaure quand même"
grep -a 'build:' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
grep -a 'chunk150' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
grep -a 'fps_overlay' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
grep -a 'vpad file:' "$OUT/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG"
D=$(max_counter "$OUT/ps3base.log" 'counters: draws [0-9]+'); F=$(max_counter "$OUT/ps3base.log" 'rsx: flip [0-9]+')
say "totaux fin: draws=${D:-?} flips=${F:-?}"

rm -f "$OUT/$PROBE_CSV"
get_file "$PROBE_CSV" "$OUT/$PROBE_CSV" 180
csv_size=$(stat -c %s "$OUT/$PROBE_CSV" 2>/dev/null || echo 0)
if [ "$csv_size" -gt 0 ]; then
    say "$PROBE_CSV $csv_size octets, $(wc -l < "$OUT/$PROBE_CSV" 2>/dev/null) lignes"
else
    say "WARNING $PROBE_CSV absent/vide: métriques lues dans ps3base.log (c36ba73b nu n'écrit pas ce fichier)"
fi
rm -f "$OUT/critpath.bin"
get_file critpath.bin "$OUT/critpath.bin" 240
if [ -s "$OUT/critpath.bin" ]; then
    say "critpath.bin $(stat -c %s "$OUT/critpath.bin") octets"
else
    say "WARNING critpath.bin absent/vide (attendu sur c36ba73b nu : pas de sonde critpath)"
fi
# retire les sentinelles pour ne pas polluer la référence restaurée
del_file chunk150
del_file ledger

# ---- arrêt, restauration prouvée, aucun Grove -------------------------------
pid=$(ours_pid)
[ -n "$pid" ] && { stop_ours "$pid" || say "WARNING arrêt non confirmé"; }
rows=$(grove_rows) || die "liste des processus illisible après arrêt"
if [ -z "$rows" ]; then say "aucun Grove.exe restant"; else say "WARNING Grove encore listé: $rows"; fi

restore_ref || die "c36ba73b NON restaurée — ne pas relancer de manche"
RESTORED=1; RESULT="ok world=$WORLD walk=$WALK_SCHED chunk150dll=$want_md5 chunk150_vu=$CHUNK150_SEEN csv=$csv_size"
say "fin de manche result=$RESULT"
exit 0
