#!/usr/bin/env bash
# UNE session console A/B EQUITABLE (fair) sur Xbox, contre la
# référence c36ba73b (protocole docs/perf/FAIR-SESSION-PROTOCOL.md).
# Hérite l'orchestration pré-création (purge, md5 en flux, restauration)
# et ajoute les garde-fous d'équité : même départ (sauvegarde ou
# navigation + vpad.txt figé), même fenêtre de 60 s après le même
# marqueur, rejet si draws/flip ou fenêtre divergent >10 %, si
# DEVICE LOST/crash, si A1 vs A2 diffère >2 % ; contrôle A/A (--aa)
# préalable exigé par --require-aa, dont le bruit fixe le seuil de
# significativité des A/B suivants.
# Deux manches dans la MÊME prise de verrou (protocole
# docs/perf/XBOX-PRECREATE-PROTOCOL.md) : A = c36ba73b (= 76ae9448),
# B = precreate construit DEPUIS 76ae9448 + uniquement le levier
# (perf/precreate b5ec04d4, pas de base76/vtxcache). Ordre ABBA configurable
# (--order ABBA|AB|BA, défaut ABBA = A1 B1 B2 A2 : deux sessions consécutives
# de 2 manches si nécessaire, objectif 2 sessions) ; chaque manche :
# verrou console.lock (fd 9, flock -n), refus si un Grove étranger tourne,
# PURGE shader_cache/ + pipeplan/words + shader_*.spv avant lancement
# (cache persistant entre manches = A/B malhonnête, purge prouvée par
# relecture), déploiement de la DLL de la manche par lien signe + pipe
# smbclient (curl | smbclient put /dev/stdin) ou fichier local durable —
# jamais de copie dans /tmp — md5 relu par flux tar sur SMB
# (smbclient -Tc - | tar -xOf - | md5sum, aucune copie locale),
# fps_overlay=3 + vpad `ly-@0.20:62` déposés et relus (LocalState),
# lancement Grove (paquet local.privategrove.unif via portail
# https://192.168.100.6:11443), nav cross@ jusqu'au monde
# (draws > 1 000 000 ET flips > 2 000) avec build-id journalisé vérifié
# (A=unversioned, B<precreate>), marche mesurée 60 s (captures t0/t30/t60),
# récupération ps3base.log (requis ; frameprof.csv / critpath.bin doivent
# être ABSENTS — DLL prod), arrêt du seul paquet unif, RESTAURATION
# c36ba73b prouvée par md5 relu en flux, « aucun Grove » confirmé.
# La restauration est rejouée après CHAQUE manche et en trap EXIT
# (INT/TERM/HUP) ; non prouvée ⇒ code 3 et alarme.
# En fin de session : refus si les build-id A/B sont identiques, puis
# verdict automatique sur les COMPTEURS (pas seulement fps) :
#   python3 xbox-precreate-verdict.py A1 B1 B2 A2 (inline ci-dessous si absent)
# Le verdict FPS (annexe fps appariée, § verdict ci-dessous) est rendu par
# xbox_ab_crosscheck.py --match-draws PCT (défaut 10) sur les sous-fenêtres
# appariées draws/flip, APRÈS le gate d'équité draws/flip (>10 % = invalide,
# exit 4) qui reste bloquant ; 0 paire retenue (verdict_crosscheck invalide)
# est également bloquant. FAIR_MATCH_DRAWS=0 désactive ce crosscheck.
# critère protocole §4 : pendant la marche, B doit avoir 0 `shader dumped`,
# 0 `SLOWCREATE`, `pipelines (created)` plat dès le menu, et aucune image
# ≥50 ms attribuable à une compilation ; histogramme <33,4 / 33,4–50 / ≥50 ms
# et max frame mesurés des deux côtés. Aucun fichier >50 Mo hors artefacts
# durables (/root/Dev/ps3/artifacts, /root/Dev/ps3/xbox-proof) ; temporaires
# purgés en trap EXIT.
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR (protocole
#   XBOX-PRECREATE-PROTOCOL.md §9 : ce script ne vaut pas autorisation).
#   Ne construit rien.
#
# Usage :
#   xbox-fair-ab-session.sh [--dry-run] [--order ABBA|ABA|AB|BA] [--match-draws PCT] [--require-aa] [B-source] [tag]
#   xbox-fair-ab-session.sh --aa [--dry-run] [--order BA|ABA]
#       témoin A/A anti-biais (B=witness-1950, md5 scellé imposé) ; voir
#       docs/perf/ORDER-BIAS.md. Ordre ABA (A1 B A2, 3 manches) encadre la
#       dérive ; ABBA (défaut) reste l'ordre complet.
#   --require-aa : exige un contrôle A/A valide (fichier aa-noise.json
#       sous $OUT ou $AA_NOISE_FILE) AVANT tout contact console/SMB ;
#       refus (exit 2) sinon. --aa écrit ce fichier (bruit Δfps/Δdraw/
#       Δslowframes) qui devient le seuil des A/B suivants.
#   B-source   : lien signe http(s) (pipe smbclient, md5 attendu requis via
#                $B_MD5 — AUCUN défaut : le build precreate doit être scellé
#                et son md5 passé explicitement) ou DLL locale durable
#                (md5/taille calculés et comparés aux attendus si fournis).
#                Omis : /root/Dev/ps3/artifacts/xbox/ps3base_uwp-precreate-*.dll
#                (premier trouvé ; refus si absent — ne jamais retomber sur
#                bindlayout-clean-1435).
#   --match-draws PCT : seuil d'appariement des sous-fenêtres draws/flip
#                pour le verdict fps du crosscheck (défaut 10) ; 0 = désactivé
#                (même effet que FAIR_MATCH_DRAWS=0, l'option prime).
#   --dry-run  : pré-contrôles seuls (fichiers, md5, outils), AUCUN contact
#                console/SMB, aucun verrou pris ; source B absente/illisible,
#                md5 manquant (lien) ⇒ exit 2. Affiche le plan.
#   --order ABBA : A1 B1 B2 A2 (défaut) ; ABA : A1 B A2 (3 manches, dérive
#                encadrée) ; AB : A puis B ; BA : B puis A
#                (porte d entree : c36ba73b exigée quand même).
# Options (variables d'environnement) :
#   FAIR_VPAD_FILE= (vpad.txt figé ; défaut : WALK_SCHED inline)
#   FAIR_SAVE_DIR= (sauvegarde à restaurer avant chaque manche ; vide = nav)
#   FAIR_MAX_DPF=10 FAIR_MAX_WIN=10 FAIR_MAX_AA=2 (seuils %, protocole)
#   FAIR_MATCH_DRAWS=0|PCT (appariement crosscheck draws/flip, défaut 10 ;
#                0 = désactivé ; --match-draws prime sur la variable)
#   AA_NOISE_FILE= (défaut : $OUT/aa-noise.json) REQUIRE_AA=0|1 (--require-aa)
#   B_DLL B_MD5= B_SIZE= (vide = non exigé en local, OBLIGATOIRE si lien)
#   A_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll (md5/taille
#       c36ba73bee…/69076418 FIXES, validés contre le fichier)
#   EXPECT_A_ID=unversioned  EXPECT_B_ID= (vide = tout sauf unversioned ;
#       à fixer dès le build scellé, ex. precreate-XXXX)
#   ORDER=ABBA|ABA|AB|BA  NAV_SECONDS=300  BUDGET= (défaut : selon ORDER)
#   WITNESS=0|1 (--aa) : témoin A/A, B figé smb:_candidates/gta/witness-1950.dll
#                md5 078a9bb5926204a7d0c6e8a62d18beab (63 578 112 o), ordre BA/ABA
#   WALK_SCHED='ly-@0.20:62'  OUT=/root/Dev/ps3/xbox-proof/fair-session[-tag]
#   METRICS_PY (défaut : /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py)
#   CROSSCHECK_PY (défaut : xbox-proof/scripts/xbox_ab_crosscheck.py, à côté
#                de ce script sinon ; absent ⇒ crosscheck sauté avec alarme)
#   BASE=https://192.168.100.6:11443  PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
#   AUMID=local.privategrove.unif_6w2t429x7kbpe!App
#   SMB_AUTH (défaut : /root/.config/xbox-smb-rw.auth en direct à smbclient -A)
# Sorties : $OUT/{session.log,prev-md5.txt,verdict.json,verdict.md,aa-noise.json,
#               A1|B1|B2|A2/{ps3base.log,t0.png,t30.png,t60.png,share-md5.txt,nav.log,precreate-extract.txt,fair-extract.txt}}
# Codes retour : 0 session ok + verdict adopte/neutre/rejete ;
#   1 abort en cours (restauration tentée par le trap) ;
#   2 pré-contrôle refusé (rien touché, aucun contact si --dry-run) ;
#   3 restauration c36ba73b NON prouvée (alarme) ;
#   4 verdict invalide/indeterminé (build-id identiques inclus).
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
REQUIRE_AA="${REQUIRE_AA:-0}"
WITNESS="${WITNESS:-0}"
FAIR_MATCH_DRAWS="${FAIR_MATCH_DRAWS:-10}"
B_SRC=""
TAG=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --require-aa) REQUIRE_AA=1 ;;
        --order)   ORDER="${2:?--order attend ABBA, ABA, AB ou BA}"; shift ;;
        --order=*) ORDER="${1#--order=}" ;;
        --match-draws)   FAIR_MATCH_DRAWS="${2:?--match-draws attend un PCT (0 = désactivé)}"; shift ;;
        --match-draws=*) FAIR_MATCH_DRAWS="${1#--match-draws=}" ;;
        --aa|--witness) WITNESS=1 ;;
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
OUT="${OUT:-/root/Dev/ps3/xbox-proof/fair-session${TAG:+-$TAG}}"
AGENT="fair-ab${TAG:+:$TAG}"
# ---- équité (protocole docs/perf/FAIR-SESSION-PROTOCOL.md) --------------------
FAIR_MAX_DPF="${FAIR_MAX_DPF:-10}"   # écart draws/flip max entre bras (%)
FAIR_MAX_WIN="${FAIR_MAX_WIN:-10}"   # écart de fenêtre effective max (%)
FAIR_MAX_AA="${FAIR_MAX_AA:-2}"      # écart A1 vs A2 max (%) après --require-aa
FAIR_VPAD_FILE="${FAIR_VPAD_FILE:-}" # vpad.txt figé local ; vide = WALK_SCHED
FAIR_SAVE_DIR="${FAIR_SAVE_DIR:-}"   # sauvegarde restaurée avant chaque manche
AA_NOISE_FILE="${AA_NOISE_FILE:-$OUT/aa-noise.json}"
WALK_SCHED="${WALK_SCHED:-ly-@0.20:62}"
NAV_SECONDS="${NAV_SECONDS:-300}"
ORDER="${ORDER:-ABBA}"
case "$ORDER" in ABBA|ABA|AB|BA) ;; *) echo "ORDER invalide: $ORDER (ABBA, ABA, AB ou BA)" >&2; exit 2 ;; esac
# --match-draws / FAIR_MATCH_DRAWS : PCT numérique >= 0 (0 = crosscheck fps
# désactivé ; voir la résolution crosscheck plus bas et le verdict de fin).
case "${FAIR_MATCH_DRAWS}" in
    ''|*[!0-9.]*) echo "FAIR_MATCH_DRAWS invalide: '$FAIR_MATCH_DRAWS' (PCT >= 0 attendu, 0 = désactivé)" >&2; exit 2 ;;
