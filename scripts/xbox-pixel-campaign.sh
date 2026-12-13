#!/usr/bin/env bash
# xbox-pixel-campaign.sh — campagne PREUVE PIXEL `frustumcull`/`smallcull` :
# deux manches Xbox (levier OFF puis ON, ou inverse), captures espacées,
# preuve d'égalité stricte ON vs OFF sur ≥200 paires appariées.
#
# Séquence par manche (même DLL, même build-id, même vpad, même timing) :
#   1. deployer l'unique DLL candidate (md5 relu en flux) ;
#   2. poser le levier AVANT le boot par sentinelle LocalState, trois modes :
#      presence (frustumcull-sentinel-0555 : `LocalState\frustumcull_on`
#      fichier vide = ON, absent = OFF ; au boot le build journalise
#      `frustumcull: sentinel=found|absent env=… mode=ON|OFF`) ; value
#      (smallcull `LocalState\smallcull` = 0/16/32 ; frustumcull legacy
#      `frustumcull` = 0/1) ; env-kv (`LocalState\env.txt` =
#      `PS3BASE_MIRROR_LITE=1|0`, relu put+get ; levier `mirrorlite`).
#      --sentinel/--mode/--values/--env-kv généralisent.
#   3. nav par vpad jusqu'au monde ≥ seuils (draws>1M, flips>2000) ;
#   3b. AVANT toute capture : ligne sentinelle du log de boot relue et
#      comparée à la manche (mode=ON|OFF en presence, valeur smallcull en
#      value) — mismatch ou ligne absente => manche abandonnée code 4,
#      aucune capture (une ON silencieusement OFF serait une fausse preuve) ;
#   4. marche mesurée : INTERV=0.2s x N=200 captures (40 s) nommees
#      img-0001.png … img-0200.png dans <OUT>/<on|off>/, ordonnancees par
#      l'instant de capture (ancre vpad) — jamais par rang de retry ;
#   5. arret app, recuperation ps3base.log, verification de l'armement
#      (frustumcull: tested>0 et skipped>0+us>0 ; sinon manche INVALIDE) ;
#   6. repeter l'autre valeur (defaut : OFF puis ON ; --reverse inverse) ;
#   7. xbox-pixel-proof.py --pairs <dirON> <dirOFF> --min 200.
# Aucun redéploiement entre manches : seule la sentinelle change (valeur
# relue par put_file+get_file), la DLL reste celle du déploiement prouvé.
#
# DETERMINISME : le meme vpad (fichier unique fourni via FAIR_VPAD_FILE
# ou WALK_SCHED), la meme seed de session et les memes intervalles fixes
# visent la MEME scene a chaque manche. La preuve elle-meme verifie le
# determinisme : si la scene diverge entre manches (scene non
# deterministe, captures decalees, build different), xbox-pixel-proof.py
# rend `divergent` — c'est le signal, jamais un `preuve OK`. Le script
# ne corrige, n'aligne et ne filtre RIEN : il rapporte.
#
# VERDICTS (codes = ceux de xbox-pixel-proof.py) :
#   0 preuve OK             (>=200 paires, 0 ecart : disant levier invisible)
#   1 divergent             (>=1 paire differente : levier fautif OU scene
#                             non deterministe — meme signature, on rapporte)
#   2 preuve insuffisante   (<200 paires, manquante ou indecodable :
#                             RIEN n'est prouve, ne pas conclure)
#   3 restauration KO       (c36ba73b non prouvee apres session)
#   4 manche invalide       (armeent non prouve, build-id different entre
#                             manches, captures < MIN — jamais lu comme preuve)
# Le script REFUSE de conclure si <200 paires : il relaie le verdict du
# proof et distingue toujours `divergent` de `preuve insuffisante`.
#
# Usage : xbox-pixel-campaign.sh [--dry-run] [--reverse] [--only on|off]
#           [--levier frustumcull|smallcull|mirrorlite] [--val-on N]
#           [--sentinel NOM] [--mode presence|value|env-kv]
#           [--env-kv NAME=ONVAL,OFFVAL] [--values A,B,C]
#           [--count N] [--interval SEC] [candidate-source] [tag]
#   --only on|off      manche UNIQUE (defaut on) : ni comparaison pixel ni
#                      proof — rapport preliminaire (compteurs du levier :
#                      frustumcull: tested/skipped/skipped_state/vp_nonaffine/us ;
#                      smallcull16-0745: tested/skipped/skipped_us/threshold/draws
#                      + draws/image, 'levier vivant' si skipped/tested
#                      >=10 %) dans manifest.md ; --mode presence explicite
#                      exige (verification mode=ON|OFF dans le log du build,
#                      sinon manche invalide). Codes : 0 levier vivant ;
#                      1 preliminaire mort ; 4 manche invalide (mode non
#                      verifie, tested=0, ligne absente) ; 3 restauration KO ;
#                      2 refus de pre-controle. Voir PIXEL-PROOF-RUNBOOK.md.
#   --dry-run          plan affiche, aucun contact console/SMB, aucun verrou
#   --reverse          manche ON d'abord, OFF ensuite (defaut OFF->ON)
#   --levier NAME      frustumcull (defaut) | smallcull | mirrorlite
#                      (mirrorlite = raccourci --env-kv PS3BASE_MIRROR_LITE=1,0 ;
#                      refus si combine a --sentinel/--mode/--values/--val-on)
#   --val-on N         valeur ON : 1 (frustumcull) | 16 (smallcull, defaut)
#   --sentinel NOM     nom du fichier LocalState (defaut deduit du levier :
#                      frustumcull_on ; smallcull : smallcull)
#   --mode presence|value|env-kv
#                      presence : ficher vide = ON / absent = OFF
#                      (defaut frustumcull) ; value : entier relue put+get
#                      (defaut smallcull ; frustumcull-legacy : --sentinel
#                      frustumcull --mode value --values 0,1) ; env-kv :
#                      variable d environnement NAME=ONVAL|OFFVAL deposee
#                      dans LocalState\env.txt et relue put+get avant boot
#                      (defaut mirrorlite, voir --env-kv)
#   --env-kv NAME=ONVAL,OFFVAL
#                      mode env-kv : NAME=ONVAL en manche ON, NAME=OFFVAL
#                      en manche OFF, dans LocalState\env.txt (relecture
#                      put+get avant boot). ONVAL != OFFVAL exige ;
#                      NAME = [A-Za-z_][A-Za-z0-9_]*, valeurs sans espace
#                      ni `=` ni `,`. Defaut mirrorlite :
#                      PS3BASE_MIRROR_LITE=1,0. La bascule n est prouvee
#                      que par les compteurs du levier relus AVANT captures
#                      (mirrorlite: en ON ; absence en OFF), jamais presumee.
#   --values A,B,C     valeurs acceptees en mode value (defaut deduit :
#                      frustumcull 0,1 ; smallcull 0,16,32) ; le ON doit y
#                      figurer, le OFF est 0 ou la 1re valeur
#   --count N          captures par manche (defaut 200, minimum 200)
#   --interval SEC     pas entre captures (defaut 0.2, fenetre 40 s a 200)
#   source : smb:_candidates/gta/<id>.dll | lien http(s) (CAND_MD5 requis)
#            | DLL locale durable. Omis : $CAND_DLL
# Env : CAND_MD5 CAND_SIZE FAIR_VPAD_FILE WALK_SCHED NAV_SECONDS BUDGET OUT
#       CAPTURE_DIR_ON CAPTURE_DIR_OFF (fixtures : campagnes deja captures,
#       aucun boot — verdix du proof seul, cf. test_xbox_pixel_campaign.sh)
# Codes : 0 preuve OK ; 1 divergent ; 2 preuve insuffisante ;
#         3 restauration KO ; 4 invalide ;
#         5 script modifié pendant l'exécution (garde auto-copie) ;
#         2 aussi en refus de pre-contrôle.
# NE LANCER QUE SUR AUTORISATION DU SUPERVISEUR. Ne construit rien.
# Interdits : aucun http.server, aucun fichier >50 Mo hors artefacts,
#             aucun bundle sur noext (flux smbclient/curl seulement).
# Voir docs/perf/PIXEL-CAMPAIGN.md et docs/perf/PIXEL-PROOF.md.
set -uo pipefail
export LC_ALL=C

# ---- auto-copie immuable + garde d'intégrité (docs/perf/CAMPAIGN-SELFPROTECT.md) -
# bash lit le script paresseusement : une édition pendant l'exécution corrompt
# la session (signature 07:12 : `put_share` pris alors que CAND_KIND=smb
# devait appeler `put_share_smb`). Au démarrage (une fois), le script se copie
# dans $OUT/_script-<md5>.sh (durable, jamais /tmp ni noext) et se relance
# depuis cette copie via `exec bash` ; l'original n'est plus jamais lu.
# PS3BASE_SELFCOPY=1 marque la copie (boucle impossible). --dry-run/--help :
# aucun effet de bord (ni copie, ni dossier créé). Source modifiée depuis
# moins de PS3BASE_SELFPROTECT_QUIET_S s (défaut 120) : avertissement clair
# (édition en cours probable) — jamais d'édition pendant une exécution.
# Fin de session : guard_session_integrity() compare le md5 de la SOURCE au
# départ (PS3BASE_SCRIPT_MD5 transmis à la copie) et à la fin ; divergent =>
# SCRIPT-CHANGED-DURING-RUN dans le log de session + code 5 (jamais silencieux).
guard_session_integrity() { # code 5 si la source a changé depuis le départ
    [ -n "${SCRIPT_MD5_START:-}" ] && [ -n "${SCRIPT_SRC:-}" ] || return 0
    [ "${SCRIPT_GUARD_DONE:-0}" = 1 ] && return "${SCRIPT_GUARD_RC:-0}"
    local now_md5
    now_md5=$(md5sum -- "$SCRIPT_SRC" 2>/dev/null | cut -d' ' -f1)
    SCRIPT_GUARD_DONE=1; SCRIPT_GUARD_RC=0
    if [ -n "$now_md5" ] && [ "$now_md5" != "$SCRIPT_MD5_START" ]; then
        SCRIPT_GUARD_RC=5
        printf 'SCRIPT-CHANGED-DURING-RUN source=%s md5_depart=%s md5_fin=%s\n' \
            "$SCRIPT_SRC" "$SCRIPT_MD5_START" "$now_md5" >&2
        if [ -n "${LOG:-}" ]; then
            printf 'SCRIPT-CHANGED-DURING-RUN source=%s md5_depart=%s md5_fin=%s\n' \
                "$SCRIPT_SRC" "$SCRIPT_MD5_START" "$now_md5" >> "$LOG" 2>/dev/null || true
        elif [ -n "${OUT:-}" ] && [ -d "$OUT" ]; then
            printf 'SCRIPT-CHANGED-DURING-RUN source=%s md5_depart=%s md5_fin=%s\n' \
                "$SCRIPT_SRC" "$SCRIPT_MD5_START" "$now_md5" >> "$OUT/session.log" 2>/dev/null || true
        fi
        return 5
    fi
    return 0
}
SELF_SOURCE="$0"
SELF_QUIET_S="${PS3BASE_SELFPROTECT_QUIET_S:-120}"
case "$SELF_QUIET_S" in ''|*[!0-9]*) SELF_QUIET_S=120 ;; esac
self_inert=0
for _a in "$@"; do case "$_a" in --dry-run|-h|--help) self_inert=1 ;; esac; done
[ "$self_inert" = 0 ] && [ "${PS3BASE_SELFCOPY:-0}" != 1 ] && [ -r "$SELF_SOURCE" ] && {
    _mtime=$(stat -c %Y "$SELF_SOURCE" 2>/dev/null || echo 0)
    _age=$(( $(date +%s) - _mtime ))
    [ "$_age" -lt "$SELF_QUIET_S" ] \
        && echo "AVERTISSEMENT: source du script modifiée il y a ${_age}s (< ${SELF_QUIET_S}s) — édition en cours possible ; ne jamais éditer un script de session pendant son exécution (docs/perf/CAMPAIGN-SELFPROTECT.md)" >&2
    _md5=$(md5sum -- "$SELF_SOURCE" 2>/dev/null | cut -d' ' -f1)
    if [ -n "$_md5" ]; then
        _self_out="${OUT:-/root/Dev/ps3/xbox-proof/pixel-campaign}"
        _copy="$_self_out/_script-$_md5.sh"
        if mkdir -p "$_self_out" 2>/dev/null && cp -- "$SELF_SOURCE" "$_copy" 2>/dev/null && [ -s "$_copy" ]; then
            PS3BASE_SELFCOPY=1 PS3BASE_SCRIPT_MD5="$_md5" PS3BASE_SCRIPT_SRC="$SELF_SOURCE" \
                exec bash "$_copy" "$@"
        fi
        echo "AVERTISSEMENT: auto-copie immuable impossible ($_copy) — poursuite sur la source (garde md5 toujours active)" >&2
    fi
}
SCRIPT_MD5_START="${PS3BASE_SCRIPT_MD5:-$(md5sum -- "$0" 2>/dev/null | cut -d' ' -f1)}"
SCRIPT_SRC="${PS3BASE_SCRIPT_SRC:-$0}"

