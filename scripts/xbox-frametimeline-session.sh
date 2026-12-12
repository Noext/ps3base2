#!/usr/bin/env bash
# UNE session console MESURE frametimeline (mono-manche, ≤10 min) : DLL
# unique frames-timeline construite DEPUIS 76ae9448 (contenu c36ba73b +
# sonde frametimeline), armée par la sentinelle vide LocalState\sessionframes
# (+ env.txt GOWA_SESSION=1 / GOWA_SESSION_DIR=session\frames /
# GOWA_FRAMETIMELINE=1). Récupère frametimeline.csv + frames.bin +
# ps3base.log, puis restaure c36ba73b prouvée. Modèle :
# xbox-mirror-probe-session.sh (verrou flock fd9, portail
# https://192.168.100.6:11443 + CSRF, déploiement lien signé pipe
# smbclient ou fichier local durable, md5 relu en flux tar SMB,
# restauration c36ba73b, trap EXIT) — réduit à la mesure timeline :
# marche+conduite 120 s (captures t0/t30/t60/t90/t120), budget total 600 s.
#
# Chemin de session FIXE (vérifié dans le code) : uwp_entry pose le CWD sur
# LocalState (SetCurrentDirectoryW(writable_dir)) et session::begin()
# prend GOWA_SESSION_DIR tel quel (create_directories, chemin relatif →
# LocalState\session\frames) ; session::open(name) écrit
# frametimeline.csv/frames.bin dans ce dossier. Si la DLL retombe sur le
# dossier horodaté par défaut (sessions/<YYYYMMDD-HHMMSS>), repli :
# découverte via GET /api/filesystem/apps/files (liste du portail),
# dossiers déjà présents AVANT lancement exclus (instantané pré-lancement).
#
# Enchaîne, dans la MÊME prise de verrou : refus si un Grove étranger
# tourne, porte d'entrée c36ba73b exigée sur le partage (md5 relu en flux,
# aucune copie locale), nettoyage sentinelles/sondes précédentes (dont
# sorties périmées du dossier fixe), déploiement de la DLL frames-timeline
# par lien signé + pipe smbclient (curl | smbclient put /dev/stdin) OU
# fichier local durable — jamais de copie dans /tmp, aucun dépôt
# intermédiaire sur noext — md5 relu en flux avant lancement (refus si
# différent de $FRAMES_MD5), sentinelle sessionframes (vide) + env.txt
# (ancien env.txt sauvegardé et restauré ensuite) + fps_overlay=3 +
# vpad `ly-@0.20:62,cross@63:62,lx-@63:62` déposés et relus (LocalState),
# lancement Grove (paquet local.privategrove.unif via portail), nav cross@
# jusqu'au monde (draws > 1 000 000 ET flips > 2 000), vpad de mesure
# redéposé et relu, captures t0/t30/t60/t90/t120, arrêt du seul paquet
# unif, récupération ps3base.log + frametimeline.csv + frames.bin,
# suppression de la sentinelle sessionframes, RESTAURATION c36ba73b
# prouvée par md5 relu en flux, « aucun Grove » confirmé, verrou rendu.
# La restauration est rejouée en trap EXIT (INT/TERM/HUP) sur toute
# erreur ; non prouvée ⇒ code 3 et alarme. Aucun fichier >50 Mo hors
# artefacts durables (/root/Dev/ps3/artifacts, /root/Dev/ps3/xbox-proof) ;
# temporaires de session purgés en trap EXIT.
#
# VALIDATION POST-SESSION (extractible hors console par --validate-only) :
# refuse (INVALIDE, code 4) si — ps3base.log absent/vide ; build-id absent
# (ou ≠ préfixe $EXPECT_ID s'il est fixé) ; aucune mention
# sessionframes/frametimeline dans le log (sonde jamais armée) ;
# frametimeline.csv absent, vide, sans en-tête `frame,` ou sans ligne de
# données ; DEVICE LOST. frames.bin absent = WARN seulement.
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR. Ne construit
#   rien : la DLL frames-timeline doit déjà exister (construite depuis
#   76ae9448), son md5 est passé via $FRAMES_MD5 (aucune valeur par défaut :
#   sans md5 connu, le script refuse — un lien signé ou un fichier local
#   sans md5 attendu ne sont jamais acceptés).
#
# Usage :
#   xbox-frametimeline-session.sh [--dry-run] [--validate-only DIR] [source] [tag]
#   source   : lien signé http(s) (pipe smbclient, md5 attendu requis via
#              $FRAMES_MD5) ou DLL locale durable (md5/taille calculés et
#              comparés aux attendus).
#              Omis : /root/Dev/ps3/artifacts/xbox/ps3base_uwp-frames-timeline-76ae9448.dll
#   --dry-run : pré-contrôles seuls (fichiers, md5, outils), AUCUN contact
#              console/SMB, aucun verrou pris ; source absente/illisible,
#              FRAMES_MD5 manquant/malformé pour un lien, ou BUDGET > 600
#              ⇒ exit 2. Affiche le plan.
#   --validate-only DIR : rejoue la validation post-session sur un dossier
#              déjà récupéré (ps3base.log, frametimeline.csv[, frames.bin]),
#              AUCUN contact ; écrit DIR/validation.txt + DIR/verdict.json.
# Options (variables d'environnement) :
#   FRAMES_MD5=<32 hex requis> FRAMES_SIZE=<octets, optionnel si inconnu>
#   EXPECT_ID=<préfixe build-id attendu, optionnel : vide = présence seule>
#   A_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll (md5/taille
#       c36ba73bee…/69076418 FIXES, validés contre le fichier)
#   NAV_SECONDS=180  BUDGET=600 (plafond dur : >600 refusé, session ≤10 min)
#   WALK_SCHED='ly-@0.20:62,cross@63:62,lx-@63:62'
#   SESSION_DIR=session\frames (GOWA_SESSION_DIR, relatif au CWD=LocalState)
#   OUT=/root/Dev/ps3/xbox-proof/frametimeline-session[-tag]
#   BASE=https://192.168.100.6:11443  PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
#   AUMID=local.privategrove.unif_6w2t429x7kbpe!App
#   SMB_AUTH (défaut : /root/.config/xbox-smb-rw.auth passé en direct à smbclient -A)
# Sorties : $OUT/{session.log,prev-md5.txt,share-md5.txt,ps3base.log,
#               frametimeline.csv,frames.bin,t0.png,t30.png,t60.png,t90.png,
#               t120.png,validation.txt,verdict.json}
# Codes retour : 0 session ok + validation VALIDE ;
#   1 abort en cours (restauration tentée par le trap) ;
#   2 pré-contrôle refusé (rien touché, aucun contact si --dry-run) ;
#   3 restauration c36ba73b NON prouvée (alarme) ;
#   4 validation INVALIDE (sonde non prouvée : csv absent/vide, build-id,
#     sentinelle jamais armée — mesure à refaire, jamais un résultat neutre).
#
# Restauration manuelle si la machine est perdue en cours de route :
#   smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev \
#     -D gta-unif -c "put /root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll ps3base_uwp.dll"
#   puis relire le md5 du partage par flux (aucune copie locale) :
#   smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev -D gta-unif \
#     -Tc - ps3base_uwp.dll | tar -xOf - | md5sum
#   doit valoir c36ba73beeb2ce327c031a3249c4a6ff (69 076 418 octets).
#   Sans cette preuve, NE PAS relancer de session.
set -uo pipefail
export LC_ALL=C