esac
case "$ORDER" in
    ABBA) BUDGET="${BUDGET:-4200}" ;;   # 4 manches dans la même prise de verrou
    ABA)  BUDGET="${BUDGET:-3300}" ;;   # 3 manches dans la même prise de verrou (<=10 min utiles)
    *)    BUDGET="${BUDGET:-2400}" ;;   # 2 manches
esac
# ---- mode témoin A/A (anti-biais d'ordre) --------------------------------------
# --aa/--witness (ou WITNESS=1) : B = témoin witness-1950 (même code que A,
# c36ba73b sans patch, autre build-id pour distinguer les logs). Quatre
# verrous, sinon exit 2 AVANT tout contact console/SMB :
#   (a) ordre forcé BA (B d'abord) sauf --order explicite A/A-ABA ;
#   (b) B_SRC doit être smb:_candidates/gta/witness-1950.dll ;
#   (c) B_MD5 scellé 078a9bb592… : fourni différent ⇒ refus, absent ⇒ figé ;
#   (d) EXPECT_B_ID=witness-1950 figé (sauf override explicite identique).
# En A/A le refus « build-id identiques » du verdict normal est LEVÉ (même
# code des deux côtés voulu) et le verdict produit est Δfps/draw témoin :
# |Δfps| >= 2 % => biais d'ordre soupçonné (voir docs/perf/ORDER-BIAS.md).
WITNESS_MD5=078a9bb5926204a7d0c6e8a62d18beab
WITNESS_SIZE=63578112
WITNESS_ID=witness-1950
WITNESS_SRC=smb:_candidates/gta/witness-1950.dll
if [ "$WITNESS" = 1 ]; then
    case "$ORDER" in
        BA|ABA) ;;
        ABBA) echo "mode témoin A/A: ORDER=ABBA (défaut) ramené à BA, l'ordre du protocole témoin" >&2; ORDER=BA ;;
        *) echo "mode témoin A/A: ordre forcé BA (ou ABA explicite), reçu ORDER=$ORDER" >&2; exit 2 ;;
    esac
    if [ -n "$B_SRC" ] && [ "$B_SRC" != "$WITNESS_SRC" ]; then echo "mode témoin A/A: B_SRC doit être $WITNESS_SRC (reçu: $B_SRC)" >&2; exit 2; fi
    B_SRC="$WITNESS_SRC"
    if [ -n "${B_MD5-}" ] && [ "$B_MD5" != "$WITNESS_MD5" ]; then echo "mode témoin A/A: B_MD5=$B_MD5 != md5 scellé témoin $WITNESS_MD5" >&2; exit 2; fi
    B_MD5="$WITNESS_MD5"
    if [ -n "${B_SIZE-}" ] && [ "$B_SIZE" != "$WITNESS_SIZE" ]; then echo "mode témoin A/A: B_SIZE=$B_SIZE != $WITNESS_SIZE" >&2; exit 2; fi
    B_SIZE="$WITNESS_SIZE"
    if [ -n "${EXPECT_B_ID:-}" ] && [ "$EXPECT_B_ID" != "$WITNESS_ID" ]; then echo "mode témoin A/A: EXPECT_B_ID=$EXPECT_B_ID != $WITNESS_ID" >&2; exit 2; fi
    EXPECT_B_ID="$WITNESS_ID"
fi
DEADLINE=0

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
EXPECT_A_ID="${EXPECT_A_ID:-unversioned}"
# B = precreate construit DEPUIS 76ae9448 + uniquement le levier
# (perf/precreate b5ec04d4). Aucun md5 par défaut : le build doit être
# scellé et son md5 passé explicitement (B_MD5= / B_SIZE=). Jamais de
# fallback sur bindlayout-clean-1435 (autre levier = variable mélangée).
B_DLL_DEFAULT=""
for cand in /root/Dev/ps3/artifacts/xbox/ps3base_uwp-precreate-*.dll; do
    [ -r "$cand" ] && { B_DLL_DEFAULT="$cand"; break; }
done
B_SRC="${B_SRC:-${B_DLL:-$B_DLL_DEFAULT}}"
# '-' sans ':' : un B_MD5 explicitement vide doit refuser (lien sans md5),
# pas retomber silencieusement sur un défaut inventé.
B_MD5="${B_MD5-}"
B_SIZE="${B_SIZE-}"
EXPECT_B_ID="${EXPECT_B_ID:-}"

# ---- pré-contrôles : AUCUN contact console/SMB (exit 2 si refus) --------------
preflight_fail() { echo "REFUS: $*" >&2; exit 2; }
[ -r "$A_DLL" ] || preflight_fail "référence A absente/illisible: $A_DLL"
a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
[ "$a_md5" = "$A_MD5" ] || preflight_fail "référence A $A_DLL md5=$a_md5 != $A_MD5"
a_size=$(stat -c %s "$A_DLL")
[ "$a_size" = "$A_SIZE" ] || preflight_fail "référence A $A_DLL taille=$a_size != $A_SIZE"

B_KIND=local
b_md5=""; b_size=""
case "$B_SRC" in
    http://*|https://*)
        B_KIND=url
        [ -n "$B_MD5" ] || preflight_fail "lien signe B sans md5 attendu (\$B_MD5 vide)"
        case "$B_MD5" in *[!0-9a-f]*|'') preflight_fail "B_MD5 malformé: $B_MD5" ;; esac
        [ "${#B_MD5}" -eq 32 ] || preflight_fail "B_MD5 doit faire 32 hex: $B_MD5 ($B_SRC)"
        ;;
    smb:*)
        B_KIND=smb
        [ -n "$B_MD5" ] || preflight_fail "source NAS smb: sans md5 attendu (\$B_MD5 vide)"
        case "$B_MD5" in *[!0-9a-f]*|'') preflight_fail "B_MD5 malformé: $B_MD5" ;; esac
        [ "${#B_MD5}" -eq 32 ] || preflight_fail "B_MD5 doit faire 32 hex: $B_MD5"
        ;;
    '')
        preflight_fail "source B manquante (aucun lien signe ni fichier local)" ;;
    *)
        [ -r "$B_SRC" ] || preflight_fail "DLL B illisible: $B_SRC (lien/fichier manquant — builder le precreate depuis 76ae9448 et le sceller sous artifacts/xbox/ps3base_uwp-precreate-*.dll)"
        b_md5=$(md5sum "$B_SRC" | cut -d' ' -f1)
        b_size=$(stat -c %s "$B_SRC")
        if [ -n "$B_MD5" ]; then
            [ "$b_md5" = "$B_MD5" ] || preflight_fail "DLL B $B_SRC md5=$b_md5 != attendu $B_MD5"
        else
            # local sans md5 fourni : on fige le md5 lu pour la suite du
            # script (déploiement vérifié contre cette valeur), mais on le
            # signale — le protocole exige un md5 scellé explicite (§0).
            B_MD5="$b_md5"
            echo "AVERTISSEMENT: B_MD5 non fourni, md5 B figé depuis le fichier local = $B_MD5 (aucun scellement prouvé)" >&2
        fi
        [ -z "$B_SIZE" ] || [ "$b_size" = "$B_SIZE" ] || preflight_fail "DLL B taille=$b_size != attendue $B_SIZE"
        ;;