# ---- arguments / options ------------------------------------------------------
DRY_RUN=0; REVERSE=0; LEVIER="${LEVIER:-frustumcull}"; VAL_ON="${VAL_ON:-}"
SENTINELLE_ARG="${SENTINELLE_ARG:-}"; SENT_MODE_ARG="${SENT_MODE_ARG:-}"; SENT_VALUES_ARG="${SENT_VALUES_ARG:-}"
ENV_KV_ARG="${ENV_KV_ARG:-}"
COUNT="${COUNT:-200}"; INTERVAL="${INTERVAL:-0.2}"; ONLY_MANCHE=""
CAND_SRC_ARG=""; TAG=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --reverse) REVERSE=1 ;;
        --only)   ONLY_MANCHE="${2:?--only attend on|off (on, ON, off, OFF)}"; shift ;;
        --only=*) ONLY_MANCHE="${1#--only=}"; ;;
        --levier)   LEVIER="${2:?--levier attend frustumcull|smallcull|mirrorlite}"; shift ;;
        --levier=*) LEVIER="${1#--levier=}" ;;
        --val-on)   VAL_ON="${2:?--val-on attend une valeur entiere}"; shift ;;
        --val-on=*) VAL_ON="${1#--val-on=}" ;;
        --sentinel)   SENTINELLE_ARG="${2:?--sentinel attend un nom de fichier LocalState}"; shift ;;
        --sentinel=*) SENTINELLE_ARG="${1#--sentinel=}" ;;
        --mode)   SENT_MODE_ARG="${2:?--mode attend presence|value|env-kv}"; shift ;;
        --mode=*) SENT_MODE_ARG="${1#--mode=}" ;;
        --env-kv)   ENV_KV_ARG="${2:?--env-kv attend NAME=ONVAL,OFFVAL}"; shift ;;
        --env-kv=*) ENV_KV_ARG="${1#--env-kv=}" ;;
        --values)   SENT_VALUES_ARG="${2:?--values attend une liste A,B,C}"; shift ;;
        --values=*) SENT_VALUES_ARG="${1#--values=}" ;;
        --count)    COUNT="${2:?--count attend un entier >= 200}"; shift ;;
        --count=*)  COUNT="${1#--count=}" ;;
        --interval)   INTERVAL="${2:?--interval attend des secondes (ex. 0.2)}"; shift ;;
        --interval=*) INTERVAL="${1#--interval=}" ;;
        -h|--help) awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"; exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *) if [ -z "$CAND_SRC_ARG" ]; then CAND_SRC_ARG="$1"
           elif [ -z "$TAG" ]; then TAG="$1"
           else echo "arguments en trop: $1" >&2; exit 2; fi ;;
    esac
    shift
done

# ---- manche unique (--only) -----------------------------------------------------
# --only on|off : UNE seule manche (defaut ON, cible : lire skipped/tested
# avant de depenser les deux manches). Aucune comparaison pixel, aucun
# proof : a la place, manifest.md + compteurs extraits du log de la manche
# (frustumcull: tested/skipped/skipped_state/vp_nonaffine/us ; smallcull16:
# tested/skipped/skipped_us/threshold/draws ; draws/image dans les deux cas)
# et verdict preliminaire (levier vivant si skipped/tested >= 10 %).
# Refus (exit 2, avant tout contact/presence en pre-controle) :
# --only sans --mode presence explicite (la verification mode=ON|OFF dans
# la ligne de boot du build est impossible autrement — une manche dont le
# mode reel n'est pas journalise est invalide par construction) ; --only
# combine a --reverse (ordre sans objet sur une manche). Le rapport --only
# suit le levier demande (frustumcull|smallcull) : smallcull16-0745
# journalise `smallcull: sentinel=… env=… mode=ON|OFF legacy=…` (presence),
# meme verification mode=ON|OFF qu'en frustumcull.
# En execution, la manche unique reste soumise a TOUTES les verifications
# du chemin deux manches : sentinelle relue avant captures (check_sentinel_log,
# mode=ON|OFF), build-id attendu, purge prouvee, restauration c36ba73b —
# toute ligne mode contraire/absente => manche invalide (code 4), comme avant.
case "$ONLY_MANCHE" in
    ''|on|On|ON) [ -z "$ONLY_MANCHE" ] || ONLY_MANCHE=ON ;;
    off|Off|OFF) ONLY_MANCHE=OFF ;;
    *) echo "--only invalide: '$ONLY_MANCHE' (on ou off attendu)" >&2; exit 2 ;;
esac
case "$LEVIER" in frustumcull|smallcull|mirrorlite) ;;
    *) echo "LEVIER invalide: '$LEVIER' (frustumcull, smallcull ou mirrorlite attendu)" >&2; exit 2 ;;
esac
if [ -n "$ONLY_MANCHE" ]; then
    # --only : rapport defini sur les compteurs du levier (frustumcull:
    # tested/skipped/skipped_state/vp_nonaffine/us ; smallcull16-0745:
    # tested/skipped/skipped_us/threshold — voir write_only_report).
    # L'ancien refus smallcull est leve : la presence smallcull_on journalise
    # mode=ON|OFF comme frustumcull_on, la verification exigee reste la meme.
    case "$LEVIER" in frustumcull|smallcull) ;;
        *) echo "REFUS --only: rapport preliminaire defini sur les compteurs du levier (frustumcull|smallcull attendu, levier=$LEVIER)" >&2; exit 2 ;;
    esac
    [ -n "$SENT_MODE_ARG" ] \
        || { echo "REFUS --only: --mode explicite exige (presence) — sans verification mode=ON|OFF dans la ligne de boot du build, la manche est invalide" >&2; exit 2; }
    case "$SENT_MODE_ARG" in presence) ;;
        *) echo "REFUS --only: --mode $SENT_MODE_ARG sans verification mode=ON|OFF dans le log du build (presence seul journalise mode=ON|OFF)" >&2; exit 2 ;;
    esac
    [ -z "$ENV_KV_ARG" ] \
        || { echo "REFUS --only: --env-kv sans objet sur une manche unique (la bascule prouvee exige les deux manches)" >&2; exit 2; }
    [ "$REVERSE" = 0 ] \
        || { echo "REFUS --only: --reverse sans objet sur une manche unique (utiliser --only on|off)" >&2; exit 2; }
fi

# ---- valeurs par levier -------------------------------------------------------
# frustumcull (build frustumcull-sentinel-0555, md5 2833144e…) : sentinelle
#   PRESENCE `LocalState\frustumcull_on` (fichier vide = ON, absent = OFF),
#   lue une fois au boot par uwp_entry.cpp qui journalise
#   `frustumcull: sentinel=found|absent env=… mode=ON|OFF` (say() -> logger
#   coquille -> LocalState\grove-start.log ; les compteurs restent dans
#   ps3base.log). Legacy frustumcull-0515 : `--sentinel frustumcull --mode
#   value --values 0,1` (PS3BASE_FRUSTUMCULL).
# smallcull : sentinelle VALEUR `LocalState\smallcull` (seuil 0/16/32) lue
#   au boot par uwp_entry.cpp du build smallcull (PS3BASE_SMALLCULL_MAX_VERTS,
#   ligne `runtime: LocalState smallcull -> …=%lu` dans grove-start.log).
# mirrorlite (mirror-vb2-0902 / mirror-lite-hist-0452) : variable
#   d environnement `PS3BASE_MIRROR_LITE` lue par getenv au premier draw
#   (wgpu_backend.cpp, static const bool — jamais relue ensuite ; defaut
#   allume si unset, `=0` = historique exact). Mode env-kv : la campagne
#   depose `LocalState\env.txt` = `PS3BASE_MIRROR_LITE=1|0`, relu put+get
#   avant boot comme le mode value ; la bascule n est prouvee que par les
#   compteurs `mirrorlite:` relus avant captures (voir check_sentinel_log).
# --sentinel/--mode/--values/--env-kv surchargent les defaults du levier et
# généralisent (toute sentinelle presence|value a ligne de boot verifiable,
# tout env-kv a compteurs verifiables avant captures).
case "$LEVIER" in
    frustumcull) [ -n "$VAL_ON" ] || VAL_ON=1 ;;
    smallcull)   [ -n "$VAL_ON" ] || VAL_ON=16 ;;
    mirrorlite)  [ -z "$VAL_ON" ] || { echo "REFUS mirrorlite: --val-on sans objet (la valeur ON est dans --env-kv, defaut PS3BASE_MIRROR_LITE=1,0)" >&2; exit 2; } ;;
    *) echo "LEVIER invalide: '$LEVIER' (frustumcull, smallcull ou mirrorlite attendu)" >&2; exit 2 ;;
esac
if [ "$LEVIER" = mirrorlite ]; then
    # raccourci centre : toute option de sentinelle contradictoire est refusee
    if [ -n "$SENTINELLE_ARG" ] || [ -n "$SENT_MODE_ARG" ] || [ -n "$SENT_VALUES_ARG" ]; then
        echo "REFUS mirrorlite: --sentinel/--mode/--values sans objet (mode env-kv, --env-kv PS3BASE_MIRROR_LITE=1,0 par defaut)" >&2; exit 2
    fi
    [ -n "$ENV_KV_ARG" ] || ENV_KV_ARG='PS3BASE_MIRROR_LITE=1,0'
fi
# défauts du levier (surchargés par --sentinel/--mode/--values si fournis)
case "$LEVIER" in
    frustumcull) DEF_SENT=frustumcull_on; DEF_MODE=presence; DEF_VALLIST=0,1 ;;
    smallcull)   DEF_SENT=smallcull; DEF_MODE=value; DEF_VALLIST=0,16,32 ;;
    mirrorlite)  DEF_SENT=env.txt; DEF_MODE=env-kv; DEF_VALLIST=0,1 ;;
esac
SENTINELLE="${SENTINELLE_ARG:-$DEF_SENT}"
SENT_MODE="${SENT_MODE_ARG:-$DEF_MODE}"
SENT_VALUES="${SENT_VALUES_ARG:-$DEF_VALLIST}"
# mode env-kv generique (sans --sentinel) : le fichier est env.txt impose,
# pas le defaut du levier sentinelle (frustumcull_on/smallcull).
if [ "$SENT_MODE" = env-kv ] && [ -z "$SENTINELLE_ARG" ]; then
    SENTINELLE=env.txt
fi
case "$SENT_MODE" in
    presence|value|env-kv) ;;
    *) echo "MODE invalide: '$SENT_MODE' (presence, value ou env-kv attendu)" >&2; exit 2 ;;