# ---- arguments / options ------------------------------------------------------
DRY_RUN=0
FRAMES_SRC_ARG=""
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
            if [ -z "$FRAMES_SRC_ARG" ]; then FRAMES_SRC_ARG="$1"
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
OUT="${OUT:-/root/Dev/ps3/xbox-proof/frametimeline-session${TAG:+-$TAG}}"
AGENT="frametimeline${TAG:+:$TAG}"
WALK_SCHED="${WALK_SCHED:-ly-@0.20:62,cross@63:62,lx-@63:62}"
SESSION_DIR="${SESSION_DIR:-session\frames}"   # GOWA_SESSION_DIR (relatif, CWD=LocalState)
NAV_SECONDS="${NAV_SECONDS:-180}"
BUDGET="${BUDGET:-600}"   # plafond dur : session ≤10 min
DEADLINE=0

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
FRAMES_DLL_DEFAULT=/root/Dev/ps3/artifacts/xbox/ps3base_uwp-frames-timeline-76ae9448.dll
FRAMES_SRC="${FRAMES_SRC_ARG:-${FRAMES_DLL:-$FRAMES_DLL_DEFAULT}}"
# '-' sans ':' : un FRAMES_MD5 explicitement vide doit refuser, pas retomber
# sur un défaut (il n'y en a pas : la DLL 76ae9448 n'existe pas encore ici).
FRAMES_MD5="${FRAMES_MD5-}"
FRAMES_SIZE="${FRAMES_SIZE-}"
EXPECT_ID="${EXPECT_ID:-}"   # vide = build-id présent exigé, valeur libre