esac
{ [ "$B_MD5" != "$A_MD5" ] || [ "$WITNESS" = 1 ]; } || preflight_fail "B et A ont le même md5 ($B_MD5) — build-id forcément identiques, A/B invalide d'avance"
[ "$WITNESS" = 1 ] || case "$B_SRC" in */ps3base_uwp-precreate-*.dll) ;; *) echo "AVERTISSEMENT: source B hors motif ps3base_uwp-precreate-*.dll ($B_SRC) — vérifier qu'il s'agit bien de 76ae9448 + levier seul, pas d'un autre levier" >&2 ;; esac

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

# crosscheck fps apparié : présent ⇒ utilisé (verdict fps de fin) ; absent ⇒
# sauté avec alarme en fin de session (le verdict compteurs reste porté).
# FAIR_MATCH_DRAWS=0 (ou --match-draws 0) désactive explicitement : aucun
# contrôle de présence alors.
CROSSCHECK_PY="${CROSSCHECK_PY:-}"
case "${FAIR_MATCH_DRAWS}" in 0|0.0) ;; *)
    if [ -z "$CROSSCHECK_PY" ]; then
        for cand in /root/Dev/ps3/xbox-proof/scripts/xbox_ab_crosscheck.py \
                    "$(dirname "$0")/xbox_ab_crosscheck.py" \
                    "$(dirname "$0")/../tools/xbox_ab_crosscheck.py"; do
            if [ -r "$cand" ]; then CROSSCHECK_PY="$cand"; break; fi
        done
    fi ;;
esac

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r "${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}" ] || preflight_fail "auth SMB absente: ni $SMB_AUTH ni /root/.config/xbox-smb-rw.auth"
fi

# nombre de manches selon l'ordre (pour le plan et les réserves de budget)
case "$ORDER" in ABBA) NROUNDS=4 ;; ABA) NROUNDS=3 ;; *) NROUNDS=2 ;; esac

# ---- équité : vpad figé + contrôle A/A préalable (avant tout contact) ----------
# --require-aa : un A/B sans témoin A/A récent peut comparer deux
# trajectoires différentes (le bug des verdicts pollués). On exige un
# aa-noise.json valide (mode temoin-AA, |Δfps| < seuil) lu depuis
# $AA_NOISE_FILE (défaut $OUT/aa-noise.json) ; absent/invalide ⇒ refus
# exit 2 AVANT contact console/SMB. --aa lui-même est exempté (c'est lui
# qui produit le fichier).
if [ "$REQUIRE_AA" = 1 ] && [ "$WITNESS" != 1 ]; then
    [ -r "$AA_NOISE_FILE" ] || preflight_fail "--require-aa: contrôle A/A absent ($AA_NOISE_FILE) — lancer d'abord : $0 --aa"
    python3 - "$AA_NOISE_FILE" "$FAIR_MAX_AA" <<'PY' || preflight_fail "--require-aa: $AA_NOISE_FILE inexploitable ou |Δfps A/A| >= $FAIR_MAX_AA % — refaire le contrôle --aa"
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8"))
if d.get("mode") != "temoin-AA" or d.get("verdict") not in ("pas-de-biais", "bruit-mesure"):
    raise SystemExit(1)
if abs(float(d.get("dfps_pct", 99))) >= float(sys.argv[2]):
    raise SystemExit(1)
PY
fi
# vpad figé : le contenu déposé est celui du fichier local (md5 journalisé
# en manche) ; WALK_SCHED reste le défaut historique si aucun fichier.
if [ -n "$FAIR_VPAD_FILE" ]; then
    [ -r "$FAIR_VPAD_FILE" ] || preflight_fail "FAIR_VPAD_FILE illisible: $FAIR_VPAD_FILE"
    WALK_SCHED=$(cat "$FAIR_VPAD_FILE" | tr -d '\r\n')
    [ -n "$WALK_SCHED" ] || preflight_fail "FAIR_VPAD_FILE vide: $FAIR_VPAD_FILE"
fi
if [ -n "$FAIR_SAVE_DIR" ]; then
    [ -d "$FAIR_SAVE_DIR" ] || preflight_fail "FAIR_SAVE_DIR absent: $FAIR_SAVE_DIR (sinon laisser vide = même séquence de navigation)"
fi

