#!/usr/bin/env bash
# Session Xbox DEUX BOOTS consécutifs d'UNE DLL candidate (pipecache) :
# boot1 cache froid MESURÉ -> arrêt app SANS purge -> boot2 cache chaud
# MESURÉ -> restauration c36ba73b prouvée + verrou rendu. Pas d'A/B
# intercalé avec la référence (imposé par le superviseur) : on juge
# froid vs chaud sur la même DLL, dans la même prise de verrou.
# Adapté de xbox-warmcache-ab-session.sh (perf-final) : purge prouvée
# AVANT boot1 seulement, déploiement unique md5 en flux, deux lancements
# sans purge ni redéploiement entre eux, restauration prouvée + trap
# EXIT. Reprls de xbox-live-ab-session.sh / xbox-fair-ab-session.sh :
# garde de tour + garde append-only console.lock, --probe frames-hist.
# Capteurs récupérés à CHAQUE boot : ps3base.log, LocalState\session\
# frames.bin + frametimeline.csv (+summary, ps3base-session.log).
# Preuve cache survécu : compteur `pipecache: loaded=N` lu dans le log
# de boot2 ; N==0 (ou ligne absente) => INVALIDE (code 4), jamais lu
# comme un résultat froid.
# Usage : xbox-two-boot-session.sh [--dry-run] [--probe frames-hist] [--presentmode]
#   --presentmode (désactivé par défaut, gta-unif uniquement) : déploie/restaure la coquille présentmode (fa0ce0c4…) après préflight officiel ; tout autre partage refusé (jamais lego-unif ni local.privategrove.shell).
#                                   [--no-purge | --purge-first-only]
#                                   [candidate-source] [tag]
#   --no-purge (PURGE_MODE=none) : AUCUNE purge avant boot1 ; journal
#                « PURGE SAUTEE (--no-purge) » + inventaire du cache avant
#                chaque boot (leviers à mots persistés : precreate-walk /
#                pipecache obtiennent sinon missed≈105, created≈0). Entre
#                boot1/boot2 il n'y a DÉJÀ jamais de purge ; ce flag gouverne
#                boot1 seul. --purge-first-only = purge avant boot1 seul
#                (défaut explicite). Voir docs/perf/NO-PURGE-MODE.md.
#   Le verdict REFUSE toute comparaison de boots d'états de purge différents
#   (froid vs chaud) : purge_mode écrit par boot, relu au verdict.
#   source : smb:_candidates/gta/<id>.dll (CAND_MD5 requis), lien signé
#            http(s) (CAND_MD5 requis), ou DLL locale durable.
#            Omis : /root/Dev/ps3/artifacts/xbox/pipecache-disk-2350.dll
# Env : CAND_MD5 CAND_SIZE EXPECT_ID NAV_SECONDS BUDGET WALK_SCHED OUT
#       MECHANISM_PY (xbox-mechanism.py --compare boot1 boot2) SMB_AUTH PROBE
# Codes : 0 deux boots mesurés + cache chaud prouvé ; 1 abort ;
#         2 pré-contrôle (rien touché) ; 3 restauration KO ;
#         4 mesure invalide (loaded==0 au boot2, sonde non armée…).
# NE LANCER QUE SUR AUTORISATION DU SUPERVISEUR. Ne construit rien.
# Interdits : aucun http.server, aucun fichier >50 Mo hors artefacts,
#             aucun bundle sur noext (flux smbclient/curl seulement).
set -uo pipefail
export LC_ALL=C
# --- auto-exec immutable (incident 12/12 22:36 ; docs/perf/SCRIPT-IMMUTABILITY.md) ---
_IMMUT_SRC="$(dirname "$0")/xbox-immutable.sh"
[ -r "$_IMMUT_SRC" ] || _IMMUT_SRC="/root/Dev/ps3/xbox-proof/scripts/xbox-immutable.sh"
[ -r "$_IMMUT_SRC" ] && . "$_IMMUT_SRC" && xbox_immutable_bootstrap "$0" "$@"
unset _IMMUT_SRC

# ---- arguments / options ------------------------------------------------------
DRY_RUN=0; CAND_SRC_ARG=""; TAG=""; PROBE="${PROBE:-}"
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --presentmode) GROVE_PRESENTMODE=1 ;;
        --presentmode=*) GROVE_PRESENTMODE="${1#--presentmode=}" ;;
        --no-purge) PURGE_MODE=none ;;
        --purge-first-only) PURGE_MODE=first ;;
        --probe)   PROBE="${2:?--probe attend frames-hist}"; shift ;;
        --probe=*) PROBE="${1#--probe=}" ;;
        -h|--help) awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"; exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *) if [ -z "$CAND_SRC_ARG" ]; then CAND_SRC_ARG="$1"
           elif [ -z "$TAG" ]; then TAG="$1"
           else echo "arguments en trop: $1" >&2; exit 2; fi ;;
    esac
    shift
done
case "${PROBE:-}" in
    ''|frames-hist) ;;
    *) echo "PROBE invalide: '$PROBE' ('' ou frames-hist attendu)" >&2; exit 2 ;;
esac
FRAMES_HIST_PROBE=0; [ "${PROBE:-}" = frames-hist ] && FRAMES_HIST_PROBE=1

BASE="${BASE:-https://192.168.100.6:11443}"
PFN="${PFN:-local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe}"
AUMID="${AUMID:-local.privategrove.unif_6w2t429x7kbpe!App}"
LOCK=/root/Dev/ps3/console.lock
LOCK_EVENTS=/root/Dev/ps3/console-events.log
SHARE=//192.168.100.100/xbox-dev
SHARE_DIR=gta-unif
# --- préflight Grove.exe (gta-unif uniquement, docs/perf/GROVE-EXE-PREFLIGHT.md) ---
_GROVE_PREFLIGHT_SRC=""
for _cand in "${XBOX_IMMUT_ORIGIN_DIR:-$(dirname "$0")}/xbox-grove-preflight.sh" "/root/Dev/ps3/moteur/ps3base2/scripts/xbox-grove-preflight.sh" "/root/Dev/ps3/xbox-proof/scripts/xbox-grove-preflight.sh"; do
    if [ -r "$_cand" ]; then _GROVE_PREFLIGHT_SRC="$_cand"; break; fi
done
if [ -n "$_GROVE_PREFLIGHT_SRC" ] && command -v xbox_immutable_copy_sourced >/dev/null 2>&1; then
    _GROVE_PREFLIGHT_SRC=$(xbox_immutable_copy_sourced "$_GROVE_PREFLIGHT_SRC")
fi
[ -n "$_GROVE_PREFLIGHT_SRC" ] || { echo "REFUS: préflight Grove.exe xbox-grove-preflight.sh introuvable" >&2; exit 2; }
# shellcheck source=/dev/null
. "$_GROVE_PREFLIGHT_SRC"
# --- garde de tour console (alternance lego/gta/forge, docs/perf/CONSOLE-TURN-GUARD.md) ---
_TURN_GUARD=""
for _cand in "${XBOX_IMMUT_ORIGIN_DIR:-$(dirname "$0")}/xbox-turn-guard.sh" "/root/Dev/ps3/xbox-proof/scripts/xbox-turn-guard.sh"; do
    if [ -r "$_cand" ]; then _TURN_GUARD="$_cand"; break; fi
done
if [ -n "$_TURN_GUARD" ]; then
    _TG_ORIG="$_TURN_GUARD"
    _TURN_GUARD=$(xbox_immutable_copy_sourced "$_TG_ORIG")
    XBOX_IMMUT_GUARD_SRC="$_TG_ORIG"
    XBOX_IMMUT_GUARD_MD5=$(md5sum -- "$_TG_ORIG" 2>/dev/null | cut -d' ' -f1 || true)
    unset _TG_ORIG
fi
[ -n "$_TURN_GUARD" ] || { echo "REFUS tour: garde xbox-turn-guard.sh introuvable" >&2; exit 2; }
# shellcheck source=/dev/null
. "$_TURN_GUARD"
OUT="${OUT:-/root/Dev/ps3/xbox-proof/two-boot-session${TAG:+-$TAG}}"
AGENT="two-boot${TAG:+:$TAG}"
WALK_SCHED="${WALK_SCHED:-ly-@0.20:62}"
NAV_SECONDS="${NAV_SECONDS:-120}"        # ≤120 s exigé (budget ci-dessous)
BUDGET="${BUDGET:-960}"                  # ≤16 min exigé (2 boots + restauration)
DEADLINE=0
# purge du cache (boot1 pur ou pas ; entre boot1/boot2 JAMAIS de purge) :
#   all  = purge prouvée avant boot1 (défaut, modèle froid→chaud)
#   none = AUCUNE purge (--no-purge / NO_PURGE=1) : cache existant conservé,
#          journal « PURGE SAUTEE (--no-purge) » + inventaire avant chaque
#          boot ; indispensable aux leviers qui lisent des mots persistés
#          (precreate-web : missed≈105 sinon, PRECREATE-WALK-SESSION §3).
#   first = purge avant boot1 seul (même comportement que le défaut ici :
#          entre boot1/boot2 il n'y a déjà jamais de purge) — alias explicite.
# Le verdict REFUSE toute comparaison froid vs chaud d'états de purge
# différents : purge_mode écrit par boot, relu par le verdict (manifest).
PURGE_MODE="${PURGE_MODE:-all}"
[ "${NO_PURGE:-0}" = 1 ] && PURGE_MODE=none
case "$PURGE_MODE" in
    all|none|first) ;;
    *) echo "PURGE_MODE invalide: '$PURGE_MODE' (all, none ou first attendu ; --no-purge / --purge-first-only)" >&2; exit 2 ;;