# ---- validation post-session (définie tôt : --validate-only l'appelle seul) ----
# $1=dossier récupéré -> 0 VALIDE, 4 INVALIDE ; écrit validation.txt + verdict.json.
# Refuse si la sonde n'a pas tourné (csv absent/vide/sans données, build-id,
# sentinelle jamais mentionnée). Aucun contact console/SMB ici.
validate_frames() {
    local dir="$1"
    python3 - "$dir" "$EXPECT_ID" <<'PY'
import json, os, re, sys
d, expect_id = sys.argv[1], sys.argv[2]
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
if expect_id:
    chk("build id préfixe == %s" % expect_id, bid.startswith(expect_id),
        "vu: %s" % (bid or "rien"))
else:
    chk("build id présent", bool(bid) and bid != "unversioned",
        "vu: %s" % (bid or "rien"))
chk("sentinelle sessionframes armée (mentionnée au log)",
    re.search(r"sessionframes|frametimeline", log, re.I) is not None,
    "LocalState\\sessionframes + GOWA_FRAMETIMELINE=1 exigés")
chk("aucun DEVICE LOST", "DEVICE LOST" not in log, "")
# frametimeline.csv : en-tête frame,... + au moins une ligne de données
cp = os.path.join(d, "frametimeline.csv")
cp_ok, cp_det = False, "absent"
if os.path.exists(cp):
    lines = [l for l in open(cp, encoding="utf-8", errors="replace").read().splitlines() if l.strip()]
    cp_ok = bool(lines) and lines[0].startswith("frame,") and len(lines) >= 2
    cp_det = "%d lignes de données" % (len(lines) - 1) if lines else "vide"
chk("frametimeline.csv en-tête frame, + lignes de données", cp_ok, cp_det)
warns = []
fb = os.path.join(d, "frames.bin")
if not (os.path.exists(fb) and os.path.getsize(fb) > 0):
    warns.append("frames.bin absent/vide (GOWA_SESSION=1 doit ouvrir la session) — témoin seulement, non bloquant")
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
    validate_frames "$VALIDATE_ONLY"
    exit $?
fi

# ---- pré-contrôles : AUCUN contact console/SMB (exit 2 si refus) --------------
preflight_fail() { echo "REFUS: $*" >&2; exit 2; }
[ -r "$A_DLL" ] || preflight_fail "référence A absente/illisible: $A_DLL"
a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
[ "$a_md5" = "$A_MD5" ] || preflight_fail "référence A $A_DLL md5=$a_md5 != $A_MD5"
a_size=$(stat -c %s "$A_DLL")
[ "$a_size" = "$A_SIZE" ] || preflight_fail "référence A $A_DLL taille=$a_size != $A_SIZE"

case "$BUDGET" in ''|*[!0-9]*) preflight_fail "BUDGET malformé: $BUDGET" ;; esac
[ "$BUDGET" -le 600 ] || preflight_fail "BUDGET=$BUDGET > 600 (session plafonnée à 10 min)"
case "$NAV_SECONDS" in ''|*[!0-9]*) preflight_fail "NAV_SECONDS malformé: $NAV_SECONDS" ;; esac
[ $(( NAV_SECONDS + 120 + 180 )) -le "$BUDGET" ] \
    || preflight_fail "NAV_SECONDS=$NAV_SECONDS + mesure 120s + réserve 180s > BUDGET=$BUDGET (réduire NAV_SECONDS)"