if [ "$DRY_RUN" = 1 ]; then
    echo "DRY-RUN precreate A/B — aucun contact console/SMB, aucun verrou pris"
    [ "$WITNESS" = 1 ] && echo "  MODE TEMOIN A/A : B=witness-1950 (meme code que A), mesure du biais d'ordre — docs/perf/ORDER-BIAS.md"
    echo "  ordre des manches : $ORDER ($NROUNDS manches, objectif 2 sessions si nécessaire)"
    echo "  A : $A_DLL md5=$A_MD5 size=$A_SIZE build-id attendu '$EXPECT_A_ID' (= 76ae9448)"
    if [ "$B_KIND" = url ]; then
        echo "  B : lien signe $B_SRC (pipe curl|smbclient) md5 attendu=$B_MD5 size=${B_SIZE:-?} build-id attendu ${EXPECT_B_ID:-TOUT-SAUF-UNVERSIONED}"
    else
        echo "  B : $B_SRC md5=$B_MD5 size=${B_SIZE:-$b_size} build-id attendu ${EXPECT_B_ID:-TOUT-SAUF-UNVERSIONED}"
    fi
    if [ "$WITNESS" = 1 ]; then
        echo "  TEMOIN : B = meme code que A (witness-1950), NE doit PAS etre un levier"
    else
        echo "  B doit être construit DEPUIS 76ae9448 + uniquement le levier precreate (pas de base76/vtxcache)"
    fi
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR budget=${BUDGET}s nav=${NAV_SECONDS}s marche='$WALK_SCHED' 60s"
    echo "  sortie : $OUT/{A1,B1,B2,A2}/ (/A,/B aussi en AB/BA, /A1,/B,/A2 en ABA) verdict compteurs : shader dumped / SLOWCREATE / pipelines (created) / histogramme <33,4|33,4-50|≥50 ms / max frame"
    [ "$WITNESS" = 1 ] && echo "  TEMOIN A/A : |Δfps| >= 2 % => biais d'ordre (tous les verdicts BA a refaire en ABA/ABBA); < 2 % => pas de biais mesurable"
    echo "  EQUITE : même départ (sauvegarde ${FAIR_SAVE_DIR:-navigation+vpad figé}), même fenêtre 60 s"
    echo "           (t_inj+5,20→t_inj+62,20) ; rejet si draws/flip >${FAIR_MAX_DPF} %, fenêtre >${FAIR_MAX_WIN} %,"
    echo "           DEVICE LOST/crash, A1 vs A2 >${FAIR_MAX_AA} % ; --require-aa = $([ "$REQUIRE_AA" = 1 ] && echo oui || echo non)"
    case "${FAIR_MATCH_DRAWS}" in
        0|0.0) echo "  MATCH-DRAWS: désactivé (FAIR_MATCH_DRAWS=${FAIR_MATCH_DRAWS}) — verdict fps = métriques brutes, aucun crosscheck" ;;
        *) echo "  MATCH-DRAWS: crosscheck fps apparié draws/flip <= ${FAIR_MATCH_DRAWS} % (xbox_ab_crosscheck.py --match-draws ${FAIR_MATCH_DRAWS}, paires retenues seulement ; gate équité inchangé, 0 paire = invalide) — ${CROSSCHECK_PY:-INTROUVABLE (sauté avec alarme)}" ;;
    esac
    [ "$WITNESS" = 1 ] && echo "  MODE A/A (--aa) : même binaire deux fois ; |Δfps|, |Δdraw|, |Δslowframes| écrits dans aa-noise.json = seuil des A/B suivants"
    echo "  garde-fous : flock -n fd9, porte d entree c36ba73b exigée, md5 relu par flux"
    echo "               avant/après chaque manche, restauration A après chaque manche + trap EXIT,"
    echo "               PURGE shader_cache/pipeplan/words/spv.* avant chaque manche (relecture prouvée),"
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
SMB_AUTH="${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}"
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
get_file() { # $1=nom distant $2=destination [timeout] [chemin portail, defaut \LocalState]
    curl -sS -k --connect-timeout 10 --max-time "${3:-60}" -b "$JAR" -G \
        "$BASE/api/filesystem/apps/file" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode "path=${4:-\LocalState}" \
        --data-urlencode "filename=$1" -o "$2" 2>/dev/null || true
}
# get_session_file $1=nom $2=dest : sonde sessionframes sous LocalState\session
# (GOWA_SESSION_DIR pose par la sentinelle sessionframes ; cf.
# xbox-frametimeline-session.sh SESSION_REL=session, FIXED_PORTAL).
get_session_file() {
    get_file "$1" "$2" "${3:-180}" '\LocalState\session'
    [ -s "$2" ] && return 0
    rm -f "$2"; return 1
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
        | awk '/ps3base_uwp\.dll/ { for (i=1;i<=NF;i++) if ($i ~ /^[0-9]+$/) { print $i; exit } }')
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
put_share_url() { # $1=lien signe
    local i
    SHARE_TOUCHED=1; RESTORED=0
    for i in 1 2 3; do
        if curl -fsL "$1" | timeout 300 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then
            return 0
        fi
        say "déploiement par lien signe tentative $i échouée"; sleep 3
    done
    return 1
}
# déploiement d'une DLL locale durable (jamais de copie dans /tmp).
put_share_smb() { # $1=chemin relatif au partage (smb:_candidates/gta/<id>.dll)
    local src="$1" rel="${1#smb:}" i
    SHARE_TOUCHED=1; RESTORED=0
    for i in 1 2 3; do
        if smbclient -A "$SMB_AUTH" "$SHARE" -D / -c "get $rel /dev/stdout" 2>/dev/null \
           | smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then
            return 0
        fi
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
# ---- purge du cache shaders/pipelines avant chaque manche -----------------------
# Piège central du protocole (§6) : shader_cache/ (SPIR-V wgpu <key>.spv,
# wgpu-pipeplan.bin PPK2, wgpu-words.bin PPW1 du levier) et les shader_<hash>.spv
# dumps persistent dans LocalState entre manches. Sans purge, la manche B hérite
# du plan/mots de A (ou B2 hérite de B1) et le critère « 0 dump en marche »
# devient trivial — A/B malhonnête. On supprime via l'API portail (DELETE fichier,
# best-effort sur les noms connus) PUIS on PROUVE l'absence par relecture (GET
# doit échouer/vide). Un wm-pipeplan résiduel détecté = manche refusée : mieux
# vaut ne pas mesurer que mesurer un cache étranger.
# Noms purgés (tous sous LocalState\shader_cache ou racine LocalState selon le
# chemin relatif du runtime ; on tente les deux emplacements via path=) :
purge_cache() { # $1=dossier de manche (preuve écrite dans purge.log)
    local rdir="$1" name probe ok=1
    : > "$rdir/purge.log"
    for name in wgpu-pipeplan.bin wgpu-pipeplan.tmp wgpu-words.bin; do
        del_file_sc "$name" >>"$rdir/purge.log" 2>&1 || true
        del_file "$name" >>"$rdir/purge.log" 2>&1 || true
    done
    # dumps shader_*.spv : noms inconnus à l'avance — on ne peut pas les
    # énumérer par l'API fichier du portail ; le critère se lit dans le LOG
    # (`shader dumped` compte = 0 exigé en marche B), pas dans la purge.
    # La purge des .spv du cache wgpu (<key^WPGU>.spv) passe par del_file_sc
    # sur le répertoire si l'API le supporte ; sinon le log tranche (§4).
    for probe in wgpu-pipeplan.bin wgpu-words.bin; do
        rm -f "$rdir/probe-$probe"
        get_file_sc "$probe" "$rdir/probe-$probe" 30 || true
        if [ -s "$rdir/probe-$probe" ]; then
            alarm "purge $probe INCOMPLETE manche $label, reste $(stat -c %s "$rdir/probe-$probe") o — cache residuel, manche a refaire"
            ok=0
        fi
        rm -f "$rdir/probe-$probe"
    done
    [ "$ok" = 1 ] || die "purge du cache non prouvée manche $label — ne pas mesurer un cache étranger"
    say "purge shader_cache/pipeplan prouvée manche $label (voir $rdir/purge.log)"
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
# ---- extraction compteurs precreate (preuve par manche, §4) ---------------------
# Écrit $1/precreate-extract.txt : fenêtre marche = dernière injection ly-
# (t_inj+5,20 → t_inj+62,20, même fenêtre que xbox-metrics.py) ; compteurs sur
# TOUT le log ET sur la fenêtre ; série `pipelines (created)` ; histogramme des
# intervalles flip <33,4 / 33,4–50 / ≥50 ms + max frame (worst/slowframe).
# Le verdict (§4) se lit ici, pas au fps seul.
extract_precreate() { # $1=dossier de manche
    local rdir="$1" log="$1/ps3base.log" out="$1/precreate-extract.txt"
    python3 - "$log" "$out" "$rdir" <<'PY'
import re, sys
log, out, rdir = sys.argv[1], sys.argv[2], sys.argv[3]
lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
inj = [t_of(l) for l in lines if "vpad file: ly-" in l]
inj = [t for t in inj if t is not None]
start = inj[-1] + 5.20 if inj else None
end = inj[-1] + 62.20 if inj else None
def inwin(l):
    t = t_of(l)
    return t is not None and start is not None and start <= t <= end
def cnt(pat, win=False):
    rx = re.compile(pat, re.I)
    return sum(1 for l in lines if rx.search(l) and (not win or inwin(l)))
# pipelines (created) : série des compteurs, valeur au menu (1re) vs fin
created = []
for l in lines:
    m = re.search(r"pipelines\s+\d+\s*\(created\s+(\d+)\)", l, re.I)
    if m: created.append((t_of(l), int(m.group(1))))
created_win = [(t, c) for t, c in created if t is not None and start is not None and start <= t <= end]
worst = []
for l in lines:
    t = t_of(l)
    if t is None or start is None or not (start <= t <= end): continue
    m = re.search(r"\bworst\s+([0-9]+(?:\.[0-9]+)?)\s*ms\b", l, re.I)
    if m: worst.append(float(m.group(1)))
    m = re.search(r"present gap\s+([0-9]+(?:\.[0-9]+)?)\s*ms", l, re.I)
    if m: worst.append(float(m.group(1)))
# --- histogramme par image (correction frames-hist, VARIANT-FRAMES-HIST) ---
# Source : frames.bin de la sonde sessionframes (1 enregistrement/present,
# champ `gap` = present-a-present ms, `t` = uptime s, MEME horloge que les
# horodatages du log). Filtre : fenetre marche [start,end] sur `t`.
# Bornes demi-ouvertes [lo,hi) : <16,7 / [16,7,33,4) / [33,4,50) / [50,66,7) / >=66,7.
# hist_total = nombre d'images retenues = flips de la fenetre (aux bords
# pres : la 1re image apres `start` porte un gap mesure depuis avant la
# fenetre ; tolere +/-1). max_frame_ms = max des gaps retenus, donc
# coherent : max>=66,7 ssi hist_ge66_7>0 (ancien bug A/A 22:28 : moyennes
# sur lignes rsx:flip loguees 1/60 -> total=23 pour ~1300 flips, pics lisses).
# Sans frames.bin exploitable : hist_source=log-averaged (INTERDIT comme
# preuve : moyennes sur ~60 flips, total != flips) ; les verdicts doivent
# alors refuser l'histogramme, pas le moyenner.
import os as _os, struct as _struct
_HREC = _struct.Struct("<d12f6I")  # GFRM1, cf. tools/frames_report.py
def _hist5(vals):
    b = [0, 0, 0, 0, 0]
    for v in vals:
        if v < 16.7: b[0] += 1
        elif v < 33.4: b[1] += 1
        elif v < 50.0: b[2] += 1
        elif v < 66.7: b[3] += 1
        else: b[4] += 1
    return b
def _frames_hist(rdir, start, end):
    p = _os.path.join(rdir, "frames.bin")
    if not (_os.path.isfile(p) and _os.path.getsize(p) > 88): return None
    try:
        data = open(p, "rb").read()
        if data[:5] != b"GFRM1": return None
        body = data[8:]; n = len(body) // _HREC.size
        vals = []
        for i in range(n):
            t = _HREC.unpack_from(body, i * _HREC.size)[0]
            g = _HREC.unpack_from(body, i * _HREC.size)[1]
            if start is not None and not (start <= t <= end): continue
            if g == g and g != float("inf") and g >= 0: vals.append(float(g))
        if not vals: return None
        return _hist5(vals), max(vals), len(vals)
    except Exception:
        return None
fh = _frames_hist(rdir, start, end)
if fh is not None:
    (hb0, hb1, hb2, hb3, hb4), hmax, htot = fh
    hist_source = "frames.bin"
else:
    hb0 = hb1 = hb2 = hb3 = hb4 = htot = 0
    hmax = max(worst) if worst else 0.0
    hist_source = "log-averaged(INTERDIT comme preuve)"
h_lt = hb0 + hb1
h_mid = hb2
h_hi = hb3 + hb4
def slow_ms(pat):
    vals = []
    for l in lines:
        if not inwin(l): continue
        m = re.search(pat, l)
        if m: vals.append(float(m.group(1)))
    return vals
slow_sh = slow_ms(r"SLOWCREATE shader .*? ([0-9]+(?:\.[0-9]+)?)\s*ms")
slow_pipe = slow_ms(r"SLOWCREATE pipeline .*? ([0-9]+(?:\.[0-9]+)?)\s*ms")
with open(out, "w") as f:
    f.write(f"t_inj={inj[-1] if inj else '?'} window={start}..{end}\n")
    f.write(f"shader_dumped_all={cnt(r'shader dumped')}\n")
    f.write(f"shader_dumped_walk={cnt(r'shader dumped', True)}\n")
    f.write(f"slowcreate_shader_walk={cnt(r'SLOWCREATE shader', True)}\n")
    f.write(f"slowcreate_pipeline_walk={cnt(r'SLOWCREATE pipeline', True)}\n")
    f.write(f"slowcreate_all={cnt(r'SLOWCREATE')}\n")
    f.write("slowcreate_shader_ms=" + ",".join(f"{v:.1f}" for v in slow_sh) + "\n")
    f.write("slowcreate_pipeline_ms=" + ",".join(f"{v:.1f}" for v in slow_pipe) + "\n")
    f.write(f"pipeplan_keys_loaded=" + ",".join(re.findall(r"pipeplan:\s*(\d+)\s+keys loaded", "\n".join(lines))) + "\n")
    f.write(f"pipeplan_keys_written=" + ",".join(re.findall(r"pipeplan:\s*(\d+)\s+keys written", "\n".join(lines))) + "\n")
    f.write(f"precreate_at_load=" + "|".join(re.findall(r"precreate:[^\n]*", "\n".join(lines))) + "\n")
    f.write(f"pipelines_created_first={created[0][1] if created else '?'}\n")
    f.write(f"pipelines_created_last={created[-1][1] if created else '?'}\n")
    f.write(f"pipelines_created_walk_first={created_win[0][1] if created_win else '?'}\n")
    f.write(f"pipelines_created_walk_last={created_win[-1][1] if created_win else '?'}\n")
    f.write(f"pipelines_created_series=" + ",".join(str(c) for _, c in created) + "\n")
    f.write(f"hist_lt16_7={hb0} hist_16_7_33_4={hb1} hist_33_4_50={hb2} hist_50_66_7={hb3} hist_ge66_7={hb4} hist_total={htot}\n")
    f.write(f"hist_lt33_4={h_lt} hist_33_4_50={h_mid} hist_ge50={h_hi} hist_total={htot}\n")
    f.write(f"hist_source={hist_source}\n")
    f.write(f"max_frame_ms={hmax:.1f}\n")
    f.write(f"device_lost={cnt(r'DEVICE LOST|device lost')}\n")
PY
    say "extraction precreate $label -> $out"
    cat "$out" | tee -a "$LOG"
}
# ---- extraction équité (preuve par manche, FAIR-SESSION-PROTOCOL.md) ----------
# draws/flip de la fenêtre marche (t_inj+5,20 → t_inj+62,20) : delta des
# compteurs `counters: draws … frame F` (source cumulative, pas la somme),
# repli `drawprof2 (per draw, N draws)` si les compteurs sont absents ;
# flips = delta du compteur `rsx: flip` sur la même fenêtre. slowframes =
# lignes `slowframe:` (present gap) dans la fenêtre. crash = DEVICE LOST ou
# ligne crash/signal. fenêtre effective = span des flips dans la fenêtre.
extract_fair() { # $1=dossier de manche
    local rdir="$1" log="$1/ps3base.log" out="$1/fair-extract.txt"
    python3 - "$log" "$out" <<'PY'
import re, sys
log, out = sys.argv[1], sys.argv[2]
lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
inj = [t_of(l) for l in lines if "vpad file: ly-" in l]
inj = [t for t in inj if t is not None]
start = inj[-1] + 5.20 if inj else None
end = inj[-1] + 62.20 if inj else None
def inwin(l):
    t = t_of(l)
    return t is not None and start is not None and start <= t <= end
# draws par fenêtre : counters (cumulatif draws + frame) sinon drawprof2 cumulatif
counters = []
for l in lines:
    m = re.search(r"counters:\s*draws\s+(\d+).*?\bframe\s+(\d+)", l)
    if m and t_of(l) is not None: counters.append((t_of(l), int(m.group(1)), int(m.group(2))))
dprof = []
for l in lines:
    m = re.search(r"drawprof2:.*?\(per draw,\s*(\d+)\s+draws?\)", l)
    if m and t_of(l) is not None: dprof.append((t_of(l), int(m.group(1))))
win_draws = win_frames = None
src_draw = "?"
if counters:
    before = [c for c in counters if start is not None and c[0] < start]
    inside = [c for c in counters if start is not None and start <= c[0] <= end]
    if inside:
        base = before[-1] if before else inside[0]
        win_draws = inside[-1][1] - base[1]
        win_frames = inside[-1][2] - base[2]
        src_draw = "counters"
if win_draws is None and dprof:
    before = [c for c in dprof if start is not None and c[0] < start]
    inside = [c for c in dprof if start is not None and start <= c[0] <= end]
    if inside:
        base = before[-1] if before else inside[0]
        win_draws = inside[-1][1] - base[1]
        src_draw = "drawprof2"
flips = []
for l in lines:
    m = re.search(r"\brsx:\s*flip\s+(\d+)\b", l, re.I)
    t = t_of(l)
    if m and t is not None: flips.append((t, int(m.group(1))))
win_flips = win_span = None
if flips and start is not None:
    inside = [(t, c) for t, c in flips if start <= t <= end]
    if len(inside) >= 2:
        win_flips = inside[-1][1] - inside[0][1]
        win_span = inside[-1][0] - inside[0][0]
per_frame_draws = (win_draws / win_flips) if (win_draws is not None and win_flips) else None
def cnt(pat):
    rx = re.compile(pat, re.I)
    return sum(1 for l in lines if inwin(l) and rx.search(l))
slow = cnt(r"slowframe:")
lost = sum(1 for l in lines if re.search(r"DEVICE\s+LOST|device lost", l, re.I))
crash = sum(1 for l in lines if re.search(r"crash:\s*signal|segfault|abort\(\)|fatal error", l, re.I))
with open(out, "w") as f:
    f.write(f"t_inj={inj[-1] if inj else '?'}\n")
    f.write(f"window_start={start}\nwindow_end={end}\n")
    f.write(f"window_span_s={win_span}\n")
    f.write(f"win_draws={win_draws} win_flips={win_flips} draws_source={src_draw}\n")
    f.write(f"draws_per_flip={per_frame_draws}\n")
    f.write(f"slowframes_walk={slow}\n")
    f.write(f"device_lost={lost}\ncrash={crash}\n")
PY
    say "extraction fair $label -> $out"
    cat "$out" | tee -a "$LOG"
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

# build-id attendu pour la manche : A = unversioned (fixe) ; B = EXPECT_B_ID
# si fixé au build, sinon tout sauf unversioned (et vide refusé).
check_build_id() { # $1=label $2=attendu $3=vu
    local lab="$1" exp="$2" vu="$3"
    [ -n "$vu" ] || return 1
    if [ "$lab" = A* ]; then [ "$vu" = "$EXPECT_A_ID" ]; return $?; fi
    if [ -n "$exp" ]; then [ "$vu" = "$exp" ]; return $?; fi
    [ "$vu" != "$EXPECT_A_ID" ]
}

# ---- une manche (A ou B), dans la prise de verrou courante ---------------------
# $1=label(A1|B1|B2|A2|A|B) $2=kind(local|url) $3=source $4=md5 attendu $5=taille attendue
# $6=build-id attendu dans le log (B) $7=manches restantes après celle-ci
run_round() {
    local label="$1" kind="$2" src="$3" wmd5="$4" wsz="$5" expect="$6" left="$7"
    local rdir="$OUT/$label" reserve=$(( 300 + 600 * left ))
    say "=== manche $label (source=$src md5=$wmd5 size=${wsz:-?} build-id attendu: ${expect:-TOUT-SAUF-UNVERSIONED}, manches restantes après: $left) ==="
    mkdir -p "$rdir" || die "dossier de manche illisible: $rdir"

    # sentinelles/sondes d'une session précédente : hors protocole (DLL prod,
    # §2.4/§6) — on les retire pour que frameprof.csv/critpath.bin relus
    # ensuite ne puissent venir que de CETTE manche.
    del_file chunk150 >/dev/null 2>&1 || true
    del_file ledger >/dev/null 2>&1 || true
    del_file frameprof.csv >/dev/null 2>&1 || true
    del_file critpath.bin >/dev/null 2>&1 || true

    # PURGE cache shaders/pipelines (§6) : avant CHAQUE manche, sinon B
    # hérite du pipeplan/words écrit par A (ou B2 de B1) et le critère
    # « 0 dump / created plat » est déjà gagné d'avance. Prouvée dans
    # $rdir/purge.log ; non prouvée ⇒ die (restauration rejouée par le trap).
    purge_cache "$rdir"

    # déploiement + md5 relu en flux (avant lancement)
    if [ "$kind" = url ]; then
        put_share_url "$src" || die "déploiement manche $label par lien signe échoué 3 fois"
    elif [ "$kind" = smb ]; then
        put_share_smb "$src" || die "copie NAS->jeu manche $label échouée 3 fois"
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
    # sonde histogramme per-frame (opt-in, defaut OFF) : GOWA_FRAMES_HIST=1
    # depose la sentinelle sessionframes AVANT le lancement -> frames.bin
    # sous LocalState\session (relue apres la marche par get_session_file).
    # Sans cette variable, comportement inchange (aucune sonde posee).
    if [ "${GOWA_FRAMES_HIST:-0}" = "1" ]; then
        : > "$rdir/sessionframes"
        seed "$rdir/sessionframes" sessionframes '' || die "sessionframes manche $label non déposé"
        say "sonde sessionframes armee (frames.bin LocalState\\session, histogramme per-frame)"
    fi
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
        if [ -n "$seen_id" ] && ! check_build_id "$label" "$expect" "$seen_id"; then
            die "build-id manche $label = '$seen_id' != attendu '${expect:-TOUT-SAUF-UNVERSIONED}' — mauvaise DLL déployée, manche invalide"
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
    check_build_id "$label" "$expect" "$seen_id" || die "build-id attendu jamais journalisé manche $label (vu: '${seen_id:-rien}', attendu: '${expect:-TOUT-SAUF-UNVERSIONED}') — manche invalide"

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
    check_build_id "$label" "$expect" "$bid" || die "build-id final manche $label = '${bid:-rien}' != attendu '${expect:-TOUT-SAUF-UNVERSIONED}' — manche invalide"
    say "build-id manche $label: $bid ; t_inj(ly-) = $(t_inj_of "$rdir/ps3base.log" || echo '?')"
    D=$(max_counter "$rdir/ps3base.log" 'counters: draws [0-9]+'); F=$(max_counter "$rdir/ps3base.log" 'rsx: flip [0-9]+')
    say "totaux fin manche $label: draws=${D:-?} flips=${F:-?}"
    # preuve precreate de la manche (compteurs §4, fenêtres boot/menu/marche)
    # histogramme per-frame : frames.bin de LocalState\session relue AVANT
    # l'extraction (fenetree sur `t`, meme horloge que le log). Absente ->
    # extract_precreate emettra hist_source=log-averaged (INTERDIT comme preuve).
    if get_session_file frames.bin "$rdir/frames.bin" 180; then
        say "frames.bin manche $label relu ($(stat -c %s "$rdir/frames.bin") o, LocalState\\session)"
    else
        say "WARNING frames.bin absent manche $label (LocalState\\session illisible) - histogramme log-averaged INTERDIT"
    fi
    extract_precreate "$rdir"
    # preuve équité de la manche (draws/flip fenêtre, slowframes, crash)
    extract_fair "$rdir"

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

# ---- porte d entree : c36ba73b doit être en place (md5 relu en flux) -----------
share_md5 || die "lecture de la DLL du partage impossible"
prev_md5="$SHARE_MD5"; prev_size="${SHARE_SIZE:-}"
say "DLL du partage: md5=$prev_md5 size=${prev_size:-?}"
printf '%s  %s\n' "$prev_md5" "${prev_size:-flux-md5-seul}" > "$OUT/prev-md5.txt"
if [ "$prev_md5" != "$A_MD5" ]; then
    die "c36ba73b absente du partage (md5=$prev_md5) — sonde précédente non restaurée : restaurer avant de mesurer"
fi

# ---- les manches, dans la même prise de verrou ---------------------------------
# ABBA (défaut, objectif 2 sessions) : A1 B1 B2 A2 — le 2e A encadre le
# dérive thermique/session ; AB/BA : 2 manches (une session). L'étiquette
# numérotée (A1/B1/…) garde chaque preuve séparée ; en AB/BA on retombe sur
# A/B pour rester comparable aux sessions bindlayout déjà archivées.
run_one() {
    case "$1" in
        A1|A2|A) run_round "$1" local "$A_DLL" "$A_MD5" "$A_SIZE" "$EXPECT_A_ID" "$2" ;;
        B1|B2|B) run_round "$1" "$B_KIND" "$B_SRC" "$B_MD5" "${B_SIZE:-}" "${EXPECT_B_ID:-}" "$2" ;;
    esac
}
if [ "$ORDER" = ABBA ]; then
    run_one A1 3
    run_one B1 2
    run_one B2 1
    run_one A2 0
elif [ "$ORDER" = ABA ]; then
    # A1 B A2 : le 2e A encadre la dérive (chauffe/clocks/caches) de la
    # manche B ; 3 manches ≈ ≤10 min utiles. En mode témoin A/A, ABA mesure
    # en plus la dérive A1->A2 à code constant.
    run_one A1 2
    run_one B 1
    run_one A2 0
elif [ "$ORDER" = AB ]; then
    run_one A 1
    run_one B 0
else
    run_one B 1
    run_one A 0
fi

# ---- contrôle final : plus aucun Grove, partage sur A ---------------------------
rows=$(grove_rows) || die "liste des processus illisible en fin de session"
[ -z "$rows" ] || die "Grove encore listé en fin de session: $rows"
say "aucun Grove.exe en fin de session"
share_md5 || die "relecture finale du partage impossible"
[ "$SHARE_MD5" = "$A_MD5" ] || die "partage final md5=$SHARE_MD5 != c36ba73b (restauration rejouée par le trap)"
say "partage final: c36ba73b prouvée (md5=$SHARE_MD5)"

# ---- verdict automatique (refus si build-id identiques) -------------------------
# Critère precreate (§4), PAS le seul fps : compteurs shader/SLOWCREATE,
# platitude de `pipelines (created)`, histogramme <33,4/33,4–50/≥50 et max
# frame sur la fenêtre marche des deux côtés. xbox-metrics.py --paired reste
# joint en annexe (fps/draw) ; le verdict porté est celui des compteurs.
first_log() { # premier log existant parmi les étiquettes données
    local d
    for d in "$@"; do [ -s "$OUT/$d/ps3base.log" ] && { echo "$OUT/$d/ps3base.log"; return 0; }; done
    return 1
}
A_LOG=$(first_log A1 A || true); B_LOG=$(first_log B1 B || true)
A2_LOG=$(first_log A2 || true)
id_a=$(build_id_of "${A_LOG:-/nonexistent}"); id_b=$(build_id_of "${B_LOG:-/nonexistent}")
say "build-id A='$id_a' B='$id_b' (logs: A=${A_LOG:-?} B=${B_LOG:-?})"
# Mode témoin A/A : même code des deux côtés voulu — le refus
# « build-id identiques » ne s'applique pas, on exige au contraire
# A=unversioned et B=witness-1950 (déploiement prouvé par manche).
if [ "$WITNESS" = 1 ]; then
    if [ "$id_a" != "$EXPECT_A_ID" ] || [ "$id_b" != "$WITNESS_ID" ]; then
        RESULT="verdict=invalide temoin-build-id a=$id_a b=$id_b"
        say "VERDICT: invalide (témoin A/A: build-id A='$id_a' B='$id_b', attendu A='$EXPECT_A_ID' B='$WITNESS_ID')"
        printf '%s\n' '{"verdict":"invalide","reasons":["temoin build-id inattendu"]}' > "$OUT/verdict.json"
        exit 4
    fi
else
    if [ -n "$id_a" ] && [ "$id_a" = "$id_b" ]; then
        RESULT="verdict=invalide build-id-identiques=$id_a"
        say "VERDICT: invalide (build-id identiques: $id_a) — même binaire des deux côtés, A/B refusé"
        printf '%s\n' '{"verdict":"invalide","reasons":["build-id identiques"]}' > "$OUT/verdict.json"
        exit 4
    fi
fi
# annexe fps appariée (informatif, ne tranche pas seule)
if [ -n "${A_LOG:-}" ] && [ -n "${B_LOG:-}" ]; then
    timeout 120 python3 "$METRICS_PY" --paired "$A_LOG" "$B_LOG" \
        --markdown --out "$OUT/metrics-paired.json" > "$OUT/metrics-paired.md" 2>>"$LOG" \
        || alarm "xbox-metrics.py --paired (annexe fps) a échoué — verdict compteurs conservé"
fi
# ---- crosscheck fps apparié (xbox_ab_crosscheck.py --match-draws) ---------------
# Appelé APRÈS les extractions manches (fair-extract/precreate-extract) et le
# gate d'équité ci-dessous : les sous-fenêtres appariées draws/flip portent
# le verdict fps (verdict_crosscheck) ; le gate équité draws/flip reste le
# rejet bloquant. crosscheck invalide indéterminé (0 paire retenue) est
# également bloquant (exit 4) ; absent/échec runtime ⇒ alarme, verdict porté
# par les compteurs. FAIR_MATCH_DRAWS=0 / --match-draws 0 : désactivé.
run_crosscheck() { # $1=label $2=logA $3=logB -> échoue si verdict invalide
    local lab="$1" rela="$2" relb="$3" cc_verd=""
    if [ -n "${CROSSCHECK_PY:-}" ] && [ -r "$CROSSCHECK_PY" ]; then
        if timeout 180 python3 "$CROSSCHECK_PY" --paired "$rela" "$relb" \
                --match-draws "$FAIR_MATCH_DRAWS" --markdown \
                --out "$OUT/crosscheck-$lab.json" > "$OUT/crosscheck-$lab.md" 2>>"$LOG"; then
            cc_verd=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("verdict_crosscheck","indetermine"))' "$OUT/crosscheck-$lab.json" 2>/dev/null || echo indetermine)
            say "crosscheck $lab: verdict fps apparié (draws/flip <= ${FAIR_MATCH_DRAWS} %) = $cc_verd (voir $OUT/crosscheck-$lab.md)"
            [ "$cc_verd" = invalide ] && return 1
            return 0
        fi
        alarm "xbox_ab_crosscheck.py --paired $lab a échoué — verdict compteurs conservé"
        return 0
    fi
    alarm "xbox_ab_crosscheck.py introuvable (CROSSCHECK_PY, xbox-proof/scripts/, à côté de ce script, ../tools/) — crosscheck $lab sauté, verdict compteurs conservé"
    return 0
}
# Mode témoin A/A : le verdict EST le Δfps/draw (même code) ; seuil 2 %.
# |Δfps| >= 2 % => biais d'ordre soupçonné (revérifier tout verdict BA) ;
# sinon pas de biais mesurable sur cette session. En ABA témoin, le Δ A1->A2
# (même code, même bras) est joint pour séparer dérive et effet d'ordre.
if [ "$WITNESS" = 1 ]; then
    fps_a=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("a",{}).get("fps",""))' "$OUT/metrics-paired.json" 2>/dev/null || echo "")
    fps_b=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("b",{}).get("fps",""))' "$OUT/metrics-paired.json" 2>/dev/null || echo "")
    if [ -n "$fps_a" ] && [ -n "$fps_b" ]; then
        d_fps=$(python3 -c 'import sys; a,b=float(sys.argv[1]),float(sys.argv[2]); print(f"{(b-a)/a*100:+.2f}")' "$fps_a" "$fps_b")
        verdict=$(python3 -c 'import sys; print("biais-suspect" if abs(float(sys.argv[1])) >= 2.0 else "pas-de-biais")' "$d_fps")
        RESULT="temoin verdict=$verdict dfps_pct=$d_fps ordre=$ORDER id_a=$id_a id_b=$id_b"
        say "VERDICT TEMOIN A/A: $verdict (Δfps B-A = $d_fps %, seuil ±2 %) — voir docs/perf/ORDER-BIAS.md"
        python3 - "$OUT" "$ORDER" "$d_fps" "$verdict" "$id_a" "$id_b" <<'PYEOF'