esac
[ "$PURGE_MODE" = none ] && PURGE_FIRST_LABEL="" || PURGE_FIRST_LABEL=boot1

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
EXPECT_A_ID="${EXPECT_A_ID:-unversioned}"

CAND_DLL_DEFAULT="/root/Dev/ps3/artifacts/xbox/pipecache-disk-2350.dll"
CAND_SRC="${CAND_SRC_ARG:-${CAND_DLL:-$CAND_DLL_DEFAULT}}"
CAND_MD5="${CAND_MD5-}"; CAND_SIZE="${CAND_SIZE-}"
EXPECT_ID="${EXPECT_ID:-}"   # vide = tout sauf unversioned (c36ba73b)

# ---- découverte des outils (chemins durables, jamais /tmp) --------------------
SCRIPT_DIR="$(cd "$(dirname "$0")" 2>/dev/null && pwd || pwd)"
find_tool() { # $1=nom -> chemin ou vide
    local name="$1" d
    for d in ${MECHANISM_PY:+$(dirname "$MECHANISM_PY")} \
             "$SCRIPT_DIR" /root/Dev/ps3/xbox-proof/scripts \
             /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-final/tools \
             /root/Dev/ps3/artifacts/perf-draws-tools; do
        [ -n "$d" ] && [ -f "$d/$name" ] && { printf '%s' "$d/$name"; return 0; }
    done
    return 1
}
MECHANISM_PY="${MECHANISM_PY:-$(find_tool xbox-mechanism.py || true)}"

# ---- pré-contrôles : AUCUN contact console/SMB (exit 2 si refus) --------------
preflight_fail() { echo "REFUS: $*" >&2; exit 2; }
[ -r "$A_DLL" ] || preflight_fail "référence c36ba73b absente/illisible: $A_DLL"
a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
[ "$a_md5" = "$A_MD5" ] || preflight_fail "référence $A_DLL md5=$a_md5 != $A_MD5"
a_size=$(stat -c %s "$A_DLL")
[ "$a_size" = "$A_SIZE" ] || preflight_fail "référence $A_DLL taille=$a_size != $A_SIZE"

case "$NAV_SECONDS" in ''|*[!0-9]*) preflight_fail "NAV_SECONDS malformé: $NAV_SECONDS" ;; esac
[ "$NAV_SECONDS" -le 120 ] || preflight_fail "NAV_SECONDS=$NAV_SECONDS > 120 (nav ≤120 s exigée)"
[ "$NAV_SECONDS" -ge 30 ] || preflight_fail "NAV_SECONDS=$NAV_SECONDS trop petit pour atteindre le monde"
case "$BUDGET" in ''|*[!0-9]*) preflight_fail "BUDGET malformé: $BUDGET" ;; esac
[ "$BUDGET" -le 960 ] || preflight_fail "BUDGET=$BUDGET > 960 (≤16 min exigé)"
[ "$BUDGET" -ge 480 ] || preflight_fail "BUDGET=$BUDGET trop petit pour 2 boots nav+marche 60 s + restauration"
# 2×(nav + marche 60 s) + purge/déploiement/restauration (réserve 240 s)
[ $(( 2 * (NAV_SECONDS + 62) + 240 )) -le "$BUDGET" ] \
    || preflight_fail "2×(nav ${NAV_SECONDS}s + marche 62s) + réserve 240s > BUDGET=$BUDGET (augmenter BUDGET ≤960 ou réduire NAV_SECONDS)"

CAND_KIND=local; cand_md5_now=""; cand_size_now=""
case "$CAND_SRC" in
    http://*|https://*)
        CAND_KIND=url
        [ -n "$CAND_MD5" ] || preflight_fail "lien signé candidate sans md5 attendu (\$CAND_MD5 vide)"
        ;;
    smb:*)
        CAND_KIND=smb
        [ -n "$CAND_MD5" ] || preflight_fail "source NAS smb: sans md5 attendu (\$CAND_MD5 vide, ex. smb:_candidates/gta/<id>.dll)"
        ;;
    '')
        preflight_fail "source candidate manquante (smb:_candidates/gta/<id>.dll, lien signé ou fichier local)" ;;
    *)
        [ -r "$CAND_SRC" ] || preflight_fail "DLL candidate illisible: $CAND_SRC"
        cand_md5_now=$(md5sum "$CAND_SRC" | cut -d' ' -f1); cand_size_now=$(stat -c %s "$CAND_SRC")
        if [ -n "$CAND_MD5" ]; then
            [ "$cand_md5_now" = "$CAND_MD5" ] || preflight_fail "DLL candidate $CAND_SRC md5=$cand_md5_now != attendu $CAND_MD5"
        else
            CAND_MD5="$cand_md5_now"
            echo "AVERTISSEMENT: CAND_MD5 non fourni, md5 figé depuis le fichier local = $CAND_MD5" >&2
        fi
        [ -z "$CAND_SIZE" ] || [ "$cand_size_now" = "$CAND_SIZE" ] || preflight_fail "DLL candidate taille=$cand_size_now != attendue $CAND_SIZE"
        ;;
esac
case "$CAND_MD5" in *[!0-9a-f]*|'') preflight_fail "CAND_MD5 malformé: $CAND_MD5" ;; esac
[ "${#CAND_MD5}" -eq 32 ] || preflight_fail "CAND_MD5 doit faire 32 hex: $CAND_MD5"
[ "$CAND_MD5" != "$A_MD5" ] || preflight_fail "candidate et c36ba73b ont le même md5 ($CAND_MD5) — deux boots d'une même DLL exigés, pas la référence"

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"
command -v strings >/dev/null || preflight_fail "strings absent du PATH (contrôle binaire pipecache:)"

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r /root/.config/xbox-smb-rw.auth ] || [ -r /root/.xbox-smb ] \
        || preflight_fail "auth SMB absente: ni \$SMB_AUTH ni /root/.config/xbox-smb-rw.auth ni /root/.xbox-smb"
fi

# ---- refus si la DLL n'expose pas de compteur de mécanisme ---------------------
# Fichier local : chaînes `pipecache: loaded=` ET `sessionframes` exigées
# (ASCII ou UTF-16LE) — sinon exit 2 AVANT tout contact : sans compteur
# de survie du cache, boot2 serait injugeable. Sources lien/smb : non
# vérifiables localement — la preuve est exigée dans les logs de session
# (boot1 doit journaliser le compteur, boot2 loaded>0), sinon code 4.
dll_has_string() { # $1=fichier local $2=chaîne -> 0 si présente (ASCII ou UTF-16LE)
    local f="$1" needle="$2" tmp hits=0
    tmp=$(mktemp "${TMPDIR:-/tmp}/xbox-two-boot-strings.XXXXXX") || return 1
    if { strings -a "$f" > "$tmp" 2>/dev/null || true; } \
       && grep -aqF -- "$needle" "$tmp"; then
        hits=1
    else
        strings -a -e l "$f" > "$tmp" 2>/dev/null || true
        grep -aqF -- "$needle" "$tmp" && hits=1
    fi
    rm -f "$tmp"
    [ "$hits" = 1 ]
}
PIPE_WARN_STR=""
if [ "$CAND_KIND" = local ]; then
    dll_has_string "$CAND_SRC" 'pipecache: loaded=' \
        || preflight_fail "DLL $CAND_SRC sans compteur de mécanisme 'pipecache: loaded=' — survie du cache injugeable, session refusée"
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        _has_sent=0; _has_var=0
        dll_has_string "$CAND_SRC" "sessionframes" && _has_sent=1
        { dll_has_string "$CAND_SRC" "GOWA_FRAMES_HIST" || dll_has_string "$CAND_SRC" "env.txt"; } && _has_var=1
        { [ "$_has_sent" = 1 ] || [ "$_has_var" = 1 ]; } \
            || preflight_fail "DLL $CAND_SRC sans mécanisme sonde frames-hist — ni sentinelle sessionframes ni GOWA_FRAMES_HIST/env.txt (armement impossible), session refusée"
        [ "$_has_sent" = 1 ] && [ "$_has_var" = 0 ] \
            && PIPE_WARN_STR="probe: armement par sentinelle seule (env.txt ignoré par ce build, GOWA_FRAMES_HIST inactive) ; preuve exigée : 'sessionframes armed'"
    fi
else
    PIPE_WARN_STR="source candidate $CAND_KIND : compteurs non vérifiables localement — preuve exigée aux logs : boot1 journalise 'pipecache: loaded=' et boot2 'pipecache: loaded=N' N>0 (sinon INVALIDE code 4)"