FRAMES_KIND=local
case "$FRAMES_SRC" in
    http://*|https://*)
        FRAMES_KIND=url
        [ -n "$FRAMES_MD5" ] || preflight_fail "lien signé frames-timeline sans md5 attendu (\$FRAMES_MD5 vide)"
        case "$FRAMES_MD5" in *[!0-9a-f]*|'') preflight_fail "FRAMES_MD5 malformé: $FRAMES_MD5" ;; esac
        [ "${#FRAMES_MD5}" -eq 32 ] || preflight_fail "FRAMES_MD5 doit faire 32 hex: $FRAMES_MD5 ($FRAMES_SRC)"
        ;;
    '')
        preflight_fail "source frames-timeline manquante (aucun lien signé ni fichier local)" ;;
    *)
        [ -r "$FRAMES_SRC" ] || preflight_fail "DLL frames-timeline illisible: $FRAMES_SRC (construire depuis 76ae9448, copie durable sous artifacts/, ou lien signé ; md5 à passer via \$FRAMES_MD5)"
        p_md5=$(md5sum "$FRAMES_SRC" | cut -d' ' -f1)
        p_size=$(stat -c %s "$FRAMES_SRC")
        if [ -n "$FRAMES_MD5" ]; then
            [ "$p_md5" = "$FRAMES_MD5" ] || preflight_fail "DLL frames-timeline $FRAMES_SRC md5=$p_md5 != attendu $FRAMES_MD5"
        else
            FRAMES_MD5="$p_md5"   # fichier local : le md5 lu fait foi (journalisé, relu sur le partage)
            say_warn="md5 lu sur le fichier local (FRAMES_MD5 non fixé)"
        fi
        [ -z "$FRAMES_SIZE" ] || [ "$p_size" = "$FRAMES_SIZE" ] || preflight_fail "DLL frames-timeline taille=$p_size != attendue $FRAMES_SIZE"
        ;;
esac
[ "$FRAMES_MD5" != "$A_MD5" ] || preflight_fail "frames-timeline et référence ont le même md5 ($FRAMES_MD5) — sonde absente, session invalide d'avance"

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r /root/.config/xbox-smb-rw.auth ] || [ -r /root/.xbox-smb ] \
        || preflight_fail "auth SMB absente: ni \$SMB_AUTH ni /root/.config/xbox-smb-rw.auth ni /root/.xbox-smb"
fi

if [ "$DRY_RUN" = 1 ]; then
    echo "DRY-RUN frametimeline (manche unique ≤10 min) — aucun contact console/SMB, aucun verrou pris"
    if [ "$FRAMES_KIND" = url ]; then
        echo "  DLL : lien signé $FRAMES_SRC (pipe curl|smbclient) md5 attendu=$FRAMES_MD5 size=${FRAMES_SIZE:-?}"
    else
        echo "  DLL : $FRAMES_SRC md5=$FRAMES_MD5 size=${FRAMES_SIZE:-$p_size}${say_warn:+ ($say_warn)}"
    fi
    echo "  référence A : $A_DLL md5=$A_MD5 size=$A_SIZE (restaurée et prouvée en fin de session)"
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR budget=${BUDGET}s nav=${NAV_SECONDS}s mesure=120s (t0/t30/t60/t90/t120) vpad='$WALK_SCHED'"
    echo "  sentinelle LocalState : sessionframes (vide) + env.txt GOWA_SESSION=1/GOWA_SESSION_DIR=$SESSION_DIR/GOWA_FRAMETIMELINE=1 (ancien env.txt restauré ensuite)"
    echo "  récupère : ps3base.log frametimeline.csv frames.bin depuis LocalState\\${SESSION_DIR} (repli : découverte des dossiers horodatés via /api/filesystem/apps/files)"
    echo "  validation post-session : csv présent/non vide (en-tête frame,), build-id${EXPECT_ID:+ préfixe $EXPECT_ID}, sentinelle armée — sinon code 4"
    echo "  sortie : $OUT/  (rejouable hors console : --validate-only $OUT)"
    echo "  garde-fous : flock -n fd9, porte d'entrée c36ba73b exigée, md5 relu par flux avant lancement,"
    echo "               BUDGET ≤ 600 refusé au-delà, restauration A prouvée + trap EXIT, aucun Grove étranger touché"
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
ENV_SAVED=0   # 1 si un ancien env.txt a été sauvegardé (à restaurer en fin)
SMB_AUTH="${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}"
[ -r "$SMB_AUTH" ] || SMB_AUTH=/root/.xbox-smb
die() { say "ABORT: $*"; exit 1; }