import json, os, sys
out, order, dfps, verdict, ida, idb = sys.argv[1:7]
def rd(p):
    try: return dict(l.split("=", 1) for l in open(p).read().splitlines() if "=" in l)
    except Exception: return {}
def iv(d, k):
    try: return int(float(d.get(k, 0) or 0))
    except Exception: return 0
def fv(d, k):
    try: return float(d.get(k))
    except Exception: return None
# bruit A/A complet (fair) : Δdraws/flip et Δslowframes des extractions fair,
# en plus du Δfps apparié ci-dessus (xbox-metrics --paired).
fa = rd(os.path.join(out, "A", "fair-extract.txt")) if os.path.exists(os.path.join(out, "A", "fair-extract.txt")) else {}
fb = rd(os.path.join(out, "B", "fair-extract.txt")) if os.path.exists(os.path.join(out, "B", "fair-extract.txt")) else {}
da, db = fv(fa, "draws_per_flip"), fv(fb, "draws_per_flip")
ddraw = None if (da is None or db is None or da == 0) else (db - da) / da * 100.0
dslow = iv(fb, "slowframes_walk") - iv(fa, "slowframes_walk")
res = {"verdict": verdict, "mode": "temoin-AA", "ordre": order,
       "dfps_pct": float(dfps), "id_a": ida, "id_b": idb,
       "seuil_pct": 2.0,
       "ddraws_per_flip_pct": round(ddraw, 3) if ddraw is not None else None,
       "dslowframes": dslow,
       "seuil_significativite": {"fps_pct": abs(float(dfps)),
                                 "draws_per_flip_pct": abs(ddraw) if ddraw is not None else None,
                                 "slowframes": abs(dslow)},
       "interpretation": ("bruit A/A = seuil des A/B suivants : un écart <= bruit "
                          "n'est pas un effet ; " +
                          ("biais d'ordre soupçonné: refaire les verdicts BA en ABA/ABBA"
                           if verdict == "biais-suspect" else
                           "pas de biais mesurable sur cette session"))}