fi

if [ "$DRY_RUN" = 1 ]; then
    turn_guard_check gta --dry-run || true
    echo "  Grove.exe: préflight md5 relu en flux AVANT/APRES les manches (8014db23…/295424 o) ; écart ⇒ GROVE-DIRTY.txt + exit 3 ; presentmode=$( [ "${GROVE_PRESENTMODE:-0}" = 1 ] && echo OUI-gta-unif-seul || echo non)"
    echo "DRY-RUN deux-boots pipecache — aucun contact console/SMB, aucun verrou pris"
    if [ "$CAND_KIND" = url ]; then
        echo "  candidate : lien signé $CAND_SRC (pipe curl|smbclient) md5=$CAND_MD5 size=${CAND_SIZE:-?}"
    elif [ "$CAND_KIND" = smb ]; then
        echo "  candidate : $CAND_SRC (copie NAS->jeu puis md5 flux) md5=$CAND_MD5 size=${CAND_SIZE:-?}"
    else
        echo "  candidate : $CAND_SRC md5=$CAND_MD5 size=${CAND_SIZE:-$cand_size_now}"
    fi
    echo "  référence : $A_DLL md5=$A_MD5 size=$A_SIZE (= c36ba73b, restaurée et prouvée en fin de session)"
    case "$PURGE_MODE" in
        all)    echo "  séquence : PURGE prouvée (avant boot1 seul) -> déploiement unique md5 flux" ;;
        none)   echo "  séquence : PURGE SAUTEE (--no-purge) avant boot1 (cache conserve, inventaire avant chaque boot) -> déploiement unique md5 flux" ;;
        first)  echo "  séquence : PURGE prouvée (avant boot1 seul, --purge-first-only) -> déploiement unique md5 flux" ;;
    esac
    echo "             -> boot1 froid MESURÉ (nav≤${NAV_SECONDS}s, marche '$WALK_SCHED' 60 s)"
    echo "             -> arrêt app SANS purge ni redéploiement"
    echo "             -> boot2 chaud MESURÉ (même nav/marche) -> restauration c36ba73b prouvée"
    echo "  budget : ${BUDGET}s (≤960 = 16 min) ; capteurs par boot : ps3base.log, frames.bin, frametimeline.csv"
    echo "  preuve exigée : 'pipecache: loaded=N' N>0 dans boot2/boot1-ps3base.log (sinon INVALIDE code 4)"
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        echo "  SONDE frames-hist (--probe frames-hist) : sentinelle LocalState\\sessionframes (vide) +"
        echo "      env.txt GOWA_FRAMES_HIST=1 déposés et relus AVANT chaque boot ;"
        echo "      preuve exigée par boot dans LocalState\\session\\ps3base.log : 'sessionframes armed' (sinon INVALIDE code 4)"
    fi
    echo "  sortie : $OUT/{boot1,boot2}/ manifest.md session.log"
    echo "  xbox-mechanism.py --compare cold warm : $MECHANISM_PY (appel automatique si présent, sinon journalisé absent)"
    echo "  garde-fous : flock -n fd9 + garde de tour + append-only, Grove étranger refusé, md5 relu en flux, trap EXIT"
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR sortie=$OUT/"
    exit 0
fi

# ---- état de session / journaux ------------------------------------------------
mkdir -p "$OUT/boot1" "$OUT/boot2" || exit 1
JAR="$OUT/jar"; HDR="$OUT/hdr"; LOG="$OUT/session.log"
: > "$LOG"
{ printf 'candidate_src=%s\ncandidate_kind=%s\ncandidate_md5=%s\ncandidate_size=%s\n' \
    "$CAND_SRC" "$CAND_KIND" "$CAND_MD5" "${CAND_SIZE:-$cand_size_now}" > "$OUT/session-meta.txt"; }