# ---- outillage (repris de xbox-mirror-probe-session.sh) -------------------------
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
get_file() { # $1=nom distant $2=destination [timeout] [chemin portail, défaut \LocalState]
    curl -sS -k --connect-timeout 10 --max-time "${3:-60}" -b "$JAR" -G \
        "$BASE/api/filesystem/apps/file" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode "path=${4:-\LocalState}" \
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
del_file_path() { # $1=nom distant $2=chemin portail (ex. \LocalState\session\frames)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode "path=$2" \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $2\\$1 http %{http_code}\n" || true
}
# liste un dossier du portail : "nom<TAB>taille" par entrée (vide si illisible).
# Endpoint prouvé : GET /api/filesystem/apps/files (Items[].Name/FileSize).
list_dir() { # $1=chemin portail (ex. \LocalState\session)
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
shoot() { # $1=nom (t0|t30|t60|t90|t120)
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
# taille + md5 de la DLL du partage relu PAR FLUX (smbclient -Tc - | tar -xOf - |
# md5sum) : aucune copie locale. Renseigne SHARE_MD5 (et SHARE_SIZE si ls ok).
share_size() {
    local sz
    sz=$(timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
            -c "ls ps3base_uwp.dll" 2>/dev/null \
        | awk '/ps3base_uwp\.dll/ { for (i=1;i<=NF;i++) if ($i ~ /^[0-9]+$/) { print $i; exit } }')
    case "${sz:-}" in ''|*[!0-9]*) return 1 ;; *) echo "$sz" ;; esac
}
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
# trap EXIT : arrêt de l'app, suppression de la sentinelle sessionframes,
# restauration de l'ancien env.txt (ou suppression du nôtre), RESTAURATION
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
        del_file sessionframes >/dev/null 2>&1 || true
        if [ "$ENV_SAVED" = 1 ] && [ -s "$OUT/env.txt.saved" ]; then
            put_file "$OUT/env.txt.saved" env.txt '%5CLocalState' >/dev/null 2>&1 || true
            say "cleanup: ancien env.txt restauré"
        else
            del_file env.txt >/dev/null 2>&1 || true
        fi
        say "cleanup: sentinelle sessionframes supprimée, env.txt remis (best-effort)"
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

# ---- verrou (flock -n sur fd 9) -------------------------------------------------
exec 9>>"$LOCK" || die "impossible d'ouvrir $LOCK"
if ! flock -n 9; then die "console occupée: $(tail -n 1 "$LOCK" 2>/dev/null)"; fi
LOCKED=1
printf '%s %s pid=%s budget=%s\n' "$AGENT" "$(date -Iseconds)" "$$" "$BUDGET" >&9
if [ "$(stat -c %i "$LOCK" 2>/dev/null)" != "$(stat -Lc %i "/proc/$$/fd/9" 2>/dev/null)" ]; then
    LOCKED=0; exec 9>&-; die "console.lock remplacé après la prise du verrou"
fi
DEADLINE=$(( $(date +%s) + BUDGET ))
say "verrou pris (mesure frametimeline unique), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
say "A=$A_DLL md5=$A_MD5 ; DLL frames source=$FRAMES_SRC kind=$FRAMES_KIND md5=$FRAMES_MD5"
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
    die "c36ba73b absente du partage (md5=$prev_md5) — session précédente non restaurée : restaurer avant de mesurer"
fi

# sentinelles/sondes d'une session précédente : on les retire pour que les
# fichiers relus ensuite ne puissent venir que de CETTE manche. Les sorties
# périmées du dossier fixe session\frames sont supprimées aussi (sinon un
# csv d'une manche antérieure passerait la validation).
for stale in ledger call_counters chunk150 mirrorphases.csv callperf.csv critpath.bin frameprof.csv; do
    del_file "$stale" >/dev/null 2>&1 || true
done
FIXED_PORTAL='\LocalState\session\frames'
for stale in frametimeline.csv frames.bin ps3base.log; do
    del_file_path "$stale" "$FIXED_PORTAL" >/dev/null 2>&1 || true
done
say "LocalState nettoyé des sentinelles/sondes et sorties périmées précédentes"

# instantané des dossiers de session AVANT lancement : le repli découverte
# n'acceptera que des dossiers absents de cette liste (jamais une preuve
# d'une manche antérieure).
{ list_dir '\LocalState\session'; list_dir '\LocalState\sessions'; } > "$OUT/dirs-before.txt" 2>/dev/null || true
say "dossiers de session avant lancement : $(wc -l < "$OUT/dirs-before.txt" 2>/dev/null || echo 0) entrées"

# ancien env.txt éventuel : sauvegardé pour restauration en fin de session
get_file env.txt "$OUT/env.txt.saved" 30
if [ -s "$OUT/env.txt.saved" ]; then
    ENV_SAVED=1; say "ancien env.txt sauvegardé ($(stat -c %s "$OUT/env.txt.saved") octets, restauré en fin de session)"
else
    rm -f "$OUT/env.txt.saved"; say "aucun env.txt préexistant (le nôtre sera supprimé en fin de session)"
fi

# ---- déploiement de la DLL frames-timeline + md5 relu en flux (avant lancement) -
if [ "$FRAMES_KIND" = url ]; then
    put_share_url "$FRAMES_SRC" || die "déploiement DLL frames-timeline par lien signé échoué 3 fois"
else
    put_share "$FRAMES_SRC" || die "smbclient put DLL frames-timeline échoué 3 fois"
fi
sleep 2
verified=0
for i in 1 2 3; do
    if share_md5; then
        if [ "$SHARE_MD5" = "$FRAMES_MD5" ] && { [ -z "$FRAMES_SIZE" ] || [ "$SHARE_SIZE" = "$FRAMES_SIZE" ]; }; then verified=1; break; fi
        say "relecture $i différente: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
    else say "relecture $i expirée"; fi
    sleep 3
done
[ "$verified" = 1 ] || die "md5 DLL frames-timeline non vérifié sur le partage (attendu $FRAMES_MD5)"
say "DLL frames-timeline vérifiée sur le partage: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
printf '%s\n' "$SHARE_MD5" > "$OUT/share-md5.txt"

# sentinelle sessionframes (vide) + env.txt (session fixe) + fps_overlay + vpad,
# tous prouvés par relecture (LocalState)
: > "$OUT/sessionframes"
seed "$OUT/sessionframes" sessionframes '' || die "sentinelle sessionframes non déposée"
printf 'GOWA_SESSION=1\nGOWA_SESSION_DIR=%s\nGOWA_FRAMETIMELINE=1\n' "$SESSION_DIR" > "$OUT/env.txt"
env_code=$(put_file "$OUT/env.txt" env.txt '%5CLocalState'); say "put env.txt http=$env_code"
[ "$env_code" = 200 ] || die "env.txt non déposé"
sleep 1; get_file env.txt "$OUT/env.txt.readback"
if grep -qxF "GOWA_SESSION_DIR=$SESSION_DIR" "$OUT/env.txt.readback" 2>/dev/null \
   && grep -qxF 'GOWA_SESSION=1' "$OUT/env.txt.readback" 2>/dev/null \
   && grep -qxF 'GOWA_FRAMETIMELINE=1' "$OUT/env.txt.readback" 2>/dev/null; then
    say "env.txt déposé et relu (GOWA_SESSION_DIR=$SESSION_DIR)"
else
    die "env.txt relu différent: $(tr '\n' ';' < "$OUT/env.txt.readback" 2>/dev/null)"
fi
printf '3' > "$OUT/fps_overlay"
seed "$OUT/fps_overlay" fps_overlay '3' || die "fps_overlay non déposé"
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
say "launch frames-timeline http=$launch (aumid=$AUMID)"
[ "$launch" = 200 ] || die "lancement refusé"
LAUNCHED=1
for i in $(seq 1 30); do
    pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
done
[ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement"
say "en cours pid=$APP_PID"

# ---- nav jusqu'au monde : draws > 1 000 000 ET flips > 2 000 --------------------
# Réserve 300 s : mesure 120 s + arrêt/récupération/restauration.
nav_deadline=$(( $(date +%s) + NAV_SECONDS )); WORLD=no; step=0; S=""; D=""; F=""; seen_id=""
while [ "$(date +%s)" -lt "$nav_deadline" ]; do
    [ "$(budget_left)" -lt 300 ] && die "budget insuffisant pour finir la mesure (reste $(budget_left)s, réserve 300s)"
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
    if [ -n "$seen_id" ] && [ -n "$EXPECT_ID" ] && [ "${seen_id#"$EXPECT_ID"}" != "$seen_id" ]; then :; 
    elif [ -n "$seen_id" ] && [ -n "$EXPECT_ID" ]; then
        die "build-id = '$seen_id' hors préfixe attendu '$EXPECT_ID' — mauvaise DLL déployée, mesure invalide"
    fi
    D=$(max_counter "$OUT/nav.log" 'counters: draws [0-9]+')
    F=$(max_counter "$OUT/nav.log" 'rsx: flip [0-9]+')
    say "nav $step draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?}"
    if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
        WORLD="yes"; break
    fi
    [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav"; break; }
done
say "monde atteint: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
[ "$WORLD" = "yes" ] || die "monde non atteint (draws<=1M ou flips<=2000)"

# ---- mesure 120 s : vpad complet redéposé et relu, captures t0..t120 ------------
printf '%s\n' "$WALK_SCHED" > "$OUT/vpad.txt"
seed "$OUT/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad de mesure non relu"
sleep 1
shoot t0 || say "WARNING capture t0 manquante"
sleep 30; shoot t30 || say "WARNING capture t30 manquante"
sleep 30; shoot t60 || say "WARNING capture t60 manquante"
sleep 30; shoot t90 || say "WARNING capture t90 manquante"
sleep 30; shoot t120 || say "WARNING capture t120 manquante"

# ---- arrêt du seul paquet, plus aucun Grove -------------------------------------
pid=$(ours_pid)
[ -n "$pid" ] && { stop_ours "$pid" || die "arrêt du Grove non confirmé"; }
APP_PID=""
rows=$(grove_rows) || die "liste des processus illisible après arrêt"
[ -z "$rows" ] || die "Grove encore listé après arrêt: $rows"
say "aucun Grove.exe restant"
LAUNCHED=0

# ---- récupération (après arrêt : log final complet) ------------------------------
get_file ps3base.log "$OUT/ps3base.log" 180
log_size=$(stat -c %s "$OUT/ps3base.log" 2>/dev/null || echo 0)
say "ps3base.log $log_size octets (final, après arrêt)"
grep -a 'build:' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a -iE 'sessionframes|frametimeline' "$OUT/ps3base.log" 2>/dev/null | head -4 | tee -a "$LOG" || true
grep -a 'fps_overlay' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a 'vpad file:' "$OUT/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG" || true
D=$(max_counter "$OUT/ps3base.log" 'counters: draws [0-9]+'); F=$(max_counter "$OUT/ps3base.log" 'rsx: flip [0-9]+')
say "totaux fin: draws=${D:-?} flips=${F:-?}"

# 1) dossier fixe LocalState\session\frames (GOWA_SESSION_DIR relatif, CWD=LocalState)
# 2) repli : dossier horodaté découvert (absent de l'instantané pré-lancement)
retrieve_from() { # $1=chemin portail du dossier de session ; peuple $OUT si csv non vide
    local p="$1" f sz
    for f in frametimeline.csv frames.bin ps3base.log; do
        rm -f "$OUT/$f"
        get_file "$f" "$OUT/$f" 180 "$p"
        sz=$(stat -c %s "$OUT/$f" 2>/dev/null || echo 0)
        say "récup $p\\$f : $sz octets"
    done
    [ -s "$OUT/ps3base.log" ] || { [ "$log_size" -gt 0 ] && cp "$OUT/ps3base.log" "$OUT/ps3base.log.root" && mv "$OUT/ps3base.log.root" "$OUT/ps3base.log" || true; }
    [ -s "$OUT/frametimeline.csv" ]
}
CSV_OK=0
if retrieve_from "$FIXED_PORTAL"; then
    CSV_OK=1; say "frametimeline.csv récupéré depuis le dossier fixe $FIXED_PORTAL"
else
    say "frametimeline.csv absent/vide dans le dossier fixe — découverte des dossiers horodatés"
    # garder le ps3base.log racine déjà récupéré si le repli n'en trouve pas
    [ -s "$OUT/ps3base.log" ] && cp "$OUT/ps3base.log" "$OUT/ps3base.log.root" || true
    for parent in '\LocalState\session' '\LocalState\sessions'; do
        [ "$CSV_OK" = 1 ] && break
        while IFS=$'\t' read -r dname _; do
            [ -n "${dname:-}" ] || continue
            grep -qxF "$dname" <(cut -f1 "$OUT/dirs-before.txt" 2>/dev/null) && continue
            say "candidat découvert: $parent\\$dname"
            if retrieve_from "$parent\\$dname"; then CSV_OK=1; break; fi
        done < <(list_dir "$parent" | sort -r)
    done
    if [ -s "$OUT/ps3base.log.root" ] && ! grep -qa 'build:' "$OUT/ps3base.log" 2>/dev/null; then
        cp "$OUT/ps3base.log.root" "$OUT/ps3base.log"
    fi
    rm -f "$OUT/ps3base.log.root"
fi
if [ "$CSV_OK" = 1 ]; then
    say "frametimeline.csv $(stat -c %s "$OUT/frametimeline.csv") octets, $(wc -l < "$OUT/frametimeline.csv") lignes"
else
    say "WARNING frametimeline.csv introuvable (fixe et découverte) — validation post-session refusera (INVALIDE)"
fi
[ -s "$OUT/frames.bin" ] || say "WARNING frames.bin absent/vide (témoin seulement)"

# ---- suppression des sentinelles, restauration A prouvée -------------------------
del_file sessionframes
say "sentinelle sessionframes supprimée de LocalState"
restore_ref || die "c36ba73b NON restaurée — ne pas relancer de session"
say "c36ba73b restaurée et prouvée (md5 relu en flux)"

# ---- contrôle final : plus aucun Grove, partage sur A ----------------------------
rows=$(grove_rows) || die "liste des processus illisible en fin de session"
[ -z "$rows" ] || die "Grove encore listé en fin de session: $rows"
say "aucun Grove.exe en fin de session"
share_md5 || die "relecture finale du partage impossible"
[ "$SHARE_MD5" = "$A_MD5" ] || die "partage final md5=$SHARE_MD5 != c36ba73b (restauration rejouée par le trap)"
say "partage final: c36ba73b prouvée (md5=$SHARE_MD5)"

# ---- validation post-session (csv non vide, build-id, sentinelle armée) ----------
say "validation post-session sur $OUT (rejouable : --validate-only $OUT)"
validate_frames "$OUT" | tee -a "$LOG"
vrc=${PIPESTATUS[0]:-0}
if [ "$vrc" = 0 ]; then
    RESULT="validation=valide build=$(build_id_of "$OUT/ps3base.log") draws=${D:-?} flips=${F:-?}"
    say "VALIDATION: VALIDE — timeline récupérée et exploitable"
    exit 0
fi
RESULT="validation=invalide build=$(build_id_of "$OUT/ps3base.log") dll_md5=$FRAMES_MD5"
alarm "VALIDATION: INVALIDE — voir $OUT/validation.txt (mesure à refaire, pas un résultat neutre)"
exit 4