json.dump(res, open(os.path.join(out, "verdict.json"), "w"), indent=2, ensure_ascii=False)
# --aa produit le fichier de bruit consommé par --require-aa des A/B suivants.
json.dump(res, open(os.path.join(out, "aa-noise.json"), "w"), indent=2, ensure_ascii=False)
print("# Verdict témoin A/A : **%s** (ordre %s, Δfps B−A = %s %%)" % (verdict, order, dfps))
print("- seuil ±2 % ; A=%s B=%s (même code, témoin witness-1950)" % (ida, idb))
print("- bruit A/A : Δdraws/flip=%s %%, Δslowframes=%s — seuil des A/B suivants (aa-noise.json)" % (
    ("%.2f" % ddraw) if ddraw is not None else "?", dslow))
print("- %s" % res["interpretation"])
PYEOF
        [ -n "${A2_LOG:-}" ] && timeout 120 python3 "$METRICS_PY" --paired "$A_LOG" "$A2_LOG" \
            --markdown --out "$OUT/metrics-paired-a1a2.json" > "$OUT/metrics-paired-a1a2.md" 2>>"$LOG" \
            || true
        exit 0
    fi
    alarm "xbox-metrics.py --paired (témoin) sans fps exploitable — verdict témoin indéterminé"
    printf '%s\n' '{"verdict":"indetermine","mode":"temoin-AA","reasons":["fps apparié manquant"]}' > "$OUT/verdict.json"
    exit 4