esac
case "$SENTINELLE" in
    ''|*/*|*\\*|*..*) echo "SENTINELLE invalide: '$SENTINELLE' (nom de fichier LocalState nu attendu)" >&2; exit 2 ;;
esac
# mode env-kv : NAME=ONVAL,OFFVAL strict (nom [A-Za-z_][A-Za-z0-9_]*,
# valeurs sans espace ni `=` ni `,`, ONVAL != OFFVAL) ; hors mode, --env-kv
# est refuse (une variable posee hors env-kv ne serait jamais prouvee).
ENV_KV_NAME=""; ENV_KV_ON=""; ENV_KV_OFF=""
if [ "$SENT_MODE" = env-kv ]; then
    [ -n "$ENV_KV_ARG" ] || { echo "--env-kv exige en mode env-kv (NAME=ONVAL,OFFVAL)" >&2; exit 2; }
    case "$ENV_KV_ARG" in
        *=*,*) ;;
        *) echo "--env-kv malforme: '$ENV_KV_ARG' (NAME=ONVAL,OFFVAL attendu)" >&2; exit 2 ;;
    esac
    ENV_KV_NAME="${ENV_KV_ARG%%=*}"
    _kv_rest="${ENV_KV_ARG#*=}"
    ENV_KV_ON="${_kv_rest%%,*}"
    ENV_KV_OFF="${_kv_rest#*,}"
    printf '%s' "$ENV_KV_NAME" | grep -qE '^[A-Za-z_][A-Za-z0-9_]*$' \
        || { echo "--env-kv: nom invalide '$ENV_KV_NAME' ([A-Za-z_][A-Za-z0-9_]* attendu)" >&2; exit 2; }
    case "$ENV_KV_ON" in ''|*[!A-Za-z0-9_.-]*|*=*|*,*) echo "--env-kv: valeur ON invalide '$ENV_KV_ON'" >&2; exit 2 ;; esac
    case "$ENV_KV_OFF" in ''|*[!A-Za-z0-9_.-]*|*=*|*,*) echo "--env-kv: valeur OFF invalide '$ENV_KV_OFF'" >&2; exit 2 ;; esac
    [ "$ENV_KV_ON" != "$ENV_KV_OFF" ] || { echo "--env-kv: ONVAL == OFFVAL ('$ENV_KV_ON') — aucune bascule" >&2; exit 2; }
    [ "$SENTINELLE" = env.txt ] || { echo "REFUS env-kv: --sentinel '$SENTINELLE' sans objet (fichier env.txt impose)" >&2; exit 2; }
elif [ -n "$ENV_KV_ARG" ]; then
    echo "REFUS: --env-kv exige --mode env-kv (ou --levier mirrorlite)" >&2; exit 2
fi
# liste des valeurs acceptees (mode value) : entiers, VAL_ON dedans, OFF=0
VAL_OFF=0
case "$SENT_MODE" in value)
    _rest="$SENT_VALUES"; _vals_ok=1
    while [ -n "$_rest" ]; do
        _v="${_rest%%,*}"; case "$_rest" in *,*) _rest="${_rest#*,}" ;; *) _rest="" ;; esac
        case "$_v" in ''|*[!0-9]*) _vals_ok=0 ;; esac
    done
    [ "$_vals_ok" = 1 ] || { echo "--values malformé: '$SENT_VALUES' (entiers séparés par des virgules)" >&2; exit 2; }
    case ",$SENT_VALUES," in *",$VAL_ON,"*) ;; *) echo "--values '$SENT_VALUES' ne contient pas VAL_ON=$VAL_ON" >&2; exit 2 ;; esac
    case ",$SENT_VALUES," in *,0,*) ;; *) echo "--values '$SENT_VALUES' sans 0 (valeur OFF)" >&2; exit 2 ;; esac
    VAL_OFF=0
esac
# valeur lue pour le log : presence n'a pas de valeur numérique (ON=present)
case "$SENT_MODE" in presence) SENT_VAL_ON=present ;; value) SENT_VAL_ON="$VAL_ON" ;; env-kv) SENT_VAL_ON="$ENV_KV_ON" ;; esac
case "$SENT_MODE" in env-kv) VAL_OFF="$ENV_KV_OFF" ;; esac
case "$COUNT" in
    ''|*[!0-9]*) echo "COUNT malformé: $COUNT" >&2; exit 2 ;;
esac
[ "$COUNT" -ge 200 ] || { echo "COUNT=$COUNT <200 (≥200 paires exigées, refus de conclure en dessous)" >&2; exit 2; }
case "$INTERVAL" in
    *[!0-9.]*|'') echo "INTERVAL malformé: $INTERVAL" >&2; exit 2 ;;
esac
printf '%s' "$INTERVAL" | grep -qE '^[0-9]+(\.[0-9]+)?$' \
    || { echo "INTERVAL malformé: $INTERVAL (ex. 0.2)" >&2; exit 2; }
if [ "$SENT_MODE" != env-kv ]; then
    case "$VAL_ON" in ''|*[!0-9]*) echo "VAL_ON malformé: $VAL_ON" >&2; exit 2 ;; esac
fi

WP1="${WP1:-OFF}"; WP2="${WP2:-ON}"
if [ "$REVERSE" = 1 ]; then WP1="${WP1:-ON}"; WP2="${WP2:-OFF}"; fi
# (les deux sont resolus ci-dessous de facon inconditionnelle)
if [ "$REVERSE" = 1 ]; then WP1=ON; WP2=OFF; else WP1=OFF; WP2=ON; fi
# --only : l'unique manche est celle demandee (pas WP1=OFF par defaut).
if [ -n "$ONLY_MANCHE" ]; then WP1="$ONLY_MANCHE"; WP2=""; fi

MIN_PAIRS=200
DUR=$(awk -v n="$COUNT" -v i="$INTERVAL" 'BEGIN{printf "%.1f", n*i}')

BASE="${BASE:-https://192.168.100.6:11443}"
PFN="${PFN:-local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe}"
AUMID="${AUMID:-local.privategrove.unif_6w2t429x7kbpe!App}"
LOCK=/root/Dev/ps3/console.lock
LOCK_EVENTS=/root/Dev/ps3/console-events.log
SHARE=//192.168.100.100/xbox-dev
SHARE_DIR=gta-unif
# --- préflight Grove.exe (gta-unif uniquement, docs/perf/GROVE-EXE-PREFLIGHT.md) ---
_GROVE_PREFLIGHT_SRC=""
for _cand in "$(dirname "$0")/xbox-grove-preflight.sh" "/root/Dev/ps3/moteur/ps3base2/scripts/xbox-grove-preflight.sh" "/root/Dev/ps3/xbox-proof/scripts/xbox-grove-preflight.sh"; do
    if [ -r "$_cand" ]; then _GROVE_PREFLIGHT_SRC="$_cand"; break; fi
done
[ -n "$_GROVE_PREFLIGHT_SRC" ] || { echo "REFUS: préflight Grove.exe xbox-grove-preflight.sh introuvable" >&2; exit 2; }
# shellcheck source=/dev/null
. "$_GROVE_PREFLIGHT_SRC"
# --- garde de tour console (alternance lego/gta/forge, docs/perf/CONSOLE-TURN-GUARD.md) ---
_TURN_GUARD=""
for _cand in "$(dirname "$0")/xbox-turn-guard.sh" "/root/Dev/ps3/xbox-proof/scripts/xbox-turn-guard.sh"; do
    if [ -r "$_cand" ]; then _TURN_GUARD="$_cand"; break; fi
done
[ -n "$_TURN_GUARD" ] || { echo "REFUS tour: garde xbox-turn-guard.sh introuvable" >&2; exit 2; }
# shellcheck source=/dev/null
. "$_TURN_GUARD"
OUT="${OUT:-/root/Dev/ps3/xbox-proof/pixel-campaign${TAG:+-$TAG}}"
AGENT="pixel-campaign${TAG:+:$TAG}"
WALK_SCHED="${WALK_SCHED:-ly-@0.20:62}"
NAV_SECONDS="${NAV_SECONDS:-120}"        # ≤120 s exigé (budget ci-dessous)
BUDGET="${BUDGET:-960}"                  # ≤16 min exigé (2 manches + restauration)
DEADLINE=0

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
EXPECT_A_ID="${EXPECT_A_ID:-unversioned}"

CAND_SRC="${CAND_SRC_ARG:-${CAND_DLL:-}}"
CAND_MD5="${CAND_MD5-}"; CAND_SIZE="${CAND_SIZE-}"
EXPECT_ID="${EXPECT_ID:-}"   # vide = tout sauf unversioned (c36ba73b)

# ---- découverte des outils (chemins durables, jamais /tmp) --------------------
SCRIPT_DIR="$(cd "$(dirname "$0")" 2>/dev/null && pwd || pwd)"
find_tool() { # $1=nom -> chemin ou vide
    local name="$1" d
    for d in "$SCRIPT_DIR" /root/Dev/ps3/xbox-proof/scripts \
             /root/Dev/ps3/moteur/scripts \
             /root/Dev/ps3/moteur/ps3base2/scripts; do
        [ -n "$d" ] && [ -f "$d/$name" ] && { printf '%s' "$d/$name"; return 0; }
    done
    return 1
}
PIXEL_PROOF_PY="${PIXEL_PROOF_PY:-$(find_tool xbox-pixel-proof.py || true)}"

# ---- mode fixtures : dossiers deja captures (aucun boot, aucun contact) -------
# CAPTURE_DIR_ON + CAPTURE_DIR_OFF fournis : on saute les manches et on
# applique directement la preuve (fixtures de test, revue manuelle).
if [ -n "${CAPTURE_DIR_ON:-}${CAPTURE_DIR_OFF:-}" ] && [ -z "${CAND_SRC_ARG:-}" ]; then
    # --only sur fixtures : un seul dossier CAPTURE_DIR_(ON|OFF) + son log,
    # rapport preliminaire seul (aucun contact, aucun proof) — chemin de test.
    if [ -n "$ONLY_MANCHE" ]; then
        only_fix_dir=""
        if [ "$ONLY_MANCHE" = ON ]; then only_fix_dir="${CAPTURE_DIR_ON:-}"; else only_fix_dir="${CAPTURE_DIR_OFF:-}"; fi
        [ -n "$only_fix_dir" ] || { echo "REFUS fixtures --only: CAPTURE_DIR_${ONLY_MANCHE} exige pour --only $ONLY_MANCHE" >&2; exit 2; }
        [ -r "$only_fix_dir/ps3base.log" ] || { echo "REFUS fixtures --only: $only_fix_dir/ps3base.log absent (rapport impossible)" >&2; exit 2; }
        mkdir -p "$OUT/$ONLY_MANCHE" "$OUT/${ONLY_MANCHE,,}" 2>/dev/null || true
        echo "FIXTURES --only $ONLY_MANCHE : dossier deja capture, aucun boot, aucun proof"
        echo "  manche : $only_fix_dir"
        # write_only_report est definie plus bas (extraction) : en mode
        # fixtures le script sort avant sa definition — on appelle donc la
        # meme extraction via une relecture autonome ci-dessous.
        only_rc_fix=0
        python3 - "$only_fix_dir/ps3base.log" "$OUT/$ONLY_MANCHE/only-report.txt" "${ONLY_MANCHE,,}" "$(find "$only_fix_dir" -maxdepth 1 -name 'img-*.png' -type f 2>/dev/null | wc -l)" "$LEVIER" <<'PYFIX'
import os.path as _p, re, sys
log, out, label, nimg = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
levier = sys.argv[5] if len(sys.argv) > 5 else "frustumcull"
try:
    lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
except OSError:
    lines = []
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
inj = [t for t in (t_of(l) for l in lines if "vpad file: ly-" in l) if t is not None]
start = inj[-1] + 5.20 if inj else None
end = inj[-1] + 62.20 if inj else None
def inwin(l):
    t = t_of(l)
    return t is not None and start is not None and start <= t <= end
if levier == "smallcull":
    pat = re.compile(r"smallcull:\s*tested=(\d+)\s+skipped=(\d+)\s+skipped_us=(\d+)\s+threshold=(\d+)\s+draws=(\d+)")
    prefix = "smallcull"
else:
    pat = re.compile(r"frustumcull:\s*tested=(\d+)\s+skipped=(\d+)\s+skipped_state=(\d+)\s+vp_nonaffine=(\d+)\s+us=(\d+)")
    prefix = "frustumcull"
hits = [(i, pat.search(l)) for i, l in enumerate(lines) if pat.search(l)]
walk = [m for _, m in hits if inwin(lines[_])] if inj else []
rows = walk if walk else [m for _, m in hits]
tested = sum(int(m.group(1)) for m in rows); skipped = sum(int(m.group(2)) for m in rows)
extra3 = sum(int(m.group(3)) for m in rows); extra4 = sum(int(m.group(4)) for m in rows)
extra5 = sum(int(m.group(5)) for m in rows)
threshold = rows[-1].group(4) if (levier == "smallcull" and rows) else None
nlines = len(rows); last = rows[-1] if rows else None
ratio = (skipped / tested) if tested else 0.0
draw_vals = [int(m.group(1)) for l in lines for m in [re.search(r"counters:\s*draws\s+(\d+)", l)] if m]
draw_walk = [int(m.group(1)) for l in lines for m in [re.search(r"counters:\s*draws\s+(\d+)", l)] if m and inwin(l)] if inj and draw_vals else []
if draw_walk and nimg: draws_per_image = (max(draw_walk) - min(draw_walk)) / nimg
elif draw_vals and nimg: draws_per_image = (draw_vals[-1] - draw_vals[0]) / nimg
else: draws_per_image = 0.0
sent_lines = [l.strip() for l in lines if "sentinel=" in l]
gs = _p.join(_p.dirname(log), "grove-start.log")
if _p.isfile(gs):
    try: gslines = open(gs, encoding="utf-8", errors="replace").read().splitlines()
    except OSError: gslines = []
    sent_lines += [l.strip() for l in gslines if "sentinel=" in l]
sent = sent_lines[-1] if sent_lines else ""
want = label.upper(); mode_ok = ("mode=%s" % want) in sent and "sentinel=" in sent
if label == "off":
    verdict = "off de reference (aucune ligne %s: attendue)" % prefix if not rows else "INVALIDE: lignes %s: en OFF" % prefix
    rc = 0 if not rows else 4
elif not rows:
    verdict = "INVALIDE: aucune ligne %s: dans le log" % prefix; rc = 4
elif not mode_ok:
    verdict = "INVALIDE: ligne sentinelle mode=%s absente/mismatch (lu: %s)" % (want, sent or "<aucune>"); rc = 4
elif tested == 0:
    verdict = "INVALIDE: tested=0 (mecanisme jamais exerce)"; rc = 4
elif levier == "smallcull" and threshold != "16":
    verdict = "INVALIDE: threshold=%s != 16 (lu: %s)" % (threshold or "?", last.group(0) if last else "?"); rc = 4
elif ratio >= 0.10:
    verdict = "levier vivant"; rc = 0
else:
    verdict = "preliminaire mort (skipped/tested < 10 %)"; rc = 1
with open(out, "w") as f:
    f.write(f"manche={label}\n")
    f.write(f"levier={levier}\n")
    f.write(f"log={log} lignes_{prefix}={nlines}\n")
    if levier == "smallcull":
        f.write(f"tested={tested} skipped={skipped} skipped_us={extra3} threshold={threshold or '?'} draws_last={extra5}\n")
        if last: f.write("derniere_ligne=%s\n" % last.group(0).strip())
    else:
        f.write(f"tested={tested} skipped={skipped} skipped_state={extra3} vp_nonaffine={extra4} us={extra5}\n")
        if last: f.write("derniere_ligne=frustumcull: tested=%s skipped=%s skipped_state=%s vp_nonaffine=%s us=%s\n" % last.groups())
    f.write(f"skipped/tested={ratio:.4f} ({ratio*100:.1f} %)\n")
    f.write(f"draws/image={draws_per_image:.1f} (images capturees={nimg})\n")
    f.write(f"sentinelle_lue={sent}\n")
    f.write(f"verdict_preliminaire={verdict}\n")
    f.write(f"code_preliminaire={rc}\n")
sys.exit(rc)
PYFIX
        only_rc_fix=$?
        cat "$OUT/$ONLY_MANCHE/only-report.txt"
        printf '# PIXEL-CAMPAIGN --only %s (fixtures, aucun verdict pixel)\nonly=%s\n' "$ONLY_MANCHE" "$ONLY_MANCHE" > "$OUT/manifest.md"
        cat "$OUT/$ONLY_MANCHE/only-report.txt" >> "$OUT/manifest.md"
        echo "manifest : $OUT/manifest.md"
        guard_session_integrity || exit 5
        exit "$only_rc_fix"
    fi
    [ -n "${CAPTURE_DIR_ON:-}" ] && [ -n "${CAPTURE_DIR_OFF:-}" ] \
        || { echo "REFUS fixtures: CAPTURE_DIR_ON et CAPTURE_DIR_OFF exiges ensemble" >&2; exit 2; }
    [ -r "$PIXEL_PROOF_PY" ] || { echo "REFUS fixtures: xbox-pixel-proof.py introuvable" >&2; exit 2; }
    echo "FIXTURES pixel-campaign : dossiers deja captures, aucun boot"
    echo "  ON  : $CAPTURE_DIR_ON"
    echo "  OFF : $CAPTURE_DIR_OFF"
    echo "  preuve : python3 $PIXEL_PROOF_PY --pairs ON OFF --min $MIN_PAIRS"
    python3 "$PIXEL_PROOF_PY" --pairs "$CAPTURE_DIR_ON" "$CAPTURE_DIR_OFF" --min "$MIN_PAIRS"
    _fix_rc=$?
    guard_session_integrity || exit 5
    exit "$_fix_rc"
fi
if [ -n "${CAPTURE_DIR_ON:-}${CAPTURE_DIR_OFF:-}" ]; then
    echo "REFUS: CAPTURE_DIR_ON/OFF melanges avec une candidate ($CAND_SRC_ARG) — un mode a la fois" >&2
    exit 2
fi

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
cap_int=$(awk -v n="$COUNT" -v i="$INTERVAL" 'BEGIN{printf "%d", n*i}')
if [ -n "$ONLY_MANCHE" ]; then
    # une manche : nav + marche 62 s + captures + purge/deploiement/restauration
    [ "$BUDGET" -ge 360 ] || preflight_fail "BUDGET=$BUDGET trop petit pour 1 manche nav+captures + restauration"
    [ $(( NAV_SECONDS + 62 + cap_int + 300 )) -le "$BUDGET" ] \
        || preflight_fail "--only ${ONLY_MANCHE} : nav ${NAV_SECONDS}s + marche 62s + captures ${cap_int}s + réserve 300s > BUDGET=$BUDGET (augmenter BUDGET ≤960 ou réduire NAV_SECONDS/count/interval)"
else
    [ "$BUDGET" -ge 480 ] || preflight_fail "BUDGET=$BUDGET trop petit pour 2 manches nav+captures + restauration"
    # 2×(nav + marche 62 s) + captures DUR s + purge/déploiement/restauration (réserve)
    [ $(( 2 * (NAV_SECONDS + 62) + cap_int * 2 + 240 )) -le "$BUDGET" ] \
        || preflight_fail "2×(nav ${NAV_SECONDS}s + marche 62s) + captures ${cap_int}s×2 + réserve 240s > BUDGET=$BUDGET (augmenter BUDGET ≤960 ou réduire NAV_SECONDS/count/interval)"
fi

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
        preflight_fail "source candidate manquante (smb:_candidates/gta/<id>.dll, lien signé ou fichier local durable)" ;;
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
[ "$CAND_MD5" != "$A_MD5" ] || preflight_fail "candidate et c36ba73b ont le même md5 ($CAND_MD5) — levier ON/OFF exige la DLL candidate, pas la référence"

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"
[ -r "$PIXEL_PROOF_PY" ] || preflight_fail "xbox-pixel-proof.py introuvable (découverte durable)"

# ---- refus si la DLL n'expose pas le levier ------------------------------
# Fichier local : chaîne d'armement exigée (frustumcull teste `tested=`,
# smallcull son compteur) — sinon exit 2 AVANT tout contact : une manche
# sans compteur serait injugeable. Sources lien/smb : non vérifiables
# localement — la preuve est exigée dans les logs de session, sinon code 4.
dll_has_string() { # $1=fichier local $2=chaîne -> 0 si présente (ASCII ou UTF-16LE)
    local f="$1" needle="$2" tmp hits=0
    tmp=$(mktemp "${TMPDIR:-/tmp}/xbox-pixel-campaign-strings.XXXXXX") || return 1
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
LEVIER_NEEDLE=""; LEVIER_ARM=""; LEVIER_ARM_DESC=""
case "$LEVIER" in
    frustumcull)
        LEVIER_NEEDLE='frustumcull: tested='
        LEVIER_ARM='frustumcull: tested=[1-9][0-9]* skipped=[1-9][0-9]* .*us=[1-9][0-9]*'
        LEVIER_ARM_DESC='frustumcull: tested>0 skipped>0 us>0' ;;
    smallcull)
        # smallcull16-0745 : ligne `smallcull: tested=%llu skipped=%llu
        # skipped_us=%llu threshold=%u draws=%llu` (rsx_renderer, fenetre 60
        # presents) — l'ancienne aiguille 'smallcull: skipped=' (0502) ne
        # matche plus ce format ; motif d'armement sur tested+skipped+us.
        LEVIER_NEEDLE='smallcull: tested='
        LEVIER_ARM='smallcull: tested=[1-9][0-9]* skipped=[1-9][0-9]* .*skipped_us=[1-9][0-9]*'
        LEVIER_ARM_DESC='smallcull: tested>0 skipped>0 skipped_us>0 threshold=16' ;;
    mirrorlite)
        # mirror-vb2-0902 / mirror-lite-hist-0452 : ligne `mirrorlite:
        # us_per_draw p50=… avg=… candidates=… hash_hits=…` (fenetre 5000
        # draws, wgpu_backend.cpp). Compteurs gates par ML_COUNTERS, lui-meme
        # suspendu a ML_LITE : en OFF (PS3BASE_MIRROR_LITE=0) aucune ligne ne
        # sort, en ON hash_hits croit des la nav — c est la preuve de bascule.
        LEVIER_NEEDLE='mirrorlite: us_per_draw'
        LEVIER_ARM='mirrorlite: .*hash_hits=[1-9][0-9]*'
        LEVIER_ARM_DESC='mirrorlite: hash_hits>0' ;;
esac
LEVIER_WARN_STR=""
if [ "$CAND_KIND" = local ]; then
    command -v strings >/dev/null || preflight_fail "strings absent du PATH (contrôle binaire levier:)"
    dll_has_string "$CAND_SRC" "$LEVIER_NEEDLE" \
        || preflight_fail "DLL $CAND_SRC sans compteur de mécanisme '$LEVIER_NEEDLE' — armement injugeable, session refusée"
    if [ "$LEVIER" = mirrorlite ]; then
        dll_has_string "$CAND_SRC" "$ENV_KV_NAME" \
            || preflight_fail "DLL $CAND_SRC sans la variable '$ENV_KV_NAME' ($LEVIER_NEEDLE present mais kill-switch absent) — bascule injugeable, session refusée"
    fi
else
    LEVIER_WARN_STR="source candidate $CAND_KIND : compteur levier non vérifiable localement — preuve exigée aux logs : '$LEVIER_ARM_DESC' dans la manche ON (sinon INVALIDE code 4)"
fi

if [ "$DRY_RUN" = 1 ]; then
    turn_guard_check gta --dry-run || true
    echo "  Grove.exe: préflight md5 relu en flux AVANT/APRES les manches (8014db23…/295424 o) ; écart ⇒ GROVE-DIRTY.txt + exit 3"
    echo "DRY-RUN pixel-campaign ($LEVIER) — aucun contact console/SMB, aucun verrou pris${ONLY_MANCHE:+ --only ${ONLY_MANCHE}}"
    if [ "$CAND_KIND" = url ]; then
        echo "  candidate : lien signé $CAND_SRC (pipe curl|smbclient) md5=$CAND_MD5 size=${CAND_SIZE:-?}"
    elif [ "$CAND_KIND" = smb ]; then
        echo "  candidate : $CAND_SRC (copie NAS->jeu puis md5 flux) md5=$CAND_MD5 size=${CAND_SIZE:-?}"
    else
        echo "  candidate : $CAND_SRC md5=$CAND_MD5 size=${CAND_SIZE:-$cand_size_now}"
    fi
    echo "  référence : $A_DLL md5=$A_MD5 size=$A_SIZE (= c36ba73b, restaurée et prouvée en fin de session)"
    if [ "$SENT_MODE" = presence ]; then
        _d1_desc="sentinelle $SENTINELLE=present (fichier vide)"; _d2_desc="sentinelle $SENTINELLE=absent (retirée)"
    elif [ "$SENT_MODE" = env-kv ]; then
        _v1="$ENV_KV_OFF"; [ "$WP1" = ON ] && _v1="$ENV_KV_ON"
        _v2="$ENV_KV_ON"; [ "$WP2" = OFF ] && _v2="$ENV_KV_OFF"
        _d1_desc="env.txt $ENV_KV_NAME=$_v1 (relu put+get avant boot)"; _d2_desc="env.txt $ENV_KV_NAME=$_v2 (relu put+get avant boot)"
    else
        _d1_desc="sentinelle $SENTINELLE=$([ "$WP1" = ON ] && echo "$VAL_ON" || echo "$VAL_OFF")"; _d2_desc="sentinelle $SENTINELLE inversée"
    fi
    echo "  séquence : déploiement unique (md5 flux) -> manche $WP1 ($_d1_desc, mode $SENT_MODE, nav≤${NAV_SECONDS}s, $COUNT captures × ${INTERVAL}s = ${DUR}s) -> manche $WP2 ($_d2_desc) -> xbox-pixel-proof.py --pairs <ON> <OFF> --min $MIN_PAIRS"
    echo "             vérification sentinelle AVANT captures (grove-start.log relu au boot : mode/valeur du build contre manche attendue ; mismatch ou ligne absente => manche abandonnée code 4, 0 capture${SENT_MODE:+ ; mode $SENT_MODE${ENV_KV_NAME:+ : $ENV_KV_NAME=$ENV_KV_ON/$ENV_KV_OFF dans env.txt, bascule prouvee par les compteurs du levier relus avant captures}})"
    echo "             captures nommées img-0001.png…img-$(printf '%04d' "$COUNT").png par manche, appariées par nom (img-XXXX.png) ; même vpad ($WALK_SCHED), même seed, mêmes intervalles"
    echo "  preuve exigée : '$LEVIER_ARM_DESC' dans ps3base.log manche ON ; OFF doit journaliser le levier désactivé/absent"
    if [ -n "$ONLY_MANCHE" ]; then
        echo "  --only $ONLY_MANCHE : UNE manche seule (purge, deploiement md5 flux, nav, sentinelle mode=${ONLY_MANCHE} verifiee AVANT captures, marche $COUNT captures), PAS de comparaison pixel ni de xbox-pixel-proof.py dans cette manche"
        if [ "$LEVIER" = smallcull ]; then
            echo "             rapport preliminaire attendu : manifest.md + compteurs smallcull: tested/skipped/skipped_us/threshold/draws + draws/image, verdict 'levier vivant' si skipped/tested >= 10 % (sinon preliminaire mort, manche ON invalide)"
        else
            echo "             rapport preliminaire attendu : manifest.md + compteurs frustumcull: tested/skipped/skipped_state/vp_nonaffine/us + draws/image, verdict 'levier vivant' si skipped/tested >= 10 % (sinon preliminaire mort, manche ON invalide)"
        fi
        echo "             refus --only sans verification mode=ON|OFF dans le log du build (mode presence explicite exige) ; mismatch/ligne absente => manche invalide code 4, comme le chemin deux manches"
        echo "             budget : ${BUDGET}s (≤960) ; sortie : $OUT/$ONLY_MANCHE/ manifest.md session.log"
    fi
    echo "  déterminisme : la preuve ON/OFF elle-même le vérifie — scène divergente ⇒ 'divergent' (signal, pas un OK)"
    echo "  verdicts : 0 preuve OK (≥$MIN_PAIRS paires, 0 écart) ; 1 divergent ; 2 preuve insuffisante (<$MIN_PAIRS) ; 3 restauration KO ; 4 manche invalide"
    echo "  budget : ${BUDGET}s (≤960 = 16 min) ; sortie : $OUT/{ON,OFF,on,off}/ manifest.md session.log"
    echo "  garde-fous : flock -n fd9 + garde de tour + append-only, Grove étranger refusé, md5 relu en flux, trap EXIT"
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR sortie=$OUT/"
    exit 0
fi

# ---- état de session / journaux ------------------------------------------------
mkdir -p "$OUT/on" "$OUT/off" "$OUT/$WP1" ${WP2:+"$OUT/$WP2"} || exit 4
JAR="$OUT/jar"; HDR="$OUT/hdr"; LOG="$OUT/session.log"
: > "$LOG"
{ printf 'levier=%s\nval_on=%s\nsentinelle=%s\nsent_mode=%s\nsent_values=%s\nenv_kv=%s\ncount=%s\ninterval=%s\nreverse=%s\nonly=%s\n' \
    "$LEVIER" "$VAL_ON" "$SENTINELLE" "$SENT_MODE" "$SENT_VALUES" "${ENV_KV_NAME:+$ENV_KV_NAME=$ENV_KV_ON,$ENV_KV_OFF}" "$COUNT" "$INTERVAL" "$REVERSE" "${ONLY_MANCHE:-none}" > "$OUT/session-meta.txt"; }
{ printf 'candidate_src=%s\ncandidate_kind=%s\ncandidate_md5=%s\ncandidate_size=%s\n' \
    "$CAND_SRC" "$CAND_KIND" "$CAND_MD5" "${CAND_SIZE:-$cand_size_now}" >> "$OUT/session-meta.txt"; }

say() { printf '%s  %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }

LOCKED=0; APP_PID=""; TOK=""; RESULT="unknown"; LAUNCHED=0
SHARE_TOUCHED=0; GROVE_DIRTY=""
RESTORED=0; CLEANUP_DONE=0; MANCHE_LABEL=""
SMB_AUTH="${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}"
[ -r "$SMB_AUTH" ] || SMB_AUTH=/root/.xbox-smb
die() { say "ABORT: $*"; exit 1; }
invalid() { say "INVALIDE: $*"; exit 4; }

# ---- outillage portail (repris de xbox-two-boot-session.sh, même conventions) --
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
    local code
    code=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 \
        -b "$JAR" -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -F "file=@$1;filename=$2" -o /dev/null -w '%{http_code}' \
        "$BASE/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PFN&path=$3&filename=$2" \
        2>/dev/null || echo 000)
    printf '%s' "$code"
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
# capture d'UNE image : $1=chemin de destination final (img-XXXX.png).
# Réessaie jusqu'à 3 fois (même nom, même rang) ; le rang est attribué par
# l'ordre d'horloge (appels séquentiels), jamais par l'ordre des réussites.
shoot_to() {
    local dest="$1" code att
    for att in 1 2 3; do
        code=$(curl -sS -k --connect-timeout 10 --max-time 40 -o "$dest" -w '%{http_code}' "$BASE/ext/screenshot") || code=000
        if [ "$code" = 200 ] && [ -s "$dest" ]; then return 0; fi
        rm -f "$dest"; sleep 1
    done
    say "capture $dest FAILED http=$code (apres 3 tentatives)"
    return 1
}
max_counter() { grep -oE "$2" "$1" 2>/dev/null | grep -oE '[0-9]+$' | sort -n | tail -1; }
seed() { # $1=dossier hôte $2=fichier local $3=nom distant $4=contenu attendu (relit et prouve)
    local host="$1" f="$2" name="$3" expect="$4" code rb
    code=$(put_file "$f" "$name" '%5CLocalState'); say "put $name http=$code"
    [ "$code" = 200 ] || return 1
    sleep 1; get_file "$name" "$host/$name.readback"
    rb=$(cat "$host/$name.readback" 2>/dev/null | tr -d '\r\n')
    [ "$rb" = "$expect" ] || { say "relecture $name = '$rb' (attendu '$expect')"; return 1; }
    say "$SENTINELLE déposé et relu = '$expect'"; return 0
}
sentinel_listed_size() { # taille listee de $SENTINELLE dans \LocalState, ou vide si absentee
    list_dir '\LocalState' 2>/dev/null | awk -F'\t' -v n="$SENTINELLE" '$1 == n { print $2; exit }'
}
seed_presence() { # $1=manche (ON|OFF) : presence -> fichier vide déposé+relu ; OFF -> retiree+prouvee absente
    local want="$1" code sz
    if [ "$want" = ON ]; then
        : > "$OUT/.sentinel-spot"
        code=$(put_file "$OUT/.sentinel-spot" "$SENTINELLE" '%5CLocalState'); say "put $SENTINELLE (presence ON, fichier vide) http=$code"
        rm -f "$OUT/.sentinel-spot"
        [ "$code" = 200 ] || return 1
        sleep 1; sz=$(sentinel_listed_size)
        # preuve : le nom figure au listage, taille 0 (fichier vide déposé)
        [ -n "$sz" ] && [ "$sz" = 0 ] || { say "relecture presence $SENTINELLE non prouvee (liste LocalState: '${sz:-absent}')"; return 1; }
        say "sentinelle presence $SENTINELLE déposé (fichier vide, relu au listage)"; return 0
    else
        del_file "$SENTINELLE" >/dev/null 2>&1 || true
        sleep 1; sz=$(sentinel_listed_size)
        [ -z "$sz" ] || { say "presence OFF non prouvee : $SENTINELLE encore listee (taille=$sz) apres retrait"; return 1; }
        say "sentinelle presence $SENTINELLE retiree (absence prouvee au listage)"; return 0
    fi
}
check_sentinel_log() { # $1=fichier log relu $2=manche (ON|OFF) -> 0 si la ligne de boot correspond
    # presence (frustumcull-on) : `frustumcull: sentinel=found|absent env=… mode=ON|OFF`
    # value frustumcull legacy : pas de ligne dédiée -> repli sur les compteurs
    #   (tested= en ON, aucune ligne en OFF) vérifiés ailleurs ; ici : rien à exiger.
    # value smallcull : `runtime: LocalState smallcull -> PS3BASE_SMALLCULL_MAX_VERTS=%lu`
    local f="$1" want="$2" line mode env_v exp_sentinel=found
    [ "$want" = ON ] || exp_sentinel=absent
    case "$SENT_MODE:$LEVIER" in
        presence:*)
            line=$(grep -a 'sentinel=' "$f" 2>/dev/null | tail -n1 || true)
            [ -n "$line" ] || { say "sentinelle presence : ligne 'sentinel=' absente de $f (boot sans journal du levier)"; return 1; }
            mode=$(printf '%s' "$line" | sed -n 's/.*mode=\(ON\|OFF\).*/\1/p')
            env_v=$(printf '%s' "$line" | sed -n 's/.*sentinel=\([a-z]*\).*/\1/p')
            if [ "$mode" != "$want" ] || [ "$env_v" != "$exp_sentinel" ]; then
                say "sentinelle presence MISMATCH manche $want : lu '$line' (attendu sentinel=$exp_sentinel … mode=$want)"; return 1
            fi
            say "sentinelle presence OK manche $want : '$line'"; return 0 ;;
        value:smallcull)
            line=$(grep -a 'LocalState smallcull' "$f" 2>/dev/null | tail -n1 || true)
            if [ "$want" = ON ]; then
                [ -n "$line" ] || { say "sentinelle value smallcull : ligne 'LocalState smallcull' absente (manche ON attendue VAL_ON=$VAL_ON)"; return 1; }
                env_v=$(printf '%s' "$line" | sed -n 's/.*PS3BASE_SMALLCULL_MAX_VERTS=\([0-9]*\).*/\1/p')
                [ "$env_v" = "$VAL_ON" ] || { say "sentinelle value smallcull MISMATCH manche ON : lu '$line' (attendu PS3BASE_SMALLCULL_MAX_VERTS=$VAL_ON)"; return 1; }
            else
                if [ -n "$line" ] && [ "$line" != "${line/PS3BASE_SMALLCULL_MAX_VERTS=0}" ]; then :; fi
                if [ -n "$line" ]; then
                    env_v=$(printf '%s' "$line" | sed -n 's/.*PS3BASE_SMALLCULL_MAX_VERTS=\([0-9]*\).*/\1/p')
                    if [ -n "$env_v" ] && [ "$env_v" != "$VAL_OFF" ]; then
                        say "sentinelle value smallcull MISMATCH manche OFF : lu '$line' (attendu PS3BASE_SMALLCULL_MAX_VERTS=$VAL_OFF ou aucune ligne)"; return 1
                    fi
                fi
            fi
            say "sentinelle value smallcull OK manche $want : '${line:-<aucune ligne, OFF par défaut>}'"; return 0 ;;
        value:frustumcull)
            say "sentinelle value frustumcull-legacy : pas de ligne dedicated — armement prouve par les compteurs tested/skipped/us (fin de manche)"; return 0 ;;
        env-kv:mirrorlite)
            # pas de ligne de boot dediee : la bascule se lit dans les
            # compteurs deja emis pendant la nav (fenetres 5000 draws).
            # ON : `mirrorlite: … hash_hits>0` obligatoire (mecanisme exerce) ;
            # OFF : aucune ligne `mirrorlite:` (compteurs gates par
            # ML_COUNTERS <- ML_LITE = PS3BASE_MIRROR_LITE). Un env.txt non
            # consomme par le build laisse les deux manches ON ou le defaut
            # ON : la manche OFF le detecte AVANT toute capture (code 4).
            if [ "$want" = ON ]; then
                line=$(grep -a 'mirrorlite:' "$f" 2>/dev/null | tail -n1 || true)
                [ -n "$line" ] || { say "env-kv mirrorlite : aucune ligne 'mirrorlite:' dans $f (manche ON attendue $ENV_KV_NAME=$ENV_KV_ON — variable non prise ou nav sans fenetre)"; return 1; }
                case "$line" in
                    *hash_hits=[1-9]*) ;;
                    *) say "env-kv mirrorlite MISMATCH manche ON : ligne sans hash_hits>0 : '$line' (attendu hash_hits>0, $ENV_KV_NAME=$ENV_KV_ON)"; return 1 ;;
                esac
                say "env-kv mirrorlite OK manche ON : '$line'"; return 0
            else
                line=$(grep -a 'mirrorlite:' "$f" 2>/dev/null | tail -n1 || true)
                if [ -n "$line" ]; then
                    say "env-kv mirrorlite MISMATCH manche OFF : ligne 'mirrorlite:' presente : '$line' (attendu aucune ligne, $ENV_KV_NAME=$ENV_KV_OFF — env.txt non consomme ?)"; return 1
                fi
                say "env-kv mirrorlite OK manche OFF : aucune ligne 'mirrorlite:' ($ENV_KV_NAME=$ENV_KV_OFF)"; return 0
            fi ;;
    esac
    return 0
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
    if [ -n "${LOCK_SNAP_SIZE:-}" ] && [ "$LOCK_SNAP_SIZE" -gt 0 ] 2>/dev/null; then
        pre_md5=$(head -c "$LOCK_SNAP_SIZE" "$LOCK" 2>/dev/null | md5sum | cut -d' ' -f1 || true)
        if [ "$pre_md5" != "$LOCK_SNAP_MD5" ]; then
            bad="${bad:+$bad; }préfixe réécrit (md5 connu=${LOCK_SNAP_MD5}, préfixe=${pre_md5})"
        fi
    fi
    if [ -n "${LOCK_SNAP_SIZE:-}" ] && [ -n "${LOCK_SNAP_MD5:-}" ]; then
        if [ -n "$bad" ]; then
            printf '[%s] ALERTE-INTEGRITE %s pid=%s: %s | dernière ligne connue: %s\n' \
                "$(date -Is)" "$phase" "$$" "$bad" "${LOCK_LAST_LINE:-<aucune>}" \
                >> "$LOCK_EVENTS" 2>/dev/null || true
        fi
    fi
    return 0
}
lock_mirror() { # $1=phase : copie durable des 5 dernières lignes de console.lock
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
        del_file "$SENTINELLE" >/dev/null 2>&1 || true
        del_file env.txt >/dev/null 2>&1 || true
        say "cleanup: sentinelle $SENTINELLE/env.txt supprimées (best-effort)"
    fi
    if [ "$SHARE_TOUCHED" = 1 ] && [ "$RESTORED" != 1 ]; then
        say "cleanup: restauration c36ba73b (lancée=$LAUNCHED)"
        restore_ref || alarm "c36ba73b NON restaurée sur $SHARE/$SHARE_DIR — intervention manuelle requise"
    else
        RESTORED=1
    fi
    rm -f "$OUT"/*.readback "$OUT"/share-current.dll "$OUT"/readback.dll \
          "$OUT"/restore-readback.dll "$OUT"/prev-ps3base_uwp.dll \
          "$OUT/on"/*.readback "$OUT/off"/*.readback "$OUT/ON"/*.readback "$OUT/OFF"/*.readback 2>/dev/null || true
    say "temporaires purgés (aucun dépôt intermédiaire, aucun fichier >50 Mo hors artefacts)"
    # trap EXIT : re-contrôle Grove.exe en flux (même exigence que la
    # restauration DLL) — écart ⇒ marqueur gta-unif/GROVE-DIRTY.txt + code 3.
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
    guard_session_integrity || exit 5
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

# ---- purge cache (AVANT manche 1 uniquement, JAMAIS entre manches) ------------
# Meme raison que deux-boots : sans purge prouvee avant manche 1, le cache
# pipelines disque rendrait la 1ere manche deja chaude. Entre manches :
# aucune purge, aucun redeploiement — seule la sentinelle change.
purge_cache() { # $1=dossier manche1 (preuve dans purge.log)
    local rdir="$1" name probe ok=1 n_pc=0
    mkdir -p "$rdir" || die "dossier de manche illisible: $rdir"
    : > "$rdir/purge.log"
    for name in wgpu-pipeplan.bin wgpu-pipeplan.tmp wgpu-words.bin; do
        del_file_sc "$name" >>"$rdir/purge.log" 2>&1 || true
        del_file "$name" >>"$rdir/purge.log" 2>&1 || true
    done
    list_dir '\LocalState\pipecache' > "$rdir/pipecache-list-before.txt" 2>/dev/null || true
    while IFS=$'\t' read -r _nm _sz; do
        [ -n "${_nm:-}" ] || continue
        case "$_nm" in key-*.bin|key-*.bin.tmp) n_pc=$((n_pc+1)); del_file_pc "$_nm" >>"$rdir/purge.log" 2>&1 || true ;; esac
    done < "$rdir/pipecache-list-before.txt"
    say "purge pipecache : $n_pc clé(s) listée(s) avant manche 1 (voir purge.log)"
    list_dir '\LocalState\pipecache' > "$rdir/pipecache-list-after.txt" 2>/dev/null || true
    if grep -qE '^key-' "$rdir/pipecache-list-after.txt" 2>/dev/null; then
        alarm "purge pipecache INCOMPLETE : clés encore listées après suppression (voir $rdir/pipecache-list-after.txt)"
        ok=0
    fi
    for probe in wgpu-pipeplan.bin wgpu-words.bin; do
        rm -f "$rdir/probe-$probe"
        get_file_sc "$probe" "$rdir/probe-$probe" 30 || true
        if [ -s "$rdir/probe-$probe" ]; then
            alarm "purge $probe INCOMPLETE manche $MANCHE_LABEL, reste $(stat -c %s "$rdir/probe-$probe") o — cache résiduel"
            ok=0
        fi
        rm -f "$rdir/probe-$probe"
    done
    [ "$ok" = 1 ] || die "purge du cache non prouvée manche $MANCHE_LABEL — manche 1 ne serait pas froide"
    say "purge shader_cache/pipeplan/pipecache prouvée avant manche $MANCHE_LABEL (voir $rdir/purge.log)"
}

# ---- extraction compteurs (fenetre marche + armement levier) ------------------
extract_manche() { # $1=dossier manche -> manche-extract.txt
    local rdir="$1" log="$1/ps3base.log" out="$1/manche-extract.txt"
    mkdir -p "$rdir" || die "dossier de manche illisible: $rdir"
    python3 - "$log" "$out" "$LEVIER_ARM" <<'PY'
import re, sys
log, out, arm_pat = sys.argv[1], sys.argv[2], sys.argv[3]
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
armed = sum(1 for l in lines if re.search(arm_pat, l) and inwin(l))
txt = "\n".join(lines)
with open(out, "w") as f:
    f.write(f"t_inj={inj[-1] if inj else '?'}\n")
    f.write(f"shader_dumped_walk={cnt(r'shader dumped', True)}\n")
    f.write(f"slowcreate_shader_walk={cnt(r'SLOWCREATE shader', True)}\n")
    f.write(f"slowcreate_pipeline_walk={cnt(r'SLOWCREATE pipeline', True)}\n")
    f.write(f"slowcreate_all={cnt(r'SLOWCREATE')}\n")
    f.write(f"device_lost={cnt(r'DEVICE LOST|device lost')}\n")
    f.write(f"levier_arme_walk={armed}\n")
    f.write("levier_lignes=" + ",".join(l.strip() for l in lines if "frustumcull:" in l or "smallcull:" in l) + "\n")
PY
    say "extraction manche $MANCHE_LABEL/$(basename "$rdir") -> $out"
    cat "$out" | tee -a "$LOG"
}

# ---- rapport preliminaire frustumcull (--only) --------------------------------
# Extrait les compteurs frustumcull: de $1/ps3base.log (somme des deltas
# emisses par fcull_dump_and_reset — valeur = fenetre, pas cumul) et les
# draws par image (delta counters: draws entre fenetre de marche et compteur
# d'images captures). Append dans $2/only-report.txt (toujours produit, meme
# si la manche est invalide : le rapport dit POURQUOI) ; logge dans session.log.
# $1=dossier manche  $2=label (on|off) $3=nb captures effectuees
# Retourne, via stdout, un code : 0 levier vivant, 1 preliminaire mort,
# 4 manche invalide (mode=ON|OFF refuse, tested=0, ligne absente, ou
# sentinelle presence non confirmee dans le log de la manche).
write_only_report() {
    local rdir="$1" label="$2" nimg="$3" log="$1/ps3base.log" out="$1/only-report.txt" rc=0
    mkdir -p "$rdir" || { say "rapport --only: dossier de manche illisible: $rdir"; return 4; }
    python3 - "$log" "$out" "$label" "$nimg" "$LEVIER" <<'PY'
import re, sys
log, out, label, nimg = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
if len(sys.argv) < 6: sys.exit(3)
levier = sys.argv[5]
try:
    lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
except OSError:
    lines = []
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
# fenetre de marche : meme ancrage que extract_manche (derniere injection ly-)
inj = [t for t in (t_of(l) for l in lines if "vpad file: ly-" in l) if t is not None]
start = inj[-1] + 5.20 if inj else None
end = inj[-1] + 62.20 if inj else None
def inwin(l):
    t = t_of(l)
    return t is not None and start is not None and start <= t <= end
# compteurs du levier : deltas par fenetre -> somme sur la marche (fenetre
# derniere ligne = fenetre finale si pas d'ancre ly- : priorite fenetre).
# frustumcull: tested/skipped/skipped_state/vp_nonaffine/us ;
# smallcull16-0745: tested/skipped/skipped_us/threshold/draws (threshold lu).
if levier == "smallcull":
    pat = re.compile(r"smallcull:\s*tested=(\d+)\s+skipped=(\d+)\s+skipped_us=(\d+)\s+threshold=(\d+)\s+draws=(\d+)")
    prefix = "smallcull"
else:
    pat = re.compile(r"frustumcull:\s*tested=(\d+)\s+skipped=(\d+)\s+skipped_state=(\d+)\s+vp_nonaffine=(\d+)\s+us=(\d+)")
    prefix = "frustumcull"
hits = [(i, pat.search(l)) for i, l in enumerate(lines) if pat.search(l)]
walk = [m for _, m in hits if inwin(lines[_])] if inj else []
rows = walk if walk else [m for _, m in hits]
tested = sum(int(m.group(1)) for m in rows)
skipped = sum(int(m.group(2)) for m in rows)
extra3 = sum(int(m.group(3)) for m in rows)
extra4 = sum(int(m.group(4)) for m in rows)
extra5 = sum(int(m.group(5)) for m in rows)
threshold = rows[-1].group(4) if (levier == "smallcull" and rows) else None
nlines = len(rows)
last = rows[-1] if rows else None
ratio = (skipped / tested) if tested else 0.0
# draws cumulatif `counters: draws N` : delta marche / images captures.
draw_vals = [int(m.group(1)) for l in lines for m in [re.search(r"counters:\s*draws\s+(\d+)", l)] if m]
draw_walk = []
if inj and draw_vals:
    draw_walk = [int(m.group(1)) for l in lines for m in [re.search(r"counters:\s*draws\s+(\d+)", l)] if m and inwin(l)]
if draw_walk and nimg:
    draws_per_image = (max(draw_walk) - min(draw_walk)) / nimg
elif draw_vals and nimg:
    draws_per_image = (draw_vals[-1] - draw_vals[0]) / nimg
else:
    draws_per_image = 0.0
# ligne sentinelle : presence exige mode=ON|OFF explicite dans le log lu —
# c'est LA verification exigee par --only (item 2) : absence/mismatch invalide.
# La ligne de boot vit dans grove-start.log (say() coquille) ; le repli
# ps3base.log couvre le miroir eventuel — check_sentinel_log (avant captures)
# est l'autorite, ce rapport re-verifie sur les deux fichiers archives.
import os.path as _p
sent_lines = [l.strip() for l in lines if "sentinel=" in l]
gs = _p.join(_p.dirname(log), "grove-start.log")
if _p.isfile(gs):
    try:
        gslines = open(gs, encoding="utf-8", errors="replace").read().splitlines()
    except OSError:
        gslines = []
    sent_lines += [l.strip() for l in gslines if "sentinel=" in l]
sent = sent_lines[-1] if sent_lines else ""
want = label.upper()
mode_ok = ("mode=%s" % want) in sent and "sentinel=" in sent
# verdict preliminaire (definitions item 3)
if label == "off":
    verdict = "off de reference (aucune ligne %s: attendue)" % prefix if not rows else "INVALIDE: lignes %s: en OFF" % prefix
    rc = 0 if not rows else 4
elif not rows:
    verdict = "INVALIDE: aucune ligne %s: dans le log" % prefix
    rc = 4
elif not mode_ok:
    verdict = "INVALIDE: ligne sentinelle mode=%s absente/mismatch (lu: %s)" % (want, sent or "<aucune>")
    rc = 4
elif tested == 0:
    verdict = "INVALIDE: tested=0 (mecanisme jamais exerce)"
    rc = 4
elif levier == "smallcull" and threshold != "16":
    verdict = "INVALIDE: threshold=%s != 16 (lu: %s)" % (threshold or "?", last.group(0) if last else "?")
    rc = 4
elif ratio >= 0.10:
    verdict = "levier vivant"
    rc = 0
else:
    verdict = "preliminaire mort (skipped/tested < 10 %)"
    rc = 1
with open(out, "w") as f:
    f.write(f"manche={label}\n")
    f.write(f"levier={levier}\n")
    f.write(f"log={log} lignes_{prefix}={nlines}\n")
    if levier == "smallcull":
        f.write(f"tested={tested} skipped={skipped} skipped_us={extra3} threshold={threshold or '?'} draws_last={extra5}\n")
        if last:
            f.write("derniere_ligne=%s\n" % last.group(0).strip())
    else:
        f.write(f"tested={tested} skipped={skipped} skipped_state={extra3} vp_nonaffine={extra4} us={extra5}\n")
        if last:
            f.write("derniere_ligne=frustumcull: tested=%s skipped=%s skipped_state=%s vp_nonaffine=%s us=%s\n" % last.groups())
    f.write(f"skipped/tested={ratio:.4f} ({ratio*100:.1f} %)\n")
    f.write(f"draws/image={draws_per_image:.1f} (images capturees={nimg})\n")
    f.write(f"sentinelle_lue={sent}\n")
    f.write(f"verdict_preliminaire={verdict}\n")
    f.write(f"code_preliminaire={rc}\n")
sys.exit(rc)
PY
    rc=$?
    say "rapport --only $label -> $out (code preliminaire $rc)"
    cat "$out" 2>/dev/null | tee -a "$LOG" || true
    return "$rc"
}

# ---- une manche (OFF ou ON, meme protocole de mesure) --------------------------
# $1=dossier $2=valeur sentinelle $3=reserve_apres_nav_s ; label global MANCHE_LABEL (on|off)
run_manche() {
    local ldir="$1" val="$2" reserve="$3"
    local nav_deadline step=0 S code i
    local D="" F="" seen_id="" WORLD=no rows="" pid="" launch=""
    local t_start t_end
    t_start=$(date +%s)
    say "=== manche $MANCHE_LABEL ($SENTINELLE=$val, nav jusqu'à $(date -d "@$(( DEADLINE - reserve ))" +%H:%M:%S), réserve ${reserve}s) ==="
    printf '%s manche_start=%s sentinelle=%s\n' "$MANCHE_LABEL" "$(date -Iseconds)" "$val" >> "$OUT/manche-times.txt"
    mkdir -p "$ldir" || die "dossier de manche illisible: $ldir"

    # sentinelles/sondes résiduelles retirées (hors cache pipelines)
    for f in chunk150 ledger frameprof.csv critpath.bin frametimeline.csv frames.bin; do
        del_file "$f" >/dev/null 2>&1 || true
    done
    if [ "$SENT_MODE" = presence ]; then
        seed_presence "$MANCHE_LABEL" || die "sentinelle presence $SENTINELLE $MANCHE_LABEL non prouvee (dépot/retrait+relecture listage)"
    elif [ "$SENT_MODE" = env-kv ]; then
        # variable d environnement dans LocalState\env.txt, deposee et relue
        # avant boot (meme seed() que le mode value) : ON=$ENV_KV_ON,
        # OFF=$ENV_KV_OFF. La prise effective est prouvee par les compteurs
        # du levier relus AVANT captures (check_sentinel_log env-kv), jamais
        # presumee sur la seule relecture du fichier.
        printf '%s=%s\n' "$ENV_KV_NAME" "$val" > "$ldir/env.txt"
        seed "$ldir" "$ldir/env.txt" env.txt "$ENV_KV_NAME=$val" || die "env.txt ($ENV_KV_NAME=$val) $MANCHE_LABEL non déposé"
    else
        printf '%s\n' "$val" > "$ldir/$SENTINELLE.txt"
        seed "$ldir" "$ldir/$SENTINELLE.txt" "$SENTINELLE" "$val" || die "sentinelle $SENTINELLE=$val $MANCHE_LABEL non déposée"
    fi

    printf '0' > "$ldir/fps_overlay"
    seed "$ldir" "$ldir/fps_overlay" fps_overlay '0' || die "fps_overlay $MANCHE_LABEL non déposé"
    printf '%s\n' "$WALK_SCHED" > "$ldir/vpad.txt"
    seed "$ldir" "$ldir/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad.txt $MANCHE_LABEL non déposé"

    rows=$(grove_rows) || die "liste des processus illisible avant manche $MANCHE_LABEL"
    while IFS=$'\t' read -r pid pkg pstate; do
        [ -n "${pid:-}" ] || continue
        [ "$pkg" = "$PFN" ] || die "Grove d'un autre paquet avant manche $MANCHE_LABEL ($pid, $pkg)"
    done <<< "$rows"
    local APPID
    APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
    launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$ldir/launch.out" -w '%{http_code}') || launch=000
    say "launch $MANCHE_LABEL http=$launch (aumid=$AUMID)"
    [ "$launch" = 200 ] || die "lancement $MANCHE_LABEL refusé"
    LAUNCHED=1
    for i in $(seq 1 30); do
        pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
    done
    [ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement $MANCHE_LABEL"
    say "en cours $MANCHE_LABEL pid=$APP_PID"

    # nav jusqu'au monde, bornée par NAV_SECONDS ET la deadline globale
    nav_deadline=$(( $(date +%s) + NAV_SECONDS ))
    [ "$nav_deadline" -gt $(( DEADLINE - reserve )) ] && nav_deadline=$(( DEADLINE - reserve ))
    while [ "$(date +%s)" -lt "$nav_deadline" ]; do
        [ "$(budget_left)" -lt "$reserve" ] && die "budget global insuffisant pendant nav $MANCHE_LABEL (reste $(budget_left)s < réserve ${reserve}s)"
        step=$(( step + 1 ))
        case $step in
            1) S='cross@1:0.6' ;;
            2) S='cross@1:0.8,cross@3:0.8' ;;
            3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
            4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
            *) S='cross@1:0.8' ;;
        esac
        printf '%s\n#n%d' "$S" "$step" > "$ldir/vpad.txt"
        code=$(put_file "$ldir/vpad.txt" vpad.txt '%5CLocalState'); say "nav $MANCHE_LABEL $step vpad http=$code schedule=$S"
        sleep 12; get_file ps3base.log "$ldir/nav.log"
        seen_id=$(build_id_of "$ldir/nav.log")
        if [ -n "$seen_id" ] && ! check_build_id "$EXPECT_ID" "$seen_id"; then
            die "build-id $MANCHE_LABEL = '$seen_id' != attendu '${EXPECT_ID:-TOUT-SAUF-UNVERSIONED}' — mauvaise DLL déployée"
        fi
        D=$(max_counter "$ldir/nav.log" 'counters: draws [0-9]+')
        F=$(max_counter "$ldir/nav.log" 'rsx: flip [0-9]+')
        say "nav $MANCHE_LABEL $step draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?}"
        if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
            WORLD="yes"; break
        fi
        [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav $MANCHE_LABEL"; break; }
    done
    say "monde atteint $MANCHE_LABEL: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
    [ "$WORLD" = "yes" ] || die "monde non atteint $MANCHE_LABEL (draws<=1M ou flips<=2000, ou nav bornée par le budget)"
    check_build_id "$EXPECT_ID" "$seen_id" || die "build-id attendu jamais journalisé $MANCHE_LABEL (vu: '${seen_id:-rien}')"

    # ★ sentinelle vérifiée AVANT captures : la ligne de boot journalise le
    #   mode réellement pris par le build (grove-start.log = say() coquille ;
    #   repli ps3base.log si la coquille y miroite). Mismatch ou ligne absente
    #   (manche ON sans mode=ON) => manche abandonnée code 4, 0 capture :
    #   une ON silencieusement OFF ne doit jamais produire de « preuve ».
    rm -f "$ldir/grove-start.log" "$ldir/nav-sentinel.log"
    get_file grove-start.log "$ldir/grove-start.log" 60 || true
    if [ -s "$ldir/grove-start.log" ] && grep -aq 'sentinel=\|LocalState smallcull' "$ldir/grove-start.log"; then
        sentinel_src="$ldir/grove-start.log"
    else
        get_file ps3base.log "$ldir/nav-sentinel.log" 60 || true
        sentinel_src="$ldir/nav-sentinel.log"
        say "sentinelle $MANCHE_LABEL : grove-start.log sans ligne levier — repli ps3base.log ($sentinel_src)"
    fi
    check_sentinel_log "$sentinel_src" "$MANCHE_LABEL" \
        || invalid "sentinelle $SENTINELLE ($SENT_MODE) non prise manche $MANCHE_LABEL avant captures (mode/valeur lus != attendus) — manche abandonnée, aucune capture"

    # marche mesurée + captures à intervalles fixes (même vpad, même timing)
    printf '%s\n' "$WALK_SCHED" > "$ldir/vpad.txt"
    seed "$ldir" "$ldir/vpad.txt" vpad.txt "$WALK_SCHED" || die "vpad de marche $MANCHE_LABEL non relu"
    sleep 1
    local nshots=0 k
    for k in $(seq 1 "$COUNT"); do
        local name
        name=$(printf 'img-%04d.png' "$k")
        shoot_to "$ldir/$name" && nshots=$((nshots+1)) \
            || say "WARNING capture $name $MANCHE_LABEL manquante (rang perdu, jamais renuméroté)"
        if [ "$k" -lt "$COUNT" ]; then sleep "$INTERVAL"; fi
    done
    say "captures $MANCHE_LABEL : $nshots/$COUNT"
    printf '%s captures=%s/%s\n' "$MANCHE_LABEL" "$nshots" "$COUNT" >> "$OUT/manche-times.txt"

    # arrêt avant récupération : log final complet, plus aucun Grove.
    pid=$(ours_pid)
    [ -n "$pid" ] && { stop_ours "$pid" || die "arrêt du Grove $MANCHE_LABEL non confirmé"; }
    APP_PID=""
    rows=$(grove_rows) || die "liste des processus illisible après arrêt $MANCHE_LABEL"
    [ -z "$rows" ] || die "Grove encore listé après arrêt $MANCHE_LABEL: $rows"
    say "aucun Grove.exe restant après $MANCHE_LABEL"
    LAUNCHED=0

    get_file ps3base.log "$ldir/ps3base.log" 180
    log_size=$(stat -c %s "$ldir/ps3base.log" 2>/dev/null || echo 0)
    say "ps3base.log $MANCHE_LABEL $log_size octets"
    [ "$log_size" -gt 0 ] || die "ps3base.log absent/vide $MANCHE_LABEL — manche sans preuve"
    local bid; bid=$(build_id_of "$ldir/ps3base.log")
    grep -a 'build:' "$ldir/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
    grep -a 'fps_overlay' "$ldir/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG"
    grep -a 'vpad file:' "$ldir/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG"
    grep -a 'frustumcull:\|smallcull:' "$ldir/ps3base.log" 2>/dev/null | head -20 | tee -a "$LOG" || true
    check_build_id "$EXPECT_ID" "$bid" || die "build-id final $MANCHE_LABEL = '${bid:-rien}' != attendu '${EXPECT_ID:-TOUT-SAUF-UNVERSIONED}'"
    say "build-id $MANCHE_LABEL: $bid ; t_inj(ly-) = $(t_inj_of "$ldir/ps3base.log" || echo '?')"
    printf '%s\n' "$bid" > "$ldir/build-id.txt"
    BUILD_ID_MANCHE="$bid"
    extract_manche "$ldir"

    # frameprof.csv / critpath.bin INTERDITS (DLL prod) sur les deux manches
    local probe present=0
    for probe in frameprof.csv critpath.bin; do
        rm -f "$ldir/$probe"
        get_file "$probe" "$ldir/$probe" 180
        if [ -s "$ldir/$probe" ]; then
            alarm "ALARME $MANCHE_LABEL: $probe présent ($(stat -c %s "$ldir/$probe") o) — DLL prod contaminée (sonde armée ?)"
            present=1
        fi
    done
    [ "$present" = 0 ] || die "manche $MANCHE_LABEL contaminée (sonde interdite active) — invalide, restauration par le trap"

    t_end=$(date +%s)
    printf '%s manche_end=%s elapsed=%ss\n' "$MANCHE_LABEL" "$(date -Iseconds)" "$(( t_end - t_start ))" >> "$OUT/manche-times.txt"
    say "=== fin manche $MANCHE_LABEL en $(( t_end - t_start ))s ==="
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
say "verrou pris (pixel-campaign, levier $LEVIER), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
say "candidate source=$CAND_SRC kind=$CAND_KIND md5=$CAND_MD5 size=${CAND_SIZE:-${cand_size_now:-?}} ; référence=$A_DLL md5=$A_MD5"
say "auth SMB: $SMB_AUTH en direct (-A, aucun fichier temporaire)"
[ -n "$LEVIER_WARN_STR" ] && say "avertissement mécanisme : $LEVIER_WARN_STR"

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
for stale in ledger call_counters chunk150 mirrorphases.csv callperf.csv critpath.bin frameprof.csv sessionframes texmemo_off ringbatch_off pollchunk_off unifone_off putspin_off finishgate_off "$SENTINELLE"; do
    del_file "$stale" >/dev/null 2>&1 || true
done
del_file env.txt >/dev/null 2>&1 || true
say "LocalState nettoyé des sentinelles/sondes précédentes"

# ---- purge + déploiement UNIQUE de la candidate --------------------------------
# Entre manche 1 et manche 2 : AUCUNE purge, AUCUN redéploiement,
# AUCUNE restauration — seule la sentinelle change. Réserve manche 1 :
# nav manche 2 + marche + captures + restauration.
MANCHE_LABEL="$WP1"
printf 'purge_first=%s\ndiffere=%s\n' 1 1 > "$OUT/$WP1/purge-state.txt"
purge_cache "$OUT/$WP1"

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

# ★ entre manche 1 et manche 2 : AUCUNE purge, AUCUN redéploiement,
#   AUCUNE restauration. Seule la sentinelle $SENTINELLE change de valeur.
MANCHE_LABEL="$WP1"
if [ "$SENT_MODE" = env-kv ]; then
    val1="$ENV_KV_OFF"; [ "$WP1" = ON ] && val1="$ENV_KV_ON"
else
    val1=0; [ "$WP1" = ON ] && val1="$VAL_ON"
fi
run_manche "$OUT/$WP1" "$val1" $(( NAV_SECONDS + 62 + cap_int + 340 ))
BID1="${BUILD_ID_MANCHE:-}"
say "manche $WP1 terminée (build-id=$BID1) — manche $WP2 sans purge ni redéploiement"
sleep 2

# ---- manche unique (--only) : rapport preliminaire, PAS de preuve pixel -------
# Une manche, aucune comparaison : on extrait les compteurs de la manche
# (write_only_report), on ecrit manifest.md, on restaure c36ba73b et on sort
# avec le code preliminaire (0 levier vivant / 1 preliminaire mort /
# 4 mode=ON|OFF non verifie ou tested=0 -> manche invalide). Toute la chaine
# de preuve de la manche run_manche (sentinelle avant captures, build-id,
# purge) reste intacte : une --only invalide est une manche invalide, jamais
# un rapport maquille.
if [ -n "$ONLY_MANCHE" ]; then
    only_rc=0
    write_only_report "$OUT/$ONLY_MANCHE" "${ONLY_MANCHE,,}" "$(find "$OUT/$ONLY_MANCHE" -maxdepth 1 -name 'img-*.png' -type f 2>/dev/null | wc -l)" || only_rc=$?
    {
        printf '# PIXEL-CAMPAIGN --only %s (manche unique, aucun verdict pixel)\n\n' "$ONLY_MANCHE"
        printf 'candidate_md5=%s\n' "$CAND_MD5"
        printf 'referencia_md5=%s\n' "$A_MD5"
        printf 'build_id=%s\n' "${BUILD_ID_MANCHE:-?}"
        printf 'levier=%s val_on=%s sentinelle=%s sent_mode=%s\n' "$LEVIER" "$VAL_ON" "$SENTINELLE" "$SENT_MODE"
        printf 'only=%s\n' "$ONLY_MANCHE"
        printf '\n'
        cat "$OUT/$ONLY_MANCHE/only-report.txt" 2>/dev/null || printf 'rapport absent (write_only_report KO)\n'
        printf '\ncode_preliminaire=%s\n' "$only_rc"
    } > "$OUT/manifest.md"
    cat "$OUT/manifest.md" | tee -a "$LOG"
    RESULT="only-${ONLY_MANCHE,,}-preliminaire-$only_rc"
    restore_ref || alarm "restauration c36ba73b impossible apres --only — code 3 impose"
    if [ "$RESTORED" != 1 ]; then
        say "fin de session result=$RESULT restore=FAILED"
        exit 3
    fi
    say "fin de session --only result=$RESULT restore=ok"
    exit "$only_rc"
fi

MANCHE_LABEL="$WP2"
if [ "$SENT_MODE" = env-kv ]; then
    val2="$ENV_KV_ON"; [ "$WP2" = OFF ] && val2="$ENV_KV_OFF"
else
    val2="$VAL_ON"; [ "$WP2" = OFF ] && val2=0
fi
run_manche "$OUT/$WP2" "$val2" $(( NAV_SECONDS + 62 + cap_int + 340 ))
BID2="${BUILD_ID_MANCHE:-}"
say "manche $WP2 terminée (build-id=$BID2)"

# ---- armement + build-id : preuve ou INVALIDE (code 4, jamais un verdict) ---
# Les manches doivent porter le MEME build-id : sans lui, ON et OFF ne
# sont pas la meme DLL et la preuve pixel serait sans objet.
[ -n "$BID1" ] && [ -n "$BID2" ] && [ "$BID1" = "$BID2" ] \
    || invalid "build-id differents entre manches ($WP1: '${BID1:-rien}' $WP2: '${BID2:-rien}') — ON et OFF ne sont pas la meme DLL"

on_dir="$OUT/ON"; off_dir="$OUT/OFF"
[ -d "$on_dir" ] || on_dir="$OUT/on"
[ -d "$off_dir" ] || off_dir="$OUT/off"
on_extract="$on_dir/manche-extract.txt"; off_extract="$off_dir/manche-extract.txt"
armed="$(sed -n 's/^levier_arme_walk=//p' "$on_extract" 2>/dev/null | head -n1)"
case "$armed" in ''|*[!0-9]*) armed=0 ;; esac
[ "$armed" -ge 1 ] \
    || invalid "levier $LEVIER non armé dans la marche ON (levier_arme_walk=${armed:-?}, preuve exigée: $LEVIER_ARM_DESC) — manche sans effet, preuve impossible"

# OFF doit journaliser le levier désactivé (presence : sentinel=absent …
# mode=OFF, aucune ligne compteurs ; value frustumcull legacy idem par les
# compteurs) — une ligne ON en OFF invalide la paire avant toute preuve.
if [ "$SENT_MODE" = presence ]; then
    off_line=$(grep -a 'sentinel=' "$off_dir/grove-start.log" "$off_dir/ps3base.log" 2>/dev/null | tail -n1 || true)
    [ -n "$off_line" ] || invalid "sentinelle presence : ligne 'sentinel=' absente manche OFF — mode non prouve, preuve impossible"
    case "$off_line" in *mode=OFF*) ;; *) invalid "sentinelle presence en OFF non conforme : '$off_line' (attendu sentinel=absent … mode=OFF)" ;; esac
    say "sentinelle OFF prouvée : $off_line"
fi

n_on=$(find "$on_dir" -maxdepth 1 -name 'img-*.png' -type f | wc -l)
n_off=$(find "$off_dir" -maxdepth 1 -name 'img-*.png' -type f | wc -l)
say "captures par manche : ON=$n_on OFF=$n_off (exige >= $MIN_PAIRS chacun)"
[ "$n_on" -ge "$MIN_PAIRS" ] && [ "$n_off" -ge "$MIN_PAIRS" ] \
    || invalid "captures insuffisantes (ON=$n_on OFF=$n_off < $MIN_PAIRS) — preuve impossible, ne pas conclure"

# ---- preuve pixel : egalite stricte ON vs OFF, >=200 paires -------------------
# --pairs apparie par nom (img-XXXX.png) ; --min fige le seuil exige.
# Refus de conclure sous le seuil : le proof rend `preuve insuffisante`
# (exit 2) et le script relaie le verdict sans le maquiller.
say "PREUVE PIXEL : python3 $PIXEL_PROOF_PY --pairs $on_dir $off_dir --min $MIN_PAIRS"
python3 "$PIXEL_PROOF_PY" --pairs "$on_dir" "$off_dir" --min "$MIN_PAIRS" --json > "$OUT/pixel-proof.json" 2>"$OUT/pixel-proof.stderr"
proof_rc=$?
cat "$OUT/pixel-proof.json" 2>/dev/null | tee -a "$LOG"
cat "$OUT/pixel-proof.stderr" 2>/dev/null | tee -a "$LOG" >&2 || true
case "$proof_rc" in
    0) RESULT="preuve OK" ;;
    1) RESULT="divergent" ;;
    2) RESULT="preuve insuffisante" ;;
    *) RESULT="proof-exit-$proof_rc" ;;
esac
say "verdict pixel-campaign ($LEVIER) : $RESULT (proof exit $proof_rc)"

# manifest : ce que la session a prouve, ligne par ligne
{
    printf '# PIXEL-CAMPAIGN %s\n\n' "$LEVIER"
    printf 'candidate_md5=%s\n' "$CAND_MD5"
    printf 'referencia_md5=%s\n' "$A_MD5"
    printf 'build_id_on=%s\nbuild_id_off=%s\n' "$BID1" "$BID2"
    printf 'levier=%s val_on=%s sentinelle=%s sent_mode=%s sent_values=%s env_kv=%s\n' "$LEVIER" "$VAL_ON" "$SENTINELLE" "$SENT_MODE" "$SENT_VALUES" "${ENV_KV_NAME:+$ENV_KV_NAME=$ENV_KV_ON,$ENV_KV_OFF}"
    printf 'marche1=%s manche2=%s\n' "$WP1" "$WP2"
    printf 'vpad=%s\n' "$WALK_SCHED"
    printf 'captures_on=%s captures_off=%s interval=%s count=%s min=%s\n' "$n_on" "$n_off" "$INTERVAL" "$COUNT" "$MIN_PAIRS"
    printf 'levier_arme_walk_on=%s (exige: %s)\n' "$armed" "$LEVIER_ARM_DESC"
    printf 'verdict=%s\nproof_exit=%s\n' "$RESULT" "$proof_rc"
} > "$OUT/manifest.md"
cat "$OUT/manifest.md" | tee -a "$LOG"

# restauration prouvee AVANT le verdict final : un verdict pixel sans
# restauration prouvee ne vaut rien (code 3 masque le 0/1/2).
restore_ref || alarm "restauration c36ba73b impossible apres les manches — code 3 impose"
if [ "$RESTORED" != 1 ]; then
    say "fin de session result=$RESULT restore=FAILED"
    exit 3
fi
say "fin de session result=$RESULT restore=ok"
exit "$proof_rc"