say() { printf '%s  %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }

LOCKED=0; APP_PID=""; TOK=""; RESULT="unknown"; LAUNCHED=0
SHARE_TOUCHED=0; GROVE_DIRTY=""
RESTORED=0; CLEANUP_DONE=0; BOOT_LABEL=""
SMB_AUTH="${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}"
[ -r "$SMB_AUTH" ] || SMB_AUTH=/root/.xbox-smb
die() { say "ABORT: $*"; exit 1; }

# ---- outillage portail (repris de xbox-live-ab-session.sh) ----------------------
csrf() {
    curl -sS -k --connect-timeout 10 --max-time 25 -c "$JAR" -D "$HDR" \
         "$BASE/api/app/packagemanager/packages" -o /dev/null || return 1
    TOK=$(sed -n 's/^[Ss]et-[Cc]ookie:[[:space:]]*CSRF-Token=\([^;]*\).*/\1/p' "$HDR" | tr -d '\r' | head -n1)
    [ -n "${TOK:-}" ]
}
grove_rows() { # pid<TAB>PFN<TAB>état de chaque Grove.exe ; code 3 si illisible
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
get_file() { # $1=nom distant $2=destination [timeout] [chemin portail, défaut \LocalState]
    curl -sS -k --connect-timeout 10 --max-time "${3:-60}" -b "$JAR" -G \
        "$BASE/api/filesystem/apps/file" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode "path=${4:-\LocalState}" \
        --data-urlencode "filename=$1" -o "$2" 2>/dev/null || true
}
get_session_file() { # $1=nom $2=dest : artefacts sonde sous LocalState\session
    get_file "$1" "$2" "${3:-180}" '\LocalState\session'
}
del_file() { # supprime un fichier de LocalState (sentinelles/sondes)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $1 http %{http_code}\n" || true
}
del_session_file() { # supprime un fichier sous LocalState\session
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState\session' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete session/$1 http %{http_code}\n" || true
}
del_file_sc() { # $1=nom sous LocalState\shader_cache
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState\shader_cache' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete shader_cache/$1 http %{http_code}\n" || true
}
get_file_sc() { # $1=nom sous LocalState\shader_cache $2=dest [timeout]
    curl -sS -k --connect-timeout 10 --max-time "${3:-60}" -b "$JAR" -G \
        "$BASE/api/filesystem/apps/file" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState\shader_cache' \
        --data-urlencode "filename=$1" -o "$2" 2>/dev/null || true
}
del_file_pc() { # $1=nom sous LocalState\pipecache (cache pipelines disque)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState\pipecache' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete pipecache/$1 http %{http_code}\n" || true
}
get_file_pc() { # $1=nom sous LocalState\pipecache $2=dest [timeout]
    curl -sS -k --connect-timeout 10 --max-time "${3:-60}" -b "$JAR" -G \
        "$BASE/api/filesystem/apps/file" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState\pipecache' \
        --data-urlencode "filename=$1" -o "$2" 2>/dev/null || true
}
list_dir() { # $1=chemin portail (\LocalState[...]) : "nom<TAB>taille" (vide si illisible)
    curl -sS -k --connect-timeout 10 --max-time 30 -b "$JAR" -G \
        "$BASE/api/filesystem/apps/files" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode "path=$1" 2>/dev/null | python3 -c '
import json, sys
try: d = json.load(sys.stdin)
except Exception: raise SystemExit(0)
for i in d.get("Items") or []:
    print("%s\t%s" % (i.get("Name") or "", i.get("FileSize") or 0))
' 2>/dev/null || true
}
shoot() { # $1=dossier $2=nom (t0|t30|t60)
    local f="$1/$2.png" code
    for _ in 1 2 3; do
        code=$(curl -sS -k --connect-timeout 10 --max-time 40 -o "$f" -w '%{http_code}' "$BASE/ext/screenshot") || code=000
        if [ "$code" = 200 ] && [ -s "$f" ]; then say "capture $1/$2 http=200 $(stat -c %s "$f") bytes"; return 0; fi
        sleep 2
    done
    rm -f "$f"; say "capture $1/$2 FAILED http=$code"; return 1
}
max_counter() { grep -oE "$2" "$1" 2>/dev/null | grep -oE '[0-9]+$' | sort -n | tail -1; }
seed() { # $1=dossier hôte $2=fichier local $3=nom distant $4=contenu attendu (relit et prouve)
    local host="$1" f="$2" name="$3" expect="$4" code rb
    code=$(put_file "$f" "$name" '%5CLocalState'); say "put $name http=$code"
    [ "$code" = 200 ] || return 1
    sleep 1; get_file "$name" "$host/$name.readback"
    rb=$(cat "$host/$name.readback" 2>/dev/null | tr -d '\r\n')
    [ "$rb" = "$expect" ] || { say "relecture $name = '$rb' (attendu '$expect')"; return 1; }
    say "$name déposé et relu = '$expect'"; return 0
}

# ---- SMB : md5 relu en flux, déploiements par flux ------------------------------
share_size() {
    local sz
    sz=$(timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
            -c "ls ps3base_uwp.dll" 2>/dev/null \
        | awk '/ps3base_uwp\.dll/ { for (i=1;i<=NF;i++) if ($i ~ /^[0-9]+$/) { print $i; exit } }')
    case "${sz:-}" in ''|*[!0-9]*) return 1 ;; *) echo "$sz" ;; esac
}
share_md5() { # SHARE_MD5 (+SHARE_SIZE si ls ok) par flux tar, aucune copie locale
    local i got
    for i in 1 2 3; do
        got=$(timeout 240 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -Tc - ps3base_uwp.dll 2>/dev/null \
            | tar -xOf - 2>/dev/null | md5sum | cut -d' ' -f1)
        if [ -n "$got" ] && [ "${#got}" -eq 32 ]; then
            SHARE_MD5="$got"; SHARE_SIZE=$(share_size || true); return 0
        fi
        say "lecture du partage par flux $i échouée"; sleep 3
    done
    return 1
}
put_share_url() { # $1=lien signe (pipe curl, aucun fichier local)
    local i
    SHARE_TOUCHED=1; RESTORED=0
    for i in 1 2 3; do
        if curl -fsL "$1" | timeout 300 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then return 0; fi
        say "déploiement par lien signé tentative $i échouée"; sleep 3
    done
    return 1
}
put_share_smb() { # $1=smb:_candidates/gta/<id>.dll (copie NAS->jeu en flux)
    local src="$1" rel="${1#smb:}" i
    SHARE_TOUCHED=1; RESTORED=0
    for i in 1 2 3; do
        if smbclient -A "$SMB_AUTH" "$SHARE" -D / -c "get $rel /dev/stdout" 2>/dev/null \
           | smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then return 0; fi
        say "copie NAS->jeu tentative $i échouée"; sleep 3
    done
    return 1
}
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
restore_ref() { # c36ba73b restaurée et prouvée par md5 relu en flux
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
# --- intégrité console.lock (append-only, voir docs/perf/CONSOLE-LOCK-INTEGRITY.md) ---
LOCK_SNAP_SIZE=""; LOCK_SNAP_MD5=""; LOCK_LAST_LINE=""
lock_snapshot() { # taille+md5+dernière ligne courantes de $LOCK
    if [ -f "$LOCK" ]; then
        LOCK_SNAP_SIZE=$(stat -c %s "$LOCK" 2>/dev/null || echo 0)
        LOCK_SNAP_MD5=$(md5sum -- "$LOCK" 2>/dev/null | cut -d' ' -f1 || true)
        LOCK_LAST_LINE=$(tail -n 1 "$LOCK" 2>/dev/null || true)
    else
        LOCK_SNAP_SIZE=0; LOCK_SNAP_MD5=""; LOCK_LAST_LINE=""
    fi
}
lock_check_integrity() { # $1=phase : alerte durable si taille diminuée ou préfixe réécrit vs snapshot
    local phase="${1:-check}" cur_size pre_md5 bad=""
    cur_size=$(stat -c %s "$LOCK" 2>/dev/null || echo 0)
    if [ -n "${LOCK_SNAP_SIZE:-}" ] && [ "$cur_size" -lt "$LOCK_SNAP_SIZE" ] 2>/dev/null; then
        bad="taille diminuée ${LOCK_SNAP_SIZE}->${cur_size}"
    fi
    if [ -n "${LOCK_SNAP_MD5:-}" ] && [ -n "${LOCK_SNAP_SIZE:-}" ] && [ "$LOCK_SNAP_SIZE" -gt 0 ] 2>/dev/null; then
        pre_md5=$(head -c "$LOCK_SNAP_SIZE" "$LOCK" 2>/dev/null | md5sum | cut -d' ' -f1 || true)
        if [ "$pre_md5" != "$LOCK_SNAP_MD5" ]; then
            bad="${bad:+$bad; }préfixe réécrit (md5 connu=${LOCK_SNAP_MD5}, préfixe=${pre_md5})"
        fi
    fi
    if [ -n "$bad" ]; then
        printf '[%s] ALERTE-INTEGRITE %s pid=%s: %s | dernière ligne connue: %s\n' \
            "$(date -Is)" "$phase" "$$" "$bad" "${LOCK_LAST_LINE:-<aucune>}" \
            >> "$LOCK_EVENTS" 2>/dev/null || true
    fi
    return 0
}
lock_mirror() { # $1=phase : copie durable des 5 dernières lignes connues du journal
    { printf '[%s] %s pid=%s garde append-only — 5 dernières lignes de console.lock:\n' \
        "$(date -Is)" "${1:-check}" "$$";
      tail -n 5 "$LOCK" 2>/dev/null | sed 's/^/  lock| /';
    } >> "$LOCK_EVENTS" 2>/dev/null || true
    return 0
}
release_lock() {
    if [ "$LOCKED" = 1 ]; then
        lock_check_integrity release
        printf 'free %s (gta %s pid=%s)\n' "$(date -Iseconds)" "${AGENT:-gta-session}" "$$" >&9 2>/dev/null || true
        lock_mirror release
        flock -u 9 2>/dev/null || true; exec 9>&- 2>/dev/null || true
        LOCKED=0; say "lock released result=$RESULT"
    fi
}
cleanup() { # trap EXIT : arrêt app, restauration si touché/non prouvée, verrou rendu
    [ "$CLEANUP_DONE" = 1 ] && return 0
    CLEANUP_DONE=1
    trap - EXIT INT TERM HUP
    if [ -n "${APP_PID:-}" ] && [ -n "${TOK:-}" ]; then
        say "cleanup: arrêt du Grove $APP_PID"
        stop_ours "$APP_PID" || say "cleanup: arrêt non confirmé"
        APP_PID=""
    fi
    if [ -n "${TOK:-}" ]; then
        del_file sessionframes >/dev/null 2>&1 || true
        del_file env.txt >/dev/null 2>&1 || true
        say "cleanup: sentinelle sessionframes/env.txt supprimées (best-effort)"
    fi
    if [ "$SHARE_TOUCHED" = 1 ] && [ "$RESTORED" != 1 ]; then
        say "cleanup: restauration c36ba73b (lancée=$LAUNCHED)"
        restore_ref || alarm "c36ba73b NON restaurée sur $SHARE/$SHARE_DIR — intervention manuelle requise"
    else
        RESTORED=1
    fi
    rm -f "$OUT"/*.readback "$OUT"/share-current.dll "$OUT"/readback.dll \
          "$OUT"/restore-readback.dll "$OUT"/prev-ps3base_uwp.dll \
          "$OUT"/boot1/*.readback "$OUT"/boot2/*.readback 2>/dev/null || true
    say "temporaires purgés (aucun dépôt intermédiaire, aucun fichier >50 Mo hors artefacts)"
    # trap EXIT : re-contrôle Grove.exe en flux (même exigence que la
    # restauration DLL) — en presentmode avec coquille touchée, restauration
    # prouvée d'abord ; écart ⇒ marqueur gta-unif/GROVE-DIRTY.txt + code 3.
    _grove_rc=0; grove_final_check "trap-exit" || _grove_rc=$?
    if [ "$_grove_rc" != 0 ]; then
        GROVE_DIRTY="$_grove_rc"
        RESTORED=0
    fi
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
build_id_of() { grep -a -oE 'build:[[:space:]]*id[[:space:]]+[^[:space:]]+' "$1" 2>/dev/null | head -n1 | awk '{print $NF}'; }
check_build_id() { # $1=attendu $2=vu (vide attendu = tout sauf unversioned)
    local exp="$1" vu="$2"
    [ -n "$vu" ] || return 1
    if [ -n "$exp" ]; then [ "$vu" = "$exp" ]; return $?; fi
    [ "$vu" != "$EXPECT_A_ID" ]
}
pipecache_max() { # $1=log $2=champ(loaded|created|missed|hits) -> max ou vide
    grep -a -oE "pipecache: [^ ]* ?$2=[0-9]+" "$1" 2>/dev/null | grep -oE '[0-9]+$' | sort -n | tail -1
}
pipecache_loaded() { # $1=log -> dernier loaded entier ou vide si ligne absente
    grep -a 'pipecache: loaded=' "$1" 2>/dev/null | grep -aoE 'loaded=[0-9]+' | tail -1 | cut -d= -f2
}
t_inj_of() {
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

# ---- purge cache (AVANT boot1 uniquement, JAMAIS entre boot1/boot2) ------------
# Suppression des noms connus (pipeplan/mots + clés pipecache énumérées)
# puis PREUVE par relecture vide. Le cache pipelines disque vit dans
# LocalState\pipecache\key-<hash>.bin (VARIANT-PIPECACHE-DISK) : sans
# purge prouvée, boot1 serait déjà chaud et la comparaison fausse.
# Inventaire des fichiers de cache PRESENTS (purge sautee) : taille lue sur
# le partage (listage portail), date de session, md5 si petit (flux, sans
# copie locale durable ; md5 seulement si <= 1 Mo). Écrit dans
# $1/cache-inventory.txt et journalise (say). Le listage portail ne donne
# pas de date de fichier : la date = horloge de session.
cache_inventory() { # $1=dossier boot (preuve écrite dans cache-inventory.txt)
    local rdir="$1" inv="$1/cache-inventory.txt" nm sz md5out
    : > "$inv"
    say "inventaire cache avant boot $BOOT_LABEL ($(date -Iseconds)) :"
    for nm in wgpu-pipeplan.bin wgpu-pipeplan.tmp wgpu-words.bin; do
        sz=$(list_dir '\LocalState\shader_cache' 2>/dev/null | awk -F'\t' -v n="$nm" '$1==n {print $2; exit}')
        case "${sz:-}" in
            ''|*[!0-9]*)
                printf 'shader_cache/%s ABSENT\n' "$nm" | tee -a "$inv" >> "$LOG"; continue ;;
        esac
        md5out=""
        if [ "$sz" -le 1048576 ] 2>/dev/null; then
            get_file_sc "$nm" "$rdir/cache-probe" 30 2>/dev/null || true
            if [ -s "$rdir/cache-probe" ]; then md5out=$(md5sum "$rdir/cache-probe" 2>/dev/null | cut -d' ' -f1); fi
            rm -f "$rdir/cache-probe" 2>/dev/null || true
        fi
        printf 'shader_cache/%s taille=%s date_session=%s md5=%s\n' "$nm" "$sz" "$(date -Iseconds)" "${md5out:-non-calculé (>1Mo ou illisible)}" \
            | tee -a "$inv" >> "$LOG"
    done
    local _n=0 _tot=0 _nm _sz
    list_dir '\LocalState\pipecache' > "$rdir/cache-pipecache-list.txt" 2>/dev/null || true
    while IFS=$'\t' read -r _nm _sz; do
        case "${_nm:-}" in
            key-*.bin|key-*.bin.tmp)
                case "${_sz:-}" in ''|*[!0-9]*) _sz=0 ;; esac
                _n=$((_n+1)); _tot=$((_tot + _sz))
                printf 'pipecache/%s taille=%s\n' "$_nm" "$_sz" >> "$inv" ;;
        esac
    done < "$rdir/cache-pipecache-list.txt"
    printf 'pipecache: %s cle(s) presente(s), cumul=%s o\n' "$_n" "$_tot" >> "$inv"
    cat "$inv" | tee -a "$LOG" >/dev/null || true
}
purge_cache() { # $1=dossier boot1 (preuve dans purge.log)
    local rdir="$1" name probe ok=1 n_pc=0
    : > "$rdir/purge.log"
    for name in wgpu-pipeplan.bin wgpu-pipeplan.tmp wgpu-words.bin; do
        del_file_sc "$name" >>"$rdir/purge.log" 2>&1 || true
        del_file "$name" >>"$rdir/purge.log" 2>&1 || true
    done
    # clés pipecache disque : énumérées par listage du dossier, chacune
    # supprimée ; preuve = listage vide après suppression.
    list_dir '\LocalState\pipecache' > "$rdir/pipecache-list-before.txt" 2>/dev/null || true
    while IFS=$'\t' read -r _nm _sz; do
        [ -n "${_nm:-}" ] || continue
        case "$_nm" in key-*.bin|key-*.bin.tmp) n_pc=$((n_pc+1)); del_file_pc "$_nm" >>"$rdir/purge.log" 2>&1 || true ;; esac
    done < "$rdir/pipecache-list-before.txt"
    say "purge pipecache : $n_pc clé(s) listée(s) avant boot1 (voir purge.log)"
    list_dir '\LocalState\pipecache' > "$rdir/pipecache-list-after.txt" 2>/dev/null || true
    if grep -qE '^key-' "$rdir/pipecache-list-after.txt" 2>/dev/null; then
        alarm "purge pipecache INCOMPLETE : clés encore listées après suppression (voir $rdir/pipecache-list-after.txt)"
        ok=0
    fi
    for probe in wgpu-pipeplan.bin wgpu-words.bin; do
        rm -f "$rdir/probe-$probe"
        get_file_sc "$probe" "$rdir/probe-$probe" 30 || true
        if [ -s "$rdir/probe-$probe" ]; then
            alarm "purge $probe INCOMPLETE boot $BOOT_LABEL, reste $(stat -c %s "$rdir/probe-$probe") o — cache résiduel"
            ok=0
        fi
        rm -f "$rdir/probe-$probe"
    done
    [ "$ok" = 1 ] || die "purge du cache non prouvée boot $BOOT_LABEL — boot1 ne serait pas froid"
    say "purge shader_cache/pipeplan/pipecache prouvée avant boot $BOOT_LABEL (voir $rdir/purge.log)"
}

# ---- extraction compteurs (fenêtre marche + pipecache) -------------------------
extract_boot() { # $1=dossier du boot -> boot-extract.txt
    local rdir="$1" log="$1/ps3base.log" out="$1/boot-extract.txt"
    python3 - "$log" "$out" <<'PY'
import re, sys
log, out = sys.argv[1], sys.argv[2]
lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
inj = [t for t in (t_of(l) for l in lines if "vpad file: ly-" in l) if t is not None]
start = inj[-1] + 5.20 if inj else None
end = inj[-1] + 62.20 if inj else None
def inwin(l):
    t = t_of(l)
    return t is not None and start is not None and start <= t <= end
def cnt(pat, win=False):
    rx = re.compile(pat, re.I)
    return sum(1 for l in lines if rx.search(l) and (not win or inwin(l)))
created = []
for l in lines:
    m = re.search(r"pipelines\s+\d+\s*\(created\s+(\d+)\)", l, re.I)
    if m: created.append((t_of(l), int(m.group(1))))
flips = []
for l in lines:
    m = re.search(r"\brsx:\s*flip\s+(\d+)\b", l, re.I)
    t = t_of(l)
    if m and t is not None: flips.append((t, int(m.group(1))))
intervals = []
for (t0, c0), (t1, c1) in zip(flips, flips[1:]):
    if start is None or not (start <= t1 <= end): continue
    d = c1 - c0
    if d <= 0: continue
    intervals.append((t1 - t0) / d * 1000.0)
worst = []
for l in lines:
    t = t_of(l)
    if t is None or start is None or not (start <= t <= end): continue
    m = re.search(r"\bworst\s+([0-9]+(?:\.[0-9]+)?)\s*ms\b", l, re.I)
    if m: worst.append(float(m.group(1)))
    m = re.search(r"present gap\s+([0-9]+(?:\.[0-9]+)?)\s*ms", l, re.I)
    if m: worst.append(float(m.group(1)))
def pcs(pat):
    return [int(x) for x in re.findall(pat, "\n".join(lines))]
txt = "\n".join(lines)
with open(out, "w") as f:
    f.write(f"t_inj={inj[-1] if inj else '?'}\n")
    f.write(f"shader_dumped_walk={cnt(r'shader dumped', True)}\n")
    f.write(f"slowcreate_shader_walk={cnt(r'SLOWCREATE shader', True)}\n")
    f.write(f"slowcreate_pipeline_walk={cnt(r'SLOWCREATE pipeline', True)}\n")
    f.write(f"slowcreate_all={cnt(r'SLOWCREATE')}\n")
    f.write("pipeplan_keys_loaded=" + ",".join(re.findall(r"pipeplan:\s*(\d+)\s+keys loaded", txt)) + "\n")
    f.write("pipeplan_keys_written=" + ",".join(re.findall(r"pipeplan:\s*(\d+)\s+keys written", txt)) + "\n")
    f.write("pipecache_loaded_values=" + ",".join(str(x) for x in pcs(r"pipecache:\s*[^ ]*\s*loaded=(\d+)")) + "\n")
    f.write("pipecache_created_values=" + ",".join(str(x) for x in pcs(r"pipecache:\s*[^ ]*\s*created=(\d+)")) + "\n")
    f.write("pipecache_missed_values=" + ",".join(str(x) for x in pcs(r"pipecache:\s*[^ ]*\s*missed=(\d+)")) + "\n")
    f.write("pipecache_hits_values=" + ",".join(str(x) for x in pcs(r"pipecache:\s*[^ ]*\s*hits=(\d+)")) + "\n")
    f.write("pipecache_keys_on_disk=" + ",".join(re.findall(r"pipecache:\s*(\d+)\s+keys on disk", txt)) + "\n")
    f.write(f"pipecache_loaded_last={(pcs(r'pipecache:\s*[^ ]*\s*loaded=(\d+)')[-1] if pcs(r'pipecache:\s*[^ ]*\s*loaded=(\d+)') else '')}\n")
    f.write(f"pipecache_loaded_max={(max(pcs(r'pipecache:\s*[^ ]*\s*loaded=(\d+)')) if pcs(r'pipecache:\s*[^ ]*\s*loaded=(\d+)') else '')}\n")
    f.write(f"pipecache_created_max={(max(pcs(r'pipecache:\s*[^ ]*\s*created=(\d+)')) if pcs(r'pipecache:\s*[^ ]*\s*created=(\d+)') else '')}\n")
    f.write(f"device_lost={cnt(r'DEVICE LOST|device lost')}\n")
    f.write(f"hist_lt33_4={sum(1 for v in intervals if v < 33.4)} hist_33_4_50={sum(1 for v in intervals if 33.4 <= v < 50.0)} hist_ge50={sum(1 for v in intervals if v >= 50.0)} hist_total={len(intervals)}\n")
    f.write(f"max_frame_ms={(max(worst) if worst else (max(intervals) if intervals else 0)):.1f}\n")
PY
    say "extraction boot $BOOT_LABEL/$(basename "$rdir") -> $out"
    cat "$out" | tee -a "$LOG"
}

# ---- un boot (chaud ou froid, même protocole de mesure) ------------------------
# $1=dossier $2=reserve_apres_nav_s ; label global BOOT_LABEL (boot1|boot2)
run_boot() {
    local ldir="$1" reserve="$2"
    local nav_deadline step=0 S code i
    local D="" F="" seen_id="" WORLD=no rows="" pid="" launch=""
    local t_start t_end
    t_start=$(date +%s)
    say "=== boot $BOOT_LABEL (nav jusqu'à $(date -d "@$(( DEADLINE - reserve ))" +%H:%M:%S), réserve ${reserve}s) ==="
    printf '%s boot_start=%s\n' "$BOOT_LABEL" "$(date -Iseconds)" >> "$OUT/boots-times.txt"
    mkdir -p "$ldir" || die "dossier de boot illisible: $ldir"

    # sentinelles/sondes résiduelles retirées (hors cache pipelines : ne
    # touche ni shader_cache ni pipecache ni pipeplan) pour que les
    # fichiers relus viennent de CE boot.
    for f in chunk150 ledger frameprof.csv critpath.bin frametimeline.csv frames.bin; do
        del_file "$f" >/dev/null 2>&1 || true
    done
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        del_file env.txt >/dev/null 2>&1 || true
        for _stale in frametimeline.csv frames.bin frametimeline-summary.txt ps3base.log; do
            del_session_file "$_stale" >/dev/null 2>&1 || true
        done
        printf 'GOWA_FRAMES_HIST=1\n' > "$ldir/env.txt"
        seed "$ldir" "$ldir/env.txt" env.txt 'GOWA_FRAMES_HIST=1' || die "env.txt (GOWA_FRAMES_HIST=1) $BOOT_LABEL non déposé"
        : > "$ldir/sessionframes"
        seed "$ldir" "$ldir/sessionframes" sessionframes '' || die "sentinelle sessionframes $BOOT_LABEL non déposée"
        if [ -n "$PIPE_WARN_STR" ]; then
            say "sonde $BOOT_LABEL : $PIPE_WARN_STR"
        fi
    fi

    printf '3' > "$ldir/fps_overlay"
    seed "$ldir" "$ldir/fps_overlay" fps_overlay '3' || die "fps_overlay $BOOT_LABEL non déposé"
    printf '%s\n' "$WALK_SCHED" > "$ldir/vpad.txt"
    seed "$ldir" "$ldir/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad.txt $BOOT_LABEL non déposé"

    rows=$(grove_rows) || die "liste des processus illisible avant boot $BOOT_LABEL"
    while IFS=$'\t' read -r pid pkg pstate; do
        [ -n "${pid:-}" ] || continue
        [ "$pkg" = "$PFN" ] || die "Grove d'un autre paquet avant boot $BOOT_LABEL ($pid, $pkg)"
    done <<< "$rows"
    local APPID
    APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
    launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$ldir/launch.out" -w '%{http_code}') || launch=000
    say "launch $BOOT_LABEL http=$launch (aumid=$AUMID)"
    [ "$launch" = 200 ] || die "lancement $BOOT_LABEL refusé"
    LAUNCHED=1
    for i in $(seq 1 30); do
        pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
    done
    [ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement $BOOT_LABEL"
    say "en cours $BOOT_LABEL pid=$APP_PID"

    # nav jusqu'au monde, bornée par NAV_SECONDS ET la deadline globale
    # moins la réserve du boot courant (boot2 + restauration après).
    nav_deadline=$(( $(date +%s) + NAV_SECONDS ))
    [ "$nav_deadline" -gt $(( DEADLINE - reserve )) ] && nav_deadline=$(( DEADLINE - reserve ))
    while [ "$(date +%s)" -lt "$nav_deadline" ]; do
        [ "$(budget_left)" -lt "$reserve" ] && die "budget global insuffisant pendant nav $BOOT_LABEL (reste $(budget_left)s < réserve ${reserve}s)"
        step=$(( step + 1 ))
        case $step in
            1) S='cross@1:0.6' ;;
            2) S='cross@1:0.8,cross@3:0.8' ;;
            3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
            4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
            *) S='cross@1:0.8' ;;
        esac
        printf '%s\n#n%d' "$S" "$step" > "$ldir/vpad.txt"
        code=$(put_file "$ldir/vpad.txt" vpad.txt '%5CLocalState')
        say "nav $BOOT_LABEL $step vpad http=$code schedule=$S"
        sleep 12; get_file ps3base.log "$ldir/nav.log"
        seen_id=$(build_id_of "$ldir/nav.log")
        if [ -n "$seen_id" ] && ! check_build_id "$EXPECT_ID" "$seen_id"; then
            die "build-id $BOOT_LABEL = '$seen_id' != attendu '${EXPECT_ID:-TOUT-SAUF-UNVERSIONED}' — mauvaise DLL déployée"
        fi
        D=$(max_counter "$ldir/nav.log" 'counters: draws [0-9]+')
        F=$(max_counter "$ldir/nav.log" 'rsx: flip [0-9]+')
        say "nav $BOOT_LABEL $step draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?}"
        if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
            WORLD="yes"; break
        fi
        [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav $BOOT_LABEL"; break; }
    done
    say "monde atteint $BOOT_LABEL: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
    [ "$WORLD" = "yes" ] || die "monde non atteint $BOOT_LABEL (draws<=1M ou flips<=2000, ou nav bornée par le budget)"
    check_build_id "$EXPECT_ID" "$seen_id" || die "build-id attendu jamais journalisé $BOOT_LABEL (vu: '${seen_id:-rien}')"

    # marche mesurée du boot (60 s, captures t0/t30/t60)
    printf '%s\n' "$WALK_SCHED" > "$ldir/vpad.txt"
    seed "$ldir" "$ldir/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad de marche $BOOT_LABEL non relu"
    sleep 1
    shoot "$ldir" t0 || say "WARNING capture t0 $BOOT_LABEL manquante"
    sleep 30; shoot "$ldir" t30 || say "WARNING capture t30 $BOOT_LABEL manquante"
    sleep 30; shoot "$ldir" t60 || say "WARNING capture t60 $BOOT_LABEL manquante"

    # arrêt avant récupération : log final complet, plus aucun Grove.
    pid=$(ours_pid)
    [ -n "$pid" ] && { stop_ours "$pid" || die "arrêt du Grove $BOOT_LABEL non confirmé"; }
    APP_PID=""
    rows=$(grove_rows) || die "liste des processus illisible après arrêt $BOOT_LABEL"
    [ -z "$rows" ] || die "Grove encore listé après arrêt $BOOT_LABEL: $rows"
    say "aucun Grove.exe restant après $BOOT_LABEL"
    LAUNCHED=0

    get_file ps3base.log "$ldir/ps3base.log" 180
    log_size=$(stat -c %s "$ldir/ps3base.log" 2>/dev/null || echo 0)
    say "ps3base.log $BOOT_LABEL $log_size octets"
    [ "$log_size" -gt 0 ] || die "ps3base.log absent/vide $BOOT_LABEL — boot sans preuve"
    local bid; bid=$(build_id_of "$ldir/ps3base.log")
    grep -a 'build:' "$ldir/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
    grep -a 'fps_overlay' "$ldir/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
    grep -a 'vpad file:' "$ldir/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG"
    grep -a 'pipecache:' "$ldir/ps3base.log" 2>/dev/null | head -20 | tee -a "$LOG" || true
    check_build_id "$EXPECT_ID" "$bid" || die "build-id final $BOOT_LABEL = '${bid:-rien}' != attendu '${EXPECT_ID:-TOUT-SAUF-UNVERSIONED}'"
    say "build-id $BOOT_LABEL: $bid ; t_inj(ly-) = $(t_inj_of "$ldir/ps3base.log" || echo '?')"
    printf '%s\n' "$bid" > "$ldir/build-id.txt"
    extract_boot "$ldir"

    # frameprof.csv / critpath.bin INTERDITS (DLL prod) sur les deux boots
    local probe present=0
    for probe in frameprof.csv critpath.bin; do
        rm -f "$ldir/$probe"
        get_file "$probe" "$ldir/$probe" 180
        if [ -s "$ldir/$probe" ]; then
            alarm "ALARME $BOOT_LABEL: $probe présent ($(stat -c %s "$ldir/$probe") o) — DLL prod contaminée (sonde armée ?)"
            present=1
        fi
    done
    [ "$present" = 0 ] || die "boot $BOOT_LABEL contaminé (sonde interdite active) — invalide, restauration par le trap"

    # capteurs de mécanisme récupérés à CHAQUE boot (LocalState\session)
    for probe in frames.bin frametimeline.csv; do
        rm -f "$ldir/$probe"
        get_session_file "$probe" "$ldir/$probe" 120
        [ -s "$ldir/$probe" ] && say "sonde $BOOT_LABEL: $probe récupéré ($(stat -c %s "$ldir/$probe") o)" || say "sonde $BOOT_LABEL: $probe absent"
    done
    rm -f "$ldir/frametimeline-summary.txt" "$ldir/ps3base-session.log"
    get_session_file frametimeline-summary.txt "$ldir/frametimeline-summary.txt" 120
    get_session_file ps3base.log "$ldir/ps3base-session.log" 120

    t_end=$(date +%s)
    printf '%s boot_end=%s elapsed=%ss\n' "$BOOT_LABEL" "$(date -Iseconds)" "$(( t_end - t_start ))" >> "$OUT/boots-times.txt"
    say "=== fin boot $BOOT_LABEL en $(( t_end - t_start ))s ==="
}

# ---- verrou (flock -n sur fd 9) ------------------------------------------------------
lock_snapshot  # taille+md5 avant le verrou (base de comparaison, append simple exigé)
# garde de tour : AVANT verrou et tout contact console/SMB (exit 2 si refus, docs/perf/CONSOLE-TURN-GUARD.md)
[ "${DRY_RUN:-0}" = 1 ] && export TURN_DRY=1
turn_guard_check gta
exec 9>>"$LOCK" || die "impossible d'ouvrir $LOCK"
if ! flock -n 9; then die "console occupée: $(tail -n 1 "$LOCK" 2>/dev/null)"; fi
LOCKED=1
printf '%s %s pid=%s budget=%s\n' "$AGENT" "$(date -Iseconds)" "$$" "$BUDGET" >&9
if [ "$(stat -c %i "$LOCK" 2>/dev/null)" != "$(stat -Lc %i "/proc/$$/fd/9" 2>/dev/null)" ]; then
    LOCKED=0; exec 9>&-; die "console.lock remplacé après la prise du verrou"
fi
lock_check_integrity acquire   # alerte durable si troncature/réécriture pendant la prise
lock_snapshot                  # nouvelle base (inclut notre ligne) pour le rendu
lock_mirror acquire            # copie durable des 5 dernières lignes
DEADLINE=$(( $(date +%s) + BUDGET ))
S_START=$(date +%s)
say "verrou pris (deux-boots, une DLL), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
say "candidate source=$CAND_SRC kind=$CAND_KIND md5=$CAND_MD5 size=${CAND_SIZE:-${cand_size_now:-?}} ; référence=$A_DLL md5=$A_MD5"
say "auth SMB: $SMB_AUTH en direct (-A, aucun fichier temporaire)"
[ -n "$PIPE_WARN_STR" ] && say "avertissement mécanisme : $PIPE_WARN_STR"

csrf || die "portail injoignable (GET /api/app/packagemanager/packages)"; say "csrf ok"

rows=$(grove_rows) || die "liste des processus illisible"
foreign=""; ours=""
while IFS=$'\t' read -r pid pkg pstate; do
    [ -n "${pid:-}" ] || continue
    if [ "$pkg" = "$PFN" ]; then ours="$ours $pid"; say "Grove précédent $pid ($pstate) — arrêt"
    else foreign="$foreign $pid($pkg)"; fi
done <<< "$rows"
[ -n "$foreign" ] && die "Grove.exe d'un autre paquet en cours:$foreign — on n'y touche pas"
for p in $ours; do stop_ours "$p" || die "arrêt du Grove précédent impossible"; done
# préflight Grove.exe (md5 relu en flux, avant toute manche) : poste de
# porte d'entrée, même exigence de preuve que pour la DLL — avant la
# première manche, la coquille doit être l'officielle (8014db23…) ; écart
# ⇒ marqueur gta-unif/GROVE-DIRTY.txt + sortie 3, sans aucun lancement.
_grove_rc=0; grove_preflight_check "preflight" || _grove_rc=$?
if [ "$_grove_rc" = 2 ]; then exit 2; fi
if [ "$_grove_rc" != 0 ]; then
    say "Grove.exe modifié/non restauré — partage dirty (préflight) : session refusée, GROVE-DIRTY.txt déposé"
    exit 3
fi
say "Grove.exe préflight OK: md5=$GROVE_MD5 taille=$GROVE_SIZE (relu en flux, exigence DLL identique)"
# mode presentmode explicite (désactivé par défaut, gta-unif uniquement) :
# coquille candidate déployée après le préflight officiel et restaurée en
# fin de session/trap EXIT (grove_pm_restore) ; tout autre partage refusé.
if [ "${GROVE_PRESENTMODE:-0}" = 1 ]; then
    grove_pm_deploy || { say "presentmode: déploiement de la coquille refusé/non prouvé — abort"; exit 3; }
    say "presentmode: coquille candidate déployée (md5=$GROVE_PM_MD5 relu en flux) ; restauration en fin de session/trap"
fi

say "aucun Grove.exe actif"

# porte d'entrée : c36ba73b doit être en place (md5 relu en flux)
share_md5 || die "lecture de la DLL du partage impossible"
prev_md5="$SHARE_MD5"; prev_size="${SHARE_SIZE:-}"
say "DLL du partage: md5=$prev_md5 size=${prev_size:-?}"
printf '%s  %s\n' "$prev_md5" "${prev_size:-flux-md5-seul}" > "$OUT/prev-md5.txt"
if [ "$prev_md5" != "$A_MD5" ]; then
    die "c36ba73b absente du partage (md5=$prev_md5) — session précédente non restaurée : restaurer avant de mesurer"
fi

# sentinelles/sondes résiduelles retirées (hors cache pipelines)
for stale in ledger call_counters chunk150 mirrorphases.csv callperf.csv critpath.bin frameprof.csv sessionframes texmemo_off ringbatch_off pollchunk_off unifone_off putspin_off finishgate_off; do
    del_file "$stale" >/dev/null 2>&1 || true
done
del_file env.txt >/dev/null 2>&1 || true
say "LocalState nettoyé des sentinelles/sondes précédentes"

# ---- purge + déploiement UNIQUE de la candidate --------------------------------
# Entre boot1 et boot2 il n'y a JAMAIS de purge (c'est le coeur du protocole
# froid→chaud) ; PURGE_MODE gouverne boot1 seul : all/first = purge prouvée
# avant boot1, none = purge SAUTEE avant boot1 (cache conservé, inventaire
# journalisé) — leviers à mots persistés (PRECREATE-WALK-SESSION.md §3).
# purge_mode ecrit par boot AVANT lancement ; le verdict refuse tout
# melange d'etats (froid vs chaud) entre boot1 et boot2.
BOOT_LABEL=boot1
printf 'purge_mode=%s\npurge_first=%s\ndiffere=%s\n' \
    "$PURGE_MODE" \
    "$([ "$PURGE_MODE" = none ] && echo 0 || echo 1)" \
    "$([ "$PURGE_MODE" = none ] && echo 0 || echo 1)" > "$OUT/boot1/purge-state.txt"
if [ "$PURGE_MODE" = none ]; then
    say "PURGE SAUTEE (--no-purge) boot1 (PURGE_MODE=none) : cache conserve, inventaire avant boot1 ci-dessous"
    cache_inventory "$OUT/boot1"
else
    purge_cache "$OUT/boot1"
fi

if [ "$CAND_KIND" = url ]; then
    put_share_url "$CAND_SRC" || die "déploiement candidate par lien signé échoué 3 fois"
elif [ "$CAND_KIND" = smb ]; then
    put_share_smb "$CAND_SRC" || die "copie NAS->jeu candidate échouée 3 fois"
else
    put_share "$CAND_SRC" || die "smbclient put candidate échoué 3 fois"
fi
sleep 2
verified=0
for i in 1 2 3; do
    if share_md5; then
        if [ "$SHARE_MD5" = "$CAND_MD5" ] && { [ -z "${CAND_SIZE:-}" ] || [ "$SHARE_SIZE" = "$CAND_SIZE" ]; }; then verified=1; break; fi
        say "relecture $i différente: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
    else say "relecture $i expirée"; fi
    sleep 3
done
[ "$verified" = 1 ] || die "md5 candidate non vérifié sur le partage"
say "DLL candidate vérifiée sur le partage: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
printf '%s\n' "$SHARE_MD5" > "$OUT/share-md5.txt"

# ★ entre boot1 et boot2 : AUCUNE purge, AUCUN redéploiement,
#   AUCUNE restauration. Réserve boot1 : nav boot2 + marche + restauration.
BOOT_LABEL=boot1
run_boot "$OUT/boot1" $(( NAV_SECONDS + 62 + 340 ))
say "boot1->boot2 sans purge ni redéploiement (cache pipelines conservé, DLL toujours déployée)"
sleep 2
BOOT_LABEL=boot2
# entre boot1 et boot2 : JAMAIS de purge — boot2 differe=0 toujours.
printf 'purge_mode=%s\npurge_first=0\ndiffere=0\n' "$PURGE_MODE" > "$OUT/boot2/purge-state.txt"
if [ "$PURGE_MODE" = none ]; then
    say "PURGE SAUTEE (--no-purge) boot2 (PURGE_MODE=none) : cache conserve, inventaire avant boot2 ci-dessous"
    cache_inventory "$OUT/boot2"
fi
run_boot "$OUT/boot2" 180

# ---- preuve : le cache a survécu entre boot1 et boot2 ---------------------------
# Compteur lu dans le log de boot2 ; absent ou 0 => mesure invalide
# (code 4) : un boot2 froid déguisé en chaud ne doit jamais passer.
loaded2=$(pipecache_loaded "$OUT/boot2/ps3base.log")
loaded1=$(pipecache_loaded "$OUT/boot1/ps3base.log")
created1=$(pipecache_max "$OUT/boot1/ps3base.log" created)
say "pipecache boot1 : loaded=${loaded1:-absent} created_max=${created1:-absent} ; boot2 loaded=${loaded2:-absent}"
INVALID=""
# garde anti-melange froid/chaud : etats de purge differents entre boot1 et
# boot2 (purge-state.txt, differe=1 purgee / 0 sautee) => INVALIDE.
# Chaud/chaud (`none`) et froid/froid restent comparables entre eux dans
# CETTE session ; l'absence de purge-state = session historique purgee.
purge_differe() { # $1=boot (boot1|boot2) -> differe lu (1 si absent/illisible)
    local d=""
    [ -f "$OUT/$1/purge-state.txt" ] || { echo 1; return 0; }
    d=$(grep -a '^differe=' "$OUT/$1/purge-state.txt" 2>/dev/null | tail -n1 | cut -d= -f2-)
    [ -n "$d" ] && echo "$d" || echo 1
}
_pd1=$(purge_differe boot1); _pd2=$(purge_differe boot2)
say "etats de purge (differe=1 purgee / 0 sautee) : boot1=${_pd1} boot2=${_pd2} (PURGE_MODE=$PURGE_MODE)"
# Refus sur MELANGE d'etats seulement (boot1 purgee / boot2 sautee ou
# l'inverse) : les deux chauds (`none`) restent comparables entre eux dans
# CETTE session ; les deux froids le sont aussi. Jamais l'un contre l'autre.
if [ "$_pd1" != "$_pd2" ]; then
    INVALID="${INVALID:+$INVALID ; }etats de purge differents boot1(differe=${_pd1}) vs boot2(differe=${_pd2}) — comparaison froid/chaud refusee (PURGE_MODE=$PURGE_MODE)"
fi
if [ -z "${loaded1:-}" ]; then
    INVALID="boot1 sans ligne 'pipecache: loaded=' — compteur de mécanisme absent du log froid, mesure injugeable"
fi
if [ -z "${loaded2:-}" ]; then
    INVALID="${INVALID:+$INVALID ; }boot2 sans ligne 'pipecache: loaded=' — compteur de mécanisme absent du log chaud"
elif [ "$loaded2" -eq 0 ] 2>/dev/null; then
    INVALID="${INVALID:+$INVALID ; }boot2 pipecache loaded=0 — cache vide/non survécu entre boot1 et boot2, mesure invalide"
fi
if [ "$FRAMES_HIST_PROBE" = 1 ]; then
    for _b in boot1 boot2; do
        if [ -s "$OUT/$_b/ps3base-session.log" ] && grep -aq 'sessionframes armed' "$OUT/$_b/ps3base-session.log"; then
            say "probe $_b : armement confirmé ('sessionframes armed', LocalState\\session\\ps3base.log)"
        else
            INVALID="${INVALID:+$INVALID ; }sonde $_b : 'sessionframes armed' absent — histogramme par image non prouvé"
        fi
        for _sf in frames.bin frametimeline.csv; do
            [ -s "$OUT/$_b/$_sf" ] || INVALID="${INVALID:+$INVALID ; }sonde $_b : $_sf absent/vide"
        done
    done
fi

# ---- restauration c36ba73b prouvée (avant verdict/manifest) ---------------------
restore_ref || die "c36ba73b NON restaurée — ne pas relancer de session"
say "c36ba73b restaurée et prouvée (md5 relu en flux)"

rows=$(grove_rows) || die "liste des processus illisible en fin de session"
[ -z "$rows" ] || die "Grove encore listé en fin de session: $rows"
say "aucun Grove.exe en fin de session"
share_md5 || die "relecture finale du partage impossible"
[ "$SHARE_MD5" = "$A_MD5" ] || die "partage final md5=$SHARE_MD5 != c36ba73b (restauration rejouée par le trap)"
# contrôle final Grove.exe (même exigence de preuve que la DLL) : après
# la dernière manche, la coquille doit être l'officielle relue en flux
# (en presentmode : restauration prouvée d'abord) ; écart ⇒ marqueur
# gta-unif/GROVE-DIRTY.txt + code 3, rejoué aussi par le trap EXIT.
_grove_rc=0; grove_final_check "final" || _grove_rc=$?
if [ "$_grove_rc" != 0 ]; then
    say "Grove.exe modifié/non restauré — partage dirty (final): verdict non prononcé"
    exit 3
fi
say "Grove.exe final OK: md5=$GROVE_MD5 taille=$GROVE_SIZE (relu en flux)"

say "partage final: c36ba73b prouvée (md5=$SHARE_MD5)"

# ---- manifest.md (build-id, md5, heures) ----------------------------------------
bid1=$(cat "$OUT/boot1/build-id.txt" 2>/dev/null || build_id_of "$OUT/boot1/ps3base.log" || true)
bid2=$(cat "$OUT/boot2/build-id.txt" 2>/dev/null || build_id_of "$OUT/boot2/ps3base.log" || true)
{
    printf '# Session deux-boots pipecache (%s)\n\n' "$(date -Iseconds)"
    printf -- '- candidate : `%s` (kind=%s)\n' "$CAND_SRC" "$CAND_KIND"
    printf -- '- candidate md5 : `%s` size=`%s`\n' "$CAND_MD5" "${CAND_SIZE:-$cand_size_now}"
    printf -- '- build-id boot1 : `%s` ; boot2 : `%s`\n' "${bid1:-?}" "${bid2:-?}"
    printf -- '- référence restaurée : c36ba73b md5=`%s`\n' "$SHARE_MD5"
    printf -- '- pipecache loaded boot1 : `%s` ; boot2 : `%s` ; created boot1 max : `%s`\n' "${loaded1:-absent}" "${loaded2:-absent}" "${created1:-absent}"
    printf -- '- sonde frames-hist : `%s`\n' "$([ "$FRAMES_HIST_PROBE" = 1 ] && echo oui || echo non)"
    if [ -n "$INVALID" ]; then
        printf -- '- verdict : `INVALIDE`\n- motif : `%s`\n' "$INVALID"
    else
        printf -- '- verdict : `mesure valide (cache survécu prouvé)`\n'
    fi
    printf '\n## Heures\n\n'
    cat "$OUT/boots-times.txt" 2>/dev/null
    printf -- '- session_start : `%s`\n- session_end : `%s`\n' "$(date -d "@$S_START" -Iseconds)" "$(date -Iseconds)"
} > "$OUT/manifest.md"
say "manifest écrit : $OUT/manifest.md"

# ---- comparaison mécanisme automatique (si xbox-mechanism.py présent) ----------
if [ -n "$MECHANISM_PY" ] && [ -r "$MECHANISM_PY" ]; then
    say "xbox-mechanism.py --compare boot1 boot2 : $MECHANISM_PY $OUT/boot1 $OUT/boot2"
    timeout 300 python3 "$MECHANISM_PY" --compare "$OUT/boot1" "$OUT/boot2" \
        > "$OUT/mechanism-compare.out" 2> "$OUT/mechanism-compare.err" \
        || alarm "xbox-mechanism.py --compare boot1 boot2 a échoué (voir mechanism-compare.err) — comparaison à rejouer hors console"
else
    say "xbox-mechanism.py absent (MECHANISM_PY vide) — appel --compare boot1 boot2 sauté, logs conservés"
    printf 'xbox-mechanism.py absent — --compare boot1 boot2 non lancé\n' > "$OUT/mechanism-compare.out"
fi
[ -n "$MECHANISM_PY" ] && [ -s "$OUT/mechanism-compare.out" ] && cat "$OUT/mechanism-compare.out" | tee -a "$LOG" || true

if [ -n "$INVALID" ]; then
    RESULT="invalide: $INVALID"
    printf '%s\n' "$INVALID" > "$OUT/invalid.txt"
    alarm "MESURE INVALIDE : $INVALID"
    exit 4
fi
RESULT="valide loaded_boot1=${loaded1:-?} loaded_boot2=${loaded2:-?} build1=${bid1:-?} build2=${bid2:-?}"
say "MESURE VALIDE : cache survécu prouvé (loaded boot2=${loaded2}), comparaison froide/chaude dans $OUT/boot1 et $OUT/boot2"
exit 0