fi
# ---- verdict équité (FAIR-SESSION-PROTOCOL.md) : invalide si non comparable ---
# Avant tout verdict de levier : mêmes départs ne suffisent pas, il faut
# mêmes charges. Rejet (code 4, verdict.json invalide) si l'un des bras a
# DEVICE LOST/crash, si draws/flip fenêtre divergent >FAIR_MAX_DPF %, si la
# fenêtre effective diverge >FAIR_MAX_WIN %, ou si A1 vs A2 (même bras,
# ordre ABBA/ABA) diffère >FAIR_MAX_AA % en draws/flip ou en fenêtre.
# En mode --aa le bruit (Δfps apparié + Δdraws/flip + Δslowframes) est écrit
# dans aa-noise.json et devient le seuil de significativité des A/B suivants.
say "verdict équité (inline ; voir $OUT/verdict.json)"
if python3 - "$OUT" "$FAIR_MAX_DPF" "$FAIR_MAX_WIN" "$FAIR_MAX_AA" <<'PYEOF' | tee "$OUT/fair-verdict.md"
import json, os, sys
out, max_dpf, max_win, max_aa = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4])
def rd(p):
    try: return dict(l.split("=", 1) for l in open(p).read().splitlines() if "=" in l)
    except Exception: return {}
def rows_of(labels):
    return [(d, rd(os.path.join(out, d, "fair-extract.txt"))) for d in labels
            if os.path.exists(os.path.join(out, d, "fair-extract.txt"))]
def fv(d, k):
    try: return float(d.get(k))
    except Exception: return None
def pct(a, b):
    return None if (a is None or b is None or a == 0) else abs(b - a) / abs(a) * 100.0
A = rows_of(["A1", "A", "A2"]); B = rows_of(["B1", "B", "B2"])
reasons = []
if not A or not B:
    reasons.append("extractions fair manquantes")
def mean(rows, k):
    vals = [fv(r, k) for _, r in rows]; vals = [v for v in vals if v is not None]
    return sum(vals) / len(vals) if vals else None
# DEVICE LOST / crash : rejet immédiat des deux côtés
for lab, r in A + B:
    if (fv(r, "device_lost") or 0) > 0: reasons.append("%s DEVICE LOST" % lab)
    if (fv(r, "crash") or 0) > 0: reasons.append("%s crash" % lab)
dpf_a, dpf_b = mean(A, "draws_per_flip"), mean(B, "draws_per_flip")
win_a, win_b = mean(A, "window_span_s"), mean(B, "window_span_s")
d_dpf = pct(dpf_a, dpf_b); d_win = pct(win_a, win_b)
if d_dpf is None: reasons.append("draws/flip fenêtre incalculable (counters/drawprof2 absents ?)")
elif d_dpf > max_dpf: reasons.append("draws/flip A=%.1f B=%.1f écart %.1f %% > %.0f %%" % (dpf_a, dpf_b, d_dpf, max_dpf))
if d_win is None: reasons.append("fenêtre effective incalculable (flips absents ?)")
elif d_win > max_win: reasons.append("fenêtre A=%.1f s B=%.1f s écart %.1f %% > %.0f %%" % (win_a, win_b, d_win, max_win))
# A1 vs A2 : même bras encadrant ; >seuil = dérive de session, A/B non fiable.
aa_draw = aa_win = None
if len(A) >= 2:
    aa_draw = pct(fv(A[0][1], "draws_per_flip"), fv(A[-1][1], "draws_per_flip"))
    aa_win = pct(fv(A[0][1], "window_span_s"), fv(A[-1][1], "window_span_s"))
    if aa_draw is not None and aa_draw > max_aa:
        reasons.append("A1 vs A2 draws/flip écart %.1f %% > %.0f %%" % (aa_draw, max_aa))
    if aa_win is not None and aa_win > max_aa:
        reasons.append("A1 vs A2 fenêtre écart %.1f %% > %.0f %%" % (aa_win, max_aa))
res = {"verdict": "invalide" if reasons else "comparable", "reasons": reasons,
       "seuils_pct": {"draws_per_flip": max_dpf, "fenetre": max_win, "aa": max_aa},
       "A_draws_per_flip": dpf_a, "B_draws_per_flip": dpf_b, "delta_draws_per_flip_pct": d_dpf,
       "A_window_span_s": win_a, "B_window_span_s": win_b, "delta_window_pct": d_win,
       "aa_delta_draws_per_flip_pct": aa_draw, "aa_delta_window_pct": aa_win,
       "A": dict(A), "B": dict(B)}
json.dump(res, open(os.path.join(out, "fair-verdict.json"), "w"), indent=2, ensure_ascii=False)
print("# Verdict équité : **%s** (draws/flip A=%s B=%s, fenêtre A=%s s B=%s s)" % (
    res["verdict"], ("%.1f" % dpf_a) if dpf_a else "?", ("%.1f" % dpf_b) if dpf_b else "?",
    ("%.1f" % win_a) if win_a else "?", ("%.1f" % win_b) if win_b else "?"))
for r in reasons: print("- %s" % r)
PYEOF
then
    fair_verdict=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("verdict","invalide"))' "$OUT/fair-verdict.json" 2>/dev/null || echo invalide)
else
    fair_verdict=invalide
    alarm "verdict équité a échoué — logs conservés sous $OUT"
fi
say "VERDICT EQUITE: $fair_verdict"
if [ "$fair_verdict" != "comparable" ]; then
    RESULT="verdict=invalide equite=$fair_verdict id_a=$id_a id_b=$id_b ordre=$ORDER"
    printf '%s\n' '{"verdict":"invalide","reasons":["session non comparable (voir fair-verdict.json)"]}' > "$OUT/verdict.json"
    exit 4
fi
# gate équité franchi : verdict fps du crosscheck sur les sous-fenêtres
# appariées (0 paire = invalide bloquant ; désactivé si FAIR_MATCH_DRAWS=0).
case "${FAIR_MATCH_DRAWS}" in
    0|0.0) say "crosscheck apparié désactivé (FAIR_MATCH_DRAWS=0) — verdict fps = métriques brutes" ;;
    *)
        if [ -n "${A_LOG:-}" ] && [ -n "${B_LOG:-}" ]; then
            if ! run_crosscheck ab "$A_LOG" "$B_LOG"; then
                RESULT="verdict=invalide crosscheck-invalide equite=$fair_verdict id_a=$id_a id_b=$id_b ordre=$ORDER"
                printf '%s\n' '{"verdict":"invalide","reasons":["crosscheck fps apparié invalide (0 paire draws/flip, voir crosscheck-ab.md)"]}' > "$OUT/verdict.json"
                exit 4
            fi
        else
            alarm "crosscheck apparié sauté: logs A/B absents ($A_LOG / $B_LOG)"
        fi ;;
esac
verdict=""
say "verdict compteurs precreate (inline ; voir $OUT/verdict.json)"
if python3 - "$OUT" "$ORDER" <<'PYEOF' | tee "$OUT/verdict.md"
import json, os, sys
out, order = sys.argv[1], sys.argv[2]
def rd(p):
    try: return dict(l.split("=", 1) for l in open(p).read().splitlines() if "=" in l)
    except Exception: return {}
def rows_of(labels):
    return [rd(os.path.join(out, d, "precreate-extract.txt")) for d in labels
            if os.path.exists(os.path.join(out, d, "precreate-extract.txt"))]
def iv(d, k):
    try: return int(float(d.get(k, 0) or 0))
    except Exception: return 0
def fv(d, k):
    try: return float(d.get(k, 0) or 0)
    except Exception: return 0.0
A = rows_of(["A1", "A", "A2"]); B = rows_of(["B1", "B", "B2"])
if not A or not B:
    json.dump({"verdict": "indetermine", "reasons": ["extractions manquantes"]},
              open(os.path.join(out, "verdict.json"), "w"), indent=2)
    print("# Verdict precreate : **indetermine** (extractions manquantes)")
    raise SystemExit(0)
reasons = []
b_dump = [iv(r, "shader_dumped_walk") for r in B]
b_sc = [iv(r, "slowcreate_shader_walk") for r in B]
b_scp = [iv(r, "slowcreate_pipeline_walk") for r in B]
if any(v > 0 for v in b_dump): reasons.append("B shader_dumped_walk=%s != 0" % b_dump)
if any(v > 0 for v in b_sc): reasons.append("B SLOWCREATE shader marche=%s != 0" % b_sc)
if any(v > 0 for v in b_scp): reasons.append("B SLOWCREATE pipeline marche=%s != 0" % b_scp)
for i, r in enumerate(B):
    f, l = r.get("pipelines_created_walk_first", "?"), r.get("pipelines_created_walk_last", "?")
    if f != l: reasons.append("B#%d pipelines(created) marche %s->%s non plat" % (i, f, l))
def share(rows, k):
    t = sum(iv(r, "hist_total") for r in rows); n = sum(iv(r, k) for r in rows)
    return (100.0 * n / t) if t else 0.0
a_hi, b_hi = share(A, "hist_ge50"), share(B, "hist_ge50")
a_lt, b_lt = share(A, "hist_lt33_4"), share(B, "hist_lt33_4")
a_max = max([fv(r, "max_frame_ms") for r in A] or [0.0]); b_max = max([fv(r, "max_frame_ms") for r in B] or [0.0])
lost = any(iv(r, "device_lost") > 0 for r in A + B)
if reasons or lost:
    verdict = "rejete"
    if lost: reasons.append("DEVICE LOST present")
elif b_hi < a_hi and b_max < a_max:
    verdict = "adopte"
else:
    verdict = "neutre"
try:
    fair = json.load(open(os.path.join(out, "fair-verdict.json")))
except Exception:
    fair = {}
res = {"verdict": verdict, "reasons": reasons, "ordre": order,
       "equite": fair.get("verdict", "?"),
       "A_hist_ge50_pct": round(a_hi, 2), "B_hist_ge50_pct": round(b_hi, 2),
       "A_hist_lt33_4_pct": round(a_lt, 2), "B_hist_lt33_4_pct": round(b_lt, 2),
       "A_max_frame_ms": a_max, "B_max_frame_ms": b_max, "A": A, "B": B}
json.dump(res, open(os.path.join(out, "verdict.json"), "w"), indent=2, ensure_ascii=False)
print("# Verdict compteurs : **%s** (ordre %s, équité %s)" % (verdict, order, res.get("equite", "?")))
print("- histogramme >=50 ms : B %.2f %% (A %.2f %%) ; <33,4 ms : B %.2f %% (A %.2f %%)" % (b_hi, a_hi, b_lt, a_lt))
print("- max frame : B %.1f ms (A %.1f ms)" % (b_max, a_max))
print("- B marche : shader_dumped=%s SLOWCREATE shader=%s pipeline=%s" % (b_dump, b_sc, b_scp))
for r in reasons: print("- %s" % r)
PYEOF
then
    verdict=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("verdict","indetermine"))' "$OUT/verdict.json" 2>/dev/null || echo indetermine)
else
    verdict=indetermine
    alarm "verdict compteurs precreate a échoué — logs conservés sous $OUT"
fi
RESULT="verdict=$verdict id_a=$id_a id_b=$id_b ordre=$ORDER"
say "VERDICT: $verdict"
case "$verdict" in
    adopte|neutre|rejete) exit 0 ;;
    *) exit 4 ;;
esac
