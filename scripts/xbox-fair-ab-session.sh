#!/usr/bin/env bash
# UNE session console A/B EQUITABLE (fair) sur Xbox, contre la
# référence c36ba73b (protocole docs/perf/FAIR-SESSION-PROTOCOL.md).
# Hérite l'orchestration pré-création (purge, md5 en flux, restauration)
# et ajoute les garde-fous d'équité : même départ (sauvegarde ou
# navigation + vpad.txt figé), même fenêtre de 20 s après le même
# marqueur, alerte si draws/flip divergent >25 % (contrôle affiché,
# jamais motif d'invalidité) ou fenêtre >10 %, invalide si
# DEVICE LOST/crash, si A1 vs A2 diffère >2 % ; contrôle A/A (--aa)
# préalable exigé par --require-aa, dont le bruit fixe le seuil de
# significativité des A/B suivants.
# Deux manches dans la MÊME prise de verrou (protocole
# docs/perf/XBOX-PRECREATE-PROTOCOL.md) : A = c36ba73b (= 76ae9448),
# B = precreate construit DEPUIS 76ae9448 + uniquement le levier
# (perf/precreate b5ec04d4, pas de base76/vtxcache). Ordre ABBA configurable
# (--order ABBA|AB|BA, défaut ABBA = A1 B1 B2 A2 : UNE session de 16 min
# (budget 960 s), jamais découpée en deux sessions) ; chaque manche :
# verrou console.lock (fd 9, flock -n), refus si un Grove étranger tourne,
# PURGE shader_cache/ + pipeplan/words + shader_*.spv avant lancement
# (cache persistant entre manches = A/B malhonnête, purge prouvée par
# relecture), déploiement de la DLL de la manche par lien signe + pipe
# smbclient (curl | smbclient put /dev/stdin) ou fichier local durable —
# jamais de copie dans /tmp — md5 relu par flux tar sur SMB
# (smbclient -Tc - | tar -xOf - | md5sum, aucune copie locale),
# fps_overlay=3 + vpad `ly-@0.20:25` déposés et relus (LocalState),
# lancement Grove (paquet local.privategrove.unif via portail
# https://192.168.100.6:11443), nav cross@ jusqu'au monde
# (draws > 1 000 000 ET flips > 2 000) avec build-id journalisé vérifié
# (A=unversioned, B<precreate>), marche mesurée 20 s (captures t0/t20,
# garde-charge grossière dès ~10 s : avertissement seul, jamais de rejet —
# aucun indicateur à 10 s ne sépare BAS/HAUT, tri post-manche sur le tardif),
# récupération ps3base.log (requis ; frameprof.csv / critpath.bin doivent
# être ABSENTS — DLL prod), arrêt du seul paquet unif, RESTAURATION
# c36ba73b prouvée par md5 relu en flux, « aucun Grove » confirmé.
# La restauration est rejouée après CHAQUE manche et en trap EXIT
# (INT/TERM/HUP) ; non prouvée ⇒ code 3 et alarme.
# En fin de session : refus si les build-id A/B sont identiques, puis
# verdict automatique sur les COMPTEURS (pas seulement fps) :
#   python3 xbox-precreate-verdict.py A1 B1 B2 A2 (inline ci-dessous si absent)
# Le verdict PAR IMAGE (§ verdict ci-dessous, docs/perf/VERDICT-PAR-IMAGE.md)
# est rendu par xbox_ab_crosscheck.py : gain prouvé = Δfps apparié >= 5 %
# (IC95 exclut 0) ET taux >=50 ms -30 % relatif (ou 0 des deux côtés) ;
# draws/flip n'est plus une porte d'invalidité (contrôle, alerte 25 %),
# et 0 paire appariée n'invalide plus. FAIR_MATCH_DRAWS=0 désactive
# seulement l'appariement annexe du crosscheck.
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
#   xbox-fair-ab-session.sh [--dry-run] [--order ABBA|ABA|AB|BA] [--match-draws PCT] [--require-aa] [--presentmode] [B-source] [tag]
#   --presentmode/--presentmode=1 (désactivé par défaut, gta-unif uniquement) :
#       déploie la coquille candidate présentmode (Grove-presentmode-0012.exe,
#       md5 fa0ce0c4…) après le préflight Grove.exe officiel et la restaure
#       en fin de session/trap ; tout autre partage/paquet refusé (jamais
#       lego-unif ni local.privategrove.shell). Voir GROVE-EXE-PREFLIGHT.md.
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
#   FAIR_MAX_DPF=25 FAIR_MAX_AA=2 (seuils %, protocole ; FAIR_MAX_DPF =
#                seuil d'ALERTE draws/flip, jamais invalide)
#   FAIR_MIN_WIN_IMAGES=300 : nombre minimal d'images (Δflip) exigé par
#                manche DANS la fenêtre demandée [t_inj+5,20 ; t_inj+25,20]
#                (équité sur la fenêtre demandée, pas sur le span observé :
#                un écart de span n'invalide plus — WINDOW-EQUITY-FIX.md)
#   FAIR_MATCH_DRAWS=0|PCT (appariement annexe crosscheck draws/flip,
#                défaut 10 ; 0 = désactivé ; --match-draws prime)
#   FAIR_ALLOW_SAME_ID=1 (désactivé par défaut) : MODE A/A même build-id
#                autorisé — variance de boot ; lève uniquement les trois
#                refus build-id identiques (pré-vol md5, manche B, verdict
#                exit 4). Voir docs/perf/AA-SAME-ID.md.
#   AA_NOISE_FILE= (défaut : $OUT/aa-noise.json) REQUIRE_AA=0|1 (--require-aa)
#   B_DLL B_MD5= B_SIZE= (vide = non exigé en local, OBLIGATOIRE si lien)
#   MD5-AUTHORITY (docs/perf/MD5-AUTHORITY.md) : pour smb:, le md5 RELU EN
#                FLUX sur la DLL NAS est la seule autorité (B_MD5/A_MD5 doivent
#                l'égaler, sinon refus exit 2 avant tout contact console) ;
#                le JSON compagnon est indicatif, jamais lu par ce script.
#   A_SRC=local:<chemin>|smb:<chemin NAS> A_MD5= A_SIZE= (override bras A ;
#                mêmes contrôles que B : md5 scellé exigé, relu en flux
#                avant déploiement, build-id vérifié ; A_SIZE requis si smb:)
#   A_DLL= (alias local: du bras A ; sans A_SRC, A_DLL seul = override local)
#   SANS override : A = référence c36ba73b (artefact local
#                dll-gta-ref-c36ba73b.dll, md5 c36ba73bee…/69076418 figés)
#   RESTAURATION : TOUJOURS c36ba73b locale (REF_DLL/REF_MD5/REF_SIZE figés),
#                quel que soit le bras A — docs/perf/A-ARM-OVERRIDE.md)
#   --probe frames-hist : les deux bras doivent porter la sonde (A en
#                override c36ba73b+sonde). Un build local est accepté si
#                au moins un mécanisme est présent dans la DLL : sentinelle
#                « sessionframes » OU variable « GOWA_FRAMES_HIST »/« env.txt ».
#                Les deux dépôts sont faits dans tous les cas et la preuve
#                « sessionframes armed » reste exigée par manche ; sinon
#                p99 A-vs-B n'existe pas et l'histogramme serait
#                log-averaged — refus par manche (PROBE-IN-SESSION.md).
#   EXPECT_A_ID=unversioned (défaut = bras A ; requis si override, ex.
#       frames-hist-2155)  EXPECT_B_ID= (vide = tout sauf bras A ;
#       à fixer dès le build scellé, ex. precreate-XXXX, sinon refus si = A)
#   ORDER=ABBA|ABA|AB|BA  NAV_SECONDS=120 (plafond nav par manche ; +NAV_STEP_SLEEP=12)
#                BUDGET= (défaut : selon ORDER ; ABBA = 960 s = 16 min,
#                une seule session, réserve ~240 s/manche restante)
#   WALK_SCHED_FIXE=1 : caméra fixe, AUCUNE entrée de marche (complément
#                du trajet ly- pour isoler la charge ; même départ/nav)
#   CHARGE_BAND=999|1000|1150|BAS|HAUT (défaut 999 = BAS, xbox-regime-check.py) :
#                régime draws/image TARDIF (2ᵉ moitié de la fenêtre,
#                ≥10 s sur 20 s — CHARGE-WINDOW-FIX.md) visé, relu après
#                manche : dans le domaine [850,1200] (métrique mi-fenêtre ;
#                historique ≥20 s : [950,1200]) la manche est ajustée @1000
#                (avertissement si extrême vs ce régime, n tardif ≥100 ;
#                fenêtre entière ≥300 au verdict) ; hors domaine ⇒ ajustement
#                impossible ⇒ verdict invalide, jamais abort en manche.
#   CHARGE_DPF=1050 (défaut) : centre draws/flip aligné de la GARDE GROSSIÈRE
#                à ~10 s ±CHARGE_BAND_PCT % (défaut 25 = [788,1313]) ; hors
#                bande ⇒ avertissement seul + charge-early-warn.txt, manche
#                poursuivie (aucun indicateur à 10 s ne sépare BAS/HAUT,
#                ρ=0,22 — CHARGE-CALIBRATION.md ; tri post-manche). Voir
#                docs/perf/CHARGE-POLICY.md (historique : CHARGE-GUARD*.md).
#   WITNESS=0|1 (--aa) : témoin A/A, B figé smb:_candidates/gta/witness-1950.dll
#                md5 078a9bb5926204a7d0c6e8a62d18beab (63 578 112 o), ordre BA/ABA
#   WALK_SCHED='ly-@0.20:25'  OUT=/root/Dev/ps3/xbox-proof/fair-session[-tag]
#   METRICS_PY (défaut : /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py)
#   CROSSCHECK_PY (défaut : xbox-proof/scripts/xbox_ab_crosscheck.py, à côté
#                de ce script sinon ; absent ⇒ crosscheck sauté avec alarme)
#   BASE=https://192.168.100.6:11443  PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
#   AUMID=local.privategrove.unif_6w2t429x7kbpe!App
#   SMB_AUTH (défaut : /root/.config/xbox-smb-rw.auth en direct à smbclient -A)
# Sorties : $OUT/{session.log,prev-md5.txt,verdict.json,verdict.md,aa-noise.json,
#               A1|B1|B2|A2/{ps3base.log,t0.png,t20.png,share-md5.txt,nav.log,precreate-extract.txt,fair-extract.txt}}
# Codes retour : 0 session ok + verdict adopte/neutre/rejete ;
#   1 abort en cours (restauration tentée par le trap) ;
#   2 pré-contrôle refusé (rien touché, aucun contact si --dry-run) ;
#   3 restauration c36ba73b NON prouvée (alarme) ;
#   4 verdict invalide/indeterminé (build-id identiques inclus, sauf
#                FAIR_ALLOW_SAME_ID=1 — MODE A/A même build-id autorisé).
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
# --- auto-exec immutable (incident 12/12 22:36 ; docs/perf/SCRIPT-IMMUTABILITY.md) ---
_IMMUT_SRC="$(dirname "$0")/xbox-immutable.sh"
[ -r "$_IMMUT_SRC" ] || _IMMUT_SRC="/root/Dev/ps3/xbox-proof/scripts/xbox-immutable.sh"
[ -r "$_IMMUT_SRC" ] && . "$_IMMUT_SRC" && xbox_immutable_bootstrap "$0" "$@"
unset _IMMUT_SRC

# ---- arguments / options ------------------------------------------------------
DRY_RUN=0
PROBE="${PROBE:-}"
REQUIRE_AA="${REQUIRE_AA:-0}"
WITNESS="${WITNESS:-0}"
FAIR_ALLOW_SAME_ID="${FAIR_ALLOW_SAME_ID:-0}"
FAIR_MATCH_DRAWS="${FAIR_MATCH_DRAWS:-10}"
B_SRC=""
TAG=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --presentmode) GROVE_PRESENTMODE=1 ;;
        --presentmode=*) GROVE_PRESENTMODE="${1#--presentmode=}" ;;
        --probe)   PROBE="${2:?--probe attend frames-hist}"; shift ;;
        --probe=*) PROBE="${1#--probe=}" ;;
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
# --- garde de tour console (alternance lego/gta/forge, docs/perf/CONSOLE-TURN-GUARD.md) ---
_TURN_GUARD=""
for _cand in "${XBOX_IMMUT_ORIGIN_DIR:-$(dirname "$0")}/xbox-turn-guard.sh" "/root/Dev/ps3/xbox-proof/scripts/xbox-turn-guard.sh"; do
    if [ -r "$_cand" ]; then _TURN_GUARD="$_cand"; break; fi
done
if [ -n "$_TURN_GUARD" ]; then
    _TG_ORIG="$_TURN_GUARD"
    _TURN_GUARD=$(xbox_immutable_copy_sourced "$_TG_ORIG")
    # la substitution $(...) tourne en sous-shell : les exports de la fonction
    # n'y survivent pas ; on repose la surveillance ici, dans le shell courant
    XBOX_IMMUT_GUARD_SRC="$_TG_ORIG"
    XBOX_IMMUT_GUARD_MD5=$(md5sum -- "$_TG_ORIG" 2>/dev/null | cut -d' ' -f1 || true)
    unset _TG_ORIG
fi
# XBOX_IMMUT_GUARD_SRC posé par xbox_immutable_copy_sourced (chemin d'origine pour la surveillance)
[ -n "$_TURN_GUARD" ] || { echo "REFUS tour: garde xbox-turn-guard.sh introuvable" >&2; exit 2; }
# shellcheck source=/dev/null
. "$_TURN_GUARD"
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
OUT="${OUT:-/root/Dev/ps3/xbox-proof/fair-session${TAG:+-$TAG}}"
AGENT="gta-fair-ab${TAG:+:$TAG}"
# ---- équité (protocole docs/perf/FAIR-SESSION-PROTOCOL.md) --------------------
FAIR_MAX_DPF="${FAIR_MAX_DPF:-25}"   # ALERTE draws/flip entre bras (%) : contrôle affiché, jamais invalide
# (historique : FAIR_MAX_WIN écart de span observé — retiré, cf. WINDOW-EQUITY-FIX.md ;
#  FAIR_MAX_WIN encore lu si posé, ignoré pour le rejet, journalisé en alerte)
FAIR_MIN_WIN_IMAGES="${FAIR_MIN_WIN_IMAGES:-300}"  # images min. par manche dans la fenêtre demandée
case "$FAIR_MIN_WIN_IMAGES" in ''|*[!0-9]*)
    echo "FAIR_MIN_WIN_IMAGES invalide: '$FAIR_MIN_WIN_IMAGES' (entier > 0 attendu, défaut 300)" >&2; exit 2 ;;
esac
[ "$FAIR_MIN_WIN_IMAGES" -gt 0 ] || { echo "FAIR_MIN_WIN_IMAGES invalide: '$FAIR_MIN_WIN_IMAGES' (> 0 attendu)" >&2; exit 2; }
FAIR_MAX_AA="${FAIR_MAX_AA:-2}"      # écart A1 vs A2 max (%) après --require-aa
FAIR_VPAD_FILE="${FAIR_VPAD_FILE:-}" # vpad.txt figé local ; vide = WALK_SCHED
FAIR_SAVE_DIR="${FAIR_SAVE_DIR:-}"   # sauvegarde restaurée avant chaque manche
AA_NOISE_FILE="${AA_NOISE_FILE:-$OUT/aa-noise.json}"
WALK_SCHED="${WALK_SCHED:-ly-@0.20:25}"   # trajet par défaut 25 s (fenêtre [t_inj+5,20 ; t_inj+25,20] = 20 s, DETERMINISTIC-WINDOW 5a661b8e)
# ---- garde-charge grossière en début de manche (docs/perf/CHARGE-POLICY.md) --
# À ~10 s (fetch du log partiel), draws/flip ALIGNÉ (compteurs
# `counters: draws` × `rsx: flip` du log partiel — déjà relus par la nav)
# est comparé à la bande grossière : centre CHARGE_DPF (défaut 1050,
# CHARGE-CALIBRATION.md baf51a23) ± CHARGE_BAND_PCT % (défaut 25 :
# [788, 1313], 0/25 faux rejets sur archivées, court normal max 1167).
# Hors bande ⇒ avertissement seul + charge-early-warn.txt, manche
# poursuivie : aucun indicateur à ~10 s ne sépare BAS/HAUT (ρ=0,22,
# bandes recouvrantes) — la garde ne sert qu'à signaler gel/casse.
# CHARGE_GUARD=0 désactive (jamais en session opérateur sans motif
# journalisé). CHARGE_BAND (999/1000/1150/1154, BAS/HAUT) = régime
# draws/image tardif visé, relu APRÈS manche par charge_post_check :
# tardif = 2ᵉ moitié de la fenêtre demandée (≥10 s sur 20 s, ≥20 s en
# fenêtre longue — même définition que xbox-regime-check.py) ; domaine
# d'ajustement [850, 1200] pour cette métrique mi-fenêtre (historique
# ≥20 s : LOAD-CURVE [950, 1200]) ⇒ manche ajustée @1000 (avertissement
# si extrême vs CHARGE_BAND, n tardif ≥100 ; fenêtre entière ≥300 au
# verdict équité) ; hors domaine ⇒ ajustement impossible ⇒ verdict
# invalide, jamais d'abort à mi-manche.
CHARGE_DPF="${CHARGE_DPF:-1050}"
case "$CHARGE_DPF" in ''|*[!0-9.]*)
    echo "CHARGE_DPF invalide: '$CHARGE_DPF' (nombre attendu, défaut 1050)" >&2; exit 2 ;;
esac
case "$CHARGE_DPF" in 0|0.0) echo "CHARGE_DPF invalide: '$CHARGE_DPF' (> 0 attendu)" >&2; exit 2 ;; esac
CHARGE_BAND="${CHARGE_BAND:-999}"
CHARGE_BAND_PCT="${CHARGE_BAND_PCT:-25}"
CHARGE_GUARD="${CHARGE_GUARD:-1}"
case "$CHARGE_BAND" in BAS) CHARGE_BAND=999 ;; HAUT) CHARGE_BAND=1154 ;; esac
case "$CHARGE_BAND" in ''|*[!0-9.]*)
    echo "CHARGE_BAND invalide: '$CHARGE_BAND' (999/1000/1150/1154 ou BAS/HAUT attendu)" >&2; exit 2 ;;
esac
case "$CHARGE_BAND_PCT" in ''|*[!0-9.]*)
    echo "CHARGE_BAND_PCT invalide: '$CHARGE_BAND_PCT' (PCT > 0 attendu)" >&2; exit 2 ;;
esac
case "$CHARGE_GUARD" in 0|1) ;; *) echo "CHARGE_GUARD invalide: '$CHARGE_GUARD' (0 ou 1 attendu)" >&2; exit 2 ;; esac
WALK_SCHED_FIXE="${WALK_SCHED_FIXE:-0}"    # 1 = caméra fixe, aucune entrée de marche (complément)
NAV_SECONDS="${NAV_SECONDS:-120}"          # plafond nav/manche (mesuré 91–104 s)
NAV_STEP_SLEEP="${NAV_STEP_SLEEP:-12}"       # pause par étape nav (test : 0)
# Mode fixe (WALK_SCHED_FIXE=1) : caméra fixe, AUCUNE entrée de marche :
# le vpad.txt déposé en manche de mesure est VIDE (aucune entrée du
# tout), complément du trajet ly-@0.20:25 pour isoler la charge. Sans
# ligne « vpad file: ly- », les extracteurs ancrent la fenêtre de 20 s
# sur le fichier $rdir/fixe-anchor.txt (horodatage du dépôt, +5,20 s).
case "$WALK_SCHED_FIXE" in
    0|1) ;;
    *) echo "WALK_SCHED_FIXE invalide: '$WALK_SCHED_FIXE' (0 ou 1 attendu)" >&2; exit 2 ;;
esac
if [ "$WALK_SCHED_FIXE" = 1 ]; then WALK_SCHED_FIXED_ACTIVE=1; else WALK_SCHED_FIXED_ACTIVE=0; fi
ORDER="${ORDER:-ABBA}"
case "$ORDER" in ABBA|ABA|AB|BA) ;; *) echo "ORDER invalide: $ORDER (ABBA, ABA, AB ou BA)" >&2; exit 2 ;; esac
# mode sonde « frames-hist » (--probe frames-hist ou PROBE=frames-hist) :
# distribution PAR IMAGE depuis LocalState\session (frametimeline.csv,
# frames.bin, frametimeline-summary.txt) armée par les DEUX dépôts
# (env.txt + sentinelle LocalState\sessionframes, même mécanisme que
# fps_overlay : fichiers déposés et relus par seed() AVANT lancement).
# Certains builds (frames-hist-2155) n'arment que par la sentinelle :
# env.txt reste déposé mais journalisé ignoré — jamais invoqué comme
# preuve, « sessionframes armed » reste exigée. Sans --probe : AUCUN
# changement (aucune sentinelle, aucun env.txt, extraction log-averaged
# historique).
case "${PROBE:-}" in
    ''|frames-hist) ;;
    *) echo "PROBE invalide: '$PROBE' ('' ou frames-hist attendu)" >&2; exit 2 ;;
esac
FRAMES_HIST_PROBE=0; [ "${PROBE:-}" = frames-hist ] && FRAMES_HIST_PROBE=1
# --match-draws / FAIR_MATCH_DRAWS : PCT numérique >= 0 (0 = crosscheck fps
# désactivé ; voir la résolution crosscheck plus bas et le verdict de fin).
case "${FAIR_MATCH_DRAWS}" in
    ''|*[!0-9.]*) echo "FAIR_MATCH_DRAWS invalide: '$FAIR_MATCH_DRAWS' (PCT >= 0 attendu, 0 = désactivé)" >&2; exit 2 ;;
esac
case "$ORDER" in
    ABBA) BUDGET="${BUDGET:-960}" ;;   # 16 min : 4 manches, UNE session (manche ~190 s)
    ABA)  BUDGET="${BUDGET:-720}" ;;   # 3 manches, même prise de verrou
    *)    BUDGET="${BUDGET:-480}" ;;   # 2 manches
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
# FAIR_ALLOW_SAME_ID=1 (désactivé par défaut) : variance de boot — même DLL
# des deux bras, sans passer par witness-1950. Lève UNIQUEMENT les trois
# refus build-id identiques : (1) pré-vol md5 A==B, (2) manche B (EXPECT_B_ID
# vide accepté si = bras A ; EXPECT_B_ID explicite reste exigé), (3) verdict
# exit 4. Hors ces trois gardes, tout est inchangé (md5 relus, restauration
# c36ba73b, garde de tour, append-only). Journal explicite « MODE A/A (même
# build-id autorisé) — variance de boot » en tête et dans le verdict. En
# plus du verdict normal, le verdict produit A1 vs A2, B1 vs B2 et A poolé vs
# B poolé sur gap moyen et % ≥3 vb/% ≥4 vb, et signale INVALIDE si
# |A1-A2| > 5 pts sur ≥3 vb (voir docs/perf/AA-SAME-ID.md).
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

# Référence de restauration : TOUJOURS c36ba73b locale (invariant de sûreté,
# docs/perf/XBOX-PRECREATE-PROTOCOL.md §9) — indépendante du bras A utilisé.
# Le bras A est c36ba73b sauf override explicite (A_SRC/A_MD5/A_SIZE/
# EXPECT_A_ID/A_DLL), pour qu'une sonde d'histogramme (frames-hist-2155 :
# c36ba73b + sonde) puisse servir de A quand B la porte aussi — seul cas
# où les deux bras ont l'histogramme et où `p99 A vs B` existe. Sans
# override : comportement strictement identique (A = référence c36ba73b).
REF_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll
REF_MD5=c36ba73beeb2ce327c031a3249c4a6ff
REF_SIZE=69076418
REF_ID=unversioned
A_OVERRIDE=0
{ [ -n "${A_SRC:-}" ] || [ -n "${A_DLL:-}" ] || [ -n "${A_MD5:-}" ] \
  || [ -n "${A_SIZE:-}" ] || [ -n "${EXPECT_A_ID:-}" ]; } && A_OVERRIDE=1
if [ "$A_OVERRIDE" = 1 ]; then
    # override du bras A : mêmes exigences que B (md5 scellé explicite,
    # build-id vérifié en manche) — pas de défaut silencieux.
    [ -n "${A_SRC:-}" ] || { echo "REFUS: override bras A sans A_SRC (local:<chemin> ou smb:<chemin NAS>) — sans override, A=c36ba73b" >&2; exit 2; }
    case "$A_SRC" in local:*|smb:*) ;; *) echo "REFUS: A_SRC invalide: '$A_SRC' (local:<chemin> ou smb:<chemin NAS> attendu)" >&2; exit 2 ;; esac
    [ -n "${A_MD5:-}" ] || { echo "REFUS: override bras A sans A_MD5 (md5 scellé explicite requis, comme B)" >&2; exit 2; }
    case "$A_MD5" in *[!0-9a-f]*|'') echo "REFUS: A_MD5 malformé: $A_MD5" >&2; exit 2 ;; esac
    [ "${#A_MD5}" -eq 32 ] || { echo "REFUS: A_MD5 doit faire 32 hex: $A_MD5" >&2; exit 2; }
    [ -n "${EXPECT_A_ID:-}" ] || { echo "REFUS: override bras A sans EXPECT_A_ID (build-id à vérifier en manche)" >&2; exit 2; }
    case "$A_SRC" in
        local:*)
            A_DLL="${A_SRC#local:}"
            [ -n "$A_DLL" ] || { echo "REFUS: A_SRC local vide: $A_SRC" >&2; exit 2; } ;;
        smb:*)
            A_DLL="${A_SRC#smb:}"
            [ -n "$A_DLL" ] || { echo "REFUS: A_SRC smb vide: $A_SRC" >&2; exit 2; } ;;
    esac
    A_SIZE="${A_SIZE:-}"
    A_KIND="${A_SRC%%:*}"
else
    A_SRC="local:$REF_DLL"
    A_DLL="$REF_DLL"
    A_MD5="$REF_MD5"
    A_SIZE="$REF_SIZE"
    EXPECT_A_ID="${EXPECT_A_ID:-$REF_ID}"
    A_KIND=local
fi
# A ne peut jamais être la référence déguisée par un override incohérent :
# si A_MD5 == REF_MD5 alors EXPECT_A_ID doit valoir REF_ID (sinon le bras A
# est c36ba73b et la sonde, ou inversement — build-id faux, session refusée).
if [ "$A_OVERRIDE" = 1 ] && [ "$A_MD5" = "$REF_MD5" ] && [ "$EXPECT_A_ID" != "$REF_ID" ]; then
    echo "REFUS: A_MD5=référence ($REF_MD5) mais EXPECT_A_ID='$EXPECT_A_ID' != '$REF_ID' — bras A incohérent" >&2; exit 2
fi
EXPECT_A_ID="${EXPECT_A_ID:-$REF_ID}"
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
# Référence de restauration : TOUJOURS c36ba73b locale, md5 figé — validée
# quoi qu'il arrive (même avec override A) : c'est l'invariant de sûreté.
[ -r "$REF_DLL" ] || preflight_fail "référence de restauration c36ba73b absente/illisible: $REF_DLL"
ref_md5=$(md5sum "$REF_DLL" | cut -d' ' -f1)
[ "$ref_md5" = "$REF_MD5" ] || preflight_fail "référence de restauration $REF_DLL md5=$ref_md5 != $REF_MD5 (figé)"
ref_size_now=$(stat -c %s "$REF_DLL")
[ "$ref_size_now" = "$REF_SIZE" ] || preflight_fail "référence de restauration $REF_DLL taille=$ref_size_now != $REF_SIZE (figé)"
# Bras A (défaut = référence) : mêmes contrôles que B pour un override.
if [ "$A_KIND" = local ]; then
    [ -r "$A_DLL" ] || preflight_fail "bras A local illisible: $A_DLL ($A_SRC)"
    a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
    [ "$a_md5" = "$A_MD5" ] || preflight_fail "bras A $A_DLL md5=$a_md5 != attendu $A_MD5 (A_MD5)"
    a_size_now=$(stat -c %s "$A_DLL")
    [ "$a_size_now" = "$A_SIZE" ] || preflight_fail "bras A $A_DLL taille=$a_size_now != attendue $A_SIZE (A_SIZE)"
else
    # A smb: md5/taille scellés exigés (A_MD5 ci-dessus, A_SIZE si fourni) ;
    # la relecture en flux avant déploiement (run_round) tranche en session.
    [ -n "$A_SIZE" ] || preflight_fail "bras A smb: sans A_SIZE (taille scellée requise pour le contrôle en flux, comme B)"
    case "$A_SIZE" in ''|*[!0-9]*) preflight_fail "A_SIZE malformé: $A_SIZE" ;; esac
fi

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
{ [ "$B_MD5" != "$A_MD5" ] || [ "$WITNESS" = 1 ] || [ "$FAIR_ALLOW_SAME_ID" = 1 ]; } || preflight_fail "B et A ont le même md5 ($B_MD5) — build-id forcément identiques, A/B invalide d'avance"
[ "$A_OVERRIDE" = 0 ] || [ "$WITNESS" != 1 ] || preflight_fail "bras A en mode témoin A/A : A_OVERRIDE interdit (--aa fige A=c36ba73b)"
[ "$WITNESS" = 1 ] || case "$B_SRC" in */ps3base_uwp-precreate-*.dll) ;; *) echo "AVERTISSEMENT: source B hors motif ps3base_uwp-precreate-*.dll ($B_SRC) — vérifier qu'il s'agit bien de 76ae9448 + levier seul, pas d'un autre levier" >&2 ;; esac

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"

# ---- mode sonde frames-hist : pré-contrôle binaire de la DLL DÉPLOYÉE ----------
# Repris tel quel du script live (live_has_string) : strings ASCII + UTF-16LE
# sur le fichier local, jamais sur le partage. Un build local est ACCEPTÉ
# si au moins UN mécanisme d'armement est présent :
#   (a) sentinelle « sessionframes » (chaîne lue par uwp_entry, ex.
#       frames-hist-2155 : seul mécanisme réel de ce build), OU
#   (b) variable « GOWA_FRAMES_HIST » ou lecteur « env.txt ».
# Refus seulement si AUCUN des deux n'est présent (armement impossible,
# pas seulement silencieux) — exit 2 AVANT tout contact. Les deux dépôts
# (env.txt + sentinelle) sont faits dans tous les cas et « sessionframes
# armed » reste exigée par manche (voir PROBE-IN-SESSION.md). Un build
# sans b) est journalisé « probe: armement par sentinelle seule » (au
# pré-contrôle et au dépôt), jamais présenté comme variable active.
# Sources lien/smb : non vérifiables localement — la preuve exigée est alors
# « sessionframes armed » dans LocalState\session\ps3base.log (LOG_INFO de
# session::begin(), après logging::mirror_to ; le say() de uwp_entry va
# dans gowa.log, jamais dans le ps3base.log racine relue en nav) — vérifiée
# en fin de manche (voir run_round).
probe_has_string() { # $1=fichier local $2=chaîne -> 0 si présente (ASCII ou UTF-16LE)
    local f="$1" needle="$2" tmp hits=0
    tmp=$(mktemp "${TMPDIR:-/tmp}/xbox-probe-strings.XXXXXX") || return 1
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
PROBE_WARN_STR=""
PROBE_ARMED_INFO=""
probe_dll_fail=""
if [ "$FRAMES_HIST_PROBE" = 1 ]; then
    command -v strings >/dev/null || preflight_fail "strings absent du PATH (contrôle binaire sonde frames-hist)"
    _probe_dlls=("$B_SRC")
    [ "$A_OVERRIDE" = 1 ] && _probe_dlls+=("$A_DLL")
    for _dbl in "${_probe_dlls[@]}"; do
        case "$_dbl" in
            http://*|https://*|smb:*|'') continue ;;
            *)
                [ -r "$_dbl" ] || continue
                _has_sent=0; _has_var=0
                probe_has_string "$_dbl" "sessionframes" && _has_sent=1
                { probe_has_string "$_dbl" "GOWA_FRAMES_HIST" || probe_has_string "$_dbl" "env.txt"; } && _has_var=1
                if [ "$_has_sent" = 0 ] && [ "$_has_var" = 0 ]; then
                    probe_dll_fail="${probe_dll_fail:+$probe_dll_fail }$_dbl(ni sessionframes ni GOWA_FRAMES_HIST/env.txt)"
                elif [ "$_has_sent" = 1 ] && [ "$_has_var" = 0 ]; then
                    PROBE_ARMED_INFO="${PROBE_ARMED_INFO:+$PROBE_ARMED_INFO ; }$_dbl : probe: armement par sentinelle seule (env.txt ignoré par ce build, GOWA_FRAMES_HIST inactive)"
                fi
                ;;
        esac
    done
    [ -z "$probe_dll_fail" ] || preflight_fail "DLL sans mécanisme sonde frames-hist: $probe_dll_fail — ni sentinelle sessionframes ni GOWA_FRAMES_HIST/env.txt (armement impossible), session refusée"
    # --probe exige la sonde des DEUX côtés (p99 A vs B) : sans override le
    # bras A est c36ba73b (sans sonde par construction) ⇒ refuser ICI
    # (exit 2) plutôt qu'à la fin de la manche A (die après nav). Passer A
    # en override (A_SRC=local|smb: + A_MD5 + EXPECT_A_ID).
    [ "$A_OVERRIDE" = 1 ] || preflight_fail "--probe frames-hist sans override du bras A : A=c36ba73b (sans sonde) — passer A en override (A_SRC=local|smb: + A_MD5 + EXPECT_A_ID)"
    case "$B_SRC" in
        http://*|https://*|smb:*)
            PROBE_WARN_STR="source B $B_KIND : mécanismes sonde non vérifiables localement — preuve exigée : 'sessionframes armed' dans LocalState\\session\\ps3base.log (voir run_round)" ;;
    esac
    [ -n "$PROBE_ARMED_INFO" ] && PROBE_WARN_STR="${PROBE_WARN_STR:+$PROBE_WARN_STR ; }$PROBE_ARMED_INFO"
    [ "$WITNESS" != 1 ] || preflight_fail "mode témoin A/A (--aa) incompatible avec --probe frames-hist (la référence c36ba73b n'a pas la sonde)"
    if [ "$A_OVERRIDE" = 1 ]; then
        case "$A_SRC" in
            smb:*)
                [ -n "$PROBE_WARN_STR" ] && PROBE_WARN_STR="$PROBE_WARN_STR ; bras A smb ($A_SRC) : idem — preuve 'sessionframes armed' par manche A" \
                                          || PROBE_WARN_STR="bras A smb ($A_SRC) : mécanismes sonde non vérifiables localement — preuve exigée : 'sessionframes armed' dans LocalState\\session\\ps3base.log (voir run_round)" ;;
        esac
    fi
fi

METRICS_PY="${METRICS_PY:-}"
if [ -z "$METRICS_PY" ]; then
    for cand in /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py \
                "${XBOX_IMMUT_ORIGIN_DIR:-$(dirname "$0")}/xbox-metrics.py"; do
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
                    "${XBOX_IMMUT_ORIGIN_DIR:-$(dirname "$0")}/xbox_ab_crosscheck.py" \
                    "${XBOX_IMMUT_ORIGIN_DIR:-$(dirname "$0")}/../tools/xbox_ab_crosscheck.py"; do
            if [ -r "$cand" ]; then CROSSCHECK_PY="$cand"; break; fi
        done
    fi ;;
esac

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r "${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}" ] || preflight_fail "auth SMB absente: ni $SMB_AUTH ni /root/.config/xbox-smb-rw.auth"
fi

# ---- MD5-AUTHORITY : relecture en flux NAS des bras smb: (AVANT déploiement) ----
# Règle (docs/perf/MD5-AUTHORITY.md) : le md5 relu en flux sur la DLL NAS
# (_candidates/gta/<id>.dll, jamais le JSON compagnon) est la seule
# autorité. Pour chaque bras smb: (A override et/ou B), on relit la DLL en
# flux smbclient get /dev/stdout | md5sum (aucune copie locale, aucun
# serveur HTTP) et on exige B_MD5 == md5 relu (A_MD5 idem), taille == relu
# si B_SIZE/A_SIZE fourni ; sinon refus exit 2 AVANT tout contact console
# (le déploiement + la relecture sur le partage, run_round, restent la
# seconde preuve). En --dry-run : aucun contact, contrôle sauté (les
# tests factices smb: gardent leur comportement historique).
if [ "$DRY_RUN" != 1 ]; then
    _md5_auth_rel="" _md5_auth_want="" _md5_auth_wsz="" _md5_auth_tag=""
    _md5_auth_stream() { # $1=chemin relatif NAS -> md5 relu en flux (stdout)
        local _auth="${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}"
        timeout 300 smbclient -A "$_auth" //192.168.100.100/xbox-dev -D _candidates/gta -c "get $1 /dev/stdout" 2>/dev/null | md5sum | cut -d' ' -f1
    }
    _md5_auth_check() { # $1=tag $2=rel $3=md5 attendu $4=taille attendue (vide=non exigée)
        local _got
        _got=$(_md5_auth_stream "$2")
        case "${_got:-}" in *[!0-9a-f]*|'') preflight_fail "$1: md5 NAS illisible en flux pour $2 (relecture MD5-AUTHORITY impossible, refus)" ;; esac
        [ "${#_got}" -eq 32 ] || preflight_fail "$1: md5 NAS illisible en flux pour $2 ('$_got'), refus"
        [ "$_got" = "$3" ] || preflight_fail "$1: $3 attendu (scellé) != md5 relu en flux NAS $_got pour $2 — JSON indicatif, DLL relue seule autorité (MD5-AUTHORITY), refus"
        [ -z "$4" ] || {
            local _sz
            _sz=$(timeout 60 smbclient -A "${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}" //192.168.100.100/xbox-dev -D _candidates/gta -c "ls $2" 2>/dev/null | awk -v f="$2" '$1==f { for (i=1;i<=NF;i++) if ($i ~ /^[0-9]+$/) { print $i; exit } }')
            case "${_sz:-}" in ''|*[!0-9]*) preflight_fail "$1: taille NAS illisible pour $2 (taille scellée $4), refus" ;; esac
            [ "$_sz" = "$4" ] || preflight_fail "$1: taille NAS $_sz != scellée $4 pour $2, refus"
        }
        echo "MD5-AUTHORITY $1: md5 relu en flux NAS = $_got == scellé (pour $2)"
    }
    case "$B_SRC" in
        smb:*) _md5_auth_rel="${B_SRC#smb:}"; _md5_auth_check "B (B_MD5)" "$_md5_auth_rel" "$B_MD5" "${B_SIZE:-}" ;;
    esac
    if [ "$A_OVERRIDE" = 1 ] && [ "$A_KIND" = smb ]; then
        _md5_auth_rel="${A_SRC#smb:}"; _md5_auth_check "A (A_MD5)" "$_md5_auth_rel" "$A_MD5" "${A_SIZE:-}"
    fi
    unset _md5_auth_rel _md5_auth_want _md5_auth_wsz _md5_auth_tag
    unset -f _md5_auth_stream _md5_auth_check 2>/dev/null || true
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
# En mode fixe, le planning déposé est vide quelle que soit la source.
if [ -n "$FAIR_VPAD_FILE" ]; then
    [ -r "$FAIR_VPAD_FILE" ] || preflight_fail "FAIR_VPAD_FILE illisible: $FAIR_VPAD_FILE"
    WALK_SCHED=$(cat "$FAIR_VPAD_FILE" | tr -d '\r\n')
    [ -n "$WALK_SCHED" ] || preflight_fail "FAIR_VPAD_FILE vide: $FAIR_VPAD_FILE"
fi
if [ "$WALK_SCHED_FIXE" = 1 ]; then
    WALK_SCHED_EFFECTIF=""   # déposé en manche de mesure : vide = aucune entrée
else
    WALK_SCHED_EFFECTIF="$WALK_SCHED"
fi
if [ -n "$FAIR_SAVE_DIR" ]; then
    [ -d "$FAIR_SAVE_DIR" ] || preflight_fail "FAIR_SAVE_DIR absent: $FAIR_SAVE_DIR (sinon laisser vide = même séquence de navigation)"
fi

if [ "$DRY_RUN" = 1 ]; then
    turn_guard_check gta --dry-run || true
    echo "  Grove.exe: préflight md5 relu en flux AVANT/APRES les manches (8014db23…/295424 o) ; écart ⇒ GROVE-DIRTY.txt + exit 3 ; presentmode=$( [ "${GROVE_PRESENTMODE:-0}" = 1 ] && echo OUI-gta-unif-seul || echo non)"
    echo "DRY-RUN precreate A/B — aucun contact console/SMB, aucun verrou pris"
    [ "$FAIR_ALLOW_SAME_ID" = 1 ] && echo "  MODE A/A (même build-id autorisé) — variance de boot"
    [ "$WITNESS" = 1 ] && echo "  MODE TEMOIN A/A : B=witness-1950 (meme code que A), mesure du biais d'ordre — docs/perf/ORDER-BIAS.md"
    echo "  ordre des manches : $ORDER ($NROUNDS manches, UNE session de ${BUDGET}s)"
    if [ "$A_OVERRIDE" = 1 ]; then
        echo "  A (override) : $A_SRC md5=$A_MD5 size=${A_SIZE:-?} build-id attendu '$EXPECT_A_ID' (${A_KIND} ; md5 relu en flux avant déploiement, build-id vérifié ; restauration = référence $REF_ID md5=$REF_MD5)"
    else
        echo "  A : $A_DLL md5=$A_MD5 size=$A_SIZE build-id attendu '$EXPECT_A_ID' (= 76ae9448)"
    fi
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
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR budget=${BUDGET}s nav=${NAV_SECONDS}s marche='${WALK_SCHED_EFFECTIF:-$WALK_SCHED}' 20s$([ "$WALK_SCHED_FIXE" = 1 ] && echo " (FIXE: caméra fixe, aucune entrée)")"
    echo "  sortie : $OUT/{A1,B1,B2,A2}/ (/A,/B aussi en AB/BA, /A1,/B,/A2 en ABA) verdict compteurs : shader dumped / SLOWCREATE / pipelines (created) / histogramme <33,4|33,4-50|≥50 ms / max frame"
    [ "$WITNESS" = 1 ] && echo "  TEMOIN A/A : |Δfps| >= 2 % => biais d'ordre (tous les verdicts BA a refaire en ABA/ABBA); < 2 % => pas de biais mesurable"
    echo "  EQUITE : même départ (sauvegarde ${FAIR_SAVE_DIR:-navigation+vpad figé}), même fenêtre 20 s"
    echo "           (t_inj+5,20→t_inj+25,20) ; alerte si draws/flip >${FAIR_MAX_DPF} % (contrôle, jamais invalide), rejet si <${FAIR_MIN_WIN_IMAGES} images/manche dans la fenêtre demandée (span observé non rejetant, WINDOW-EQUITY-FIX.md),"
    echo "           DEVICE LOST/crash, A1 vs A2 >${FAIR_MAX_AA} % ; --require-aa = $([ "$REQUIRE_AA" = 1 ] && echo oui || echo non)"
    case "${FAIR_MATCH_DRAWS}" in
        0|0.0) echo "  MATCH-DRAWS: désactivé (FAIR_MATCH_DRAWS=${FAIR_MATCH_DRAWS}) — verdict fps = métriques brutes, aucun crosscheck" ;;
        *) echo "  MATCH-DRAWS: crosscheck apparié annexe ≤ ${FAIR_MATCH_DRAWS} % (xbox_ab_crosscheck.py --match-draws ${FAIR_MATCH_DRAWS}, paires retenues informatives ; 0 paire n'invalide plus) — ${CROSSCHECK_PY:-INTROUVABLE (sauté avec alarme)}" ;;
    esac
    [ "$WITNESS" = 1 ] && echo "  MODE A/A (--aa) : même binaire deux fois ; |Δfps|, |Δdraw|, |Δslowframes| écrits dans aa-noise.json = seuil des A/B suivants"
    echo "  garde-fous : flock -n fd9, porte d entree c36ba73b exigée, md5 relu par flux"
    echo "               avant/après chaque manche, restauration A après chaque manche + trap EXIT,"
    echo "               PURGE shader_cache/pipeplan/words/spv.* avant chaque manche (relecture prouvée),"
    [ "$FAIR_ALLOW_SAME_ID" = 1 ] && echo "               MODE A/A (même build-id autorisé) — variance de boot : build-id identiques acceptés (avec journal explicite)," || echo "               build-id identiques refusés, frameprof.csv/critpath.bin interdits (DLL prod)"
    echo "  CHARGE : garde grossière à ~10 s sur draws/flip aligné (counters×flip log partiel, centre CHARGE_DPF=$CHARGE_DPF ±${CHARGE_BAND_PCT} % = [$(python3 -c "print(round($CHARGE_DPF*(1-$CHARGE_BAND_PCT/100)))"),$(python3 -c "print(round($CHARGE_DPF*(1+$CHARGE_BAND_PCT/100)))")], CHARGE_GUARD=$CHARGE_GUARD) ; hors bande ⇒ avertissement seul (charge-early-warn.txt), manche poursuivie — aucun indicateur à 10 s ne sépare BAS/HAUT (ρ=0,22) ; post-manche draws/image tardif (2ᵉ moitié fenêtre, ≥10 s sur 20 s) ∈ [850,1200] ⇒ manche ajustée @1000 (xbox-load-adjusted --reference-load 1000), avertissement si extrême vs CHARGE_BAND=$CHARGE_BAND ±10 % ; hors domaine / sans frames.bin / <100 images tardives (fenêtre entière ≥300 au verdict) ⇒ ajustement impossible ⇒ verdict invalide (jamais abort) — docs/perf/CHARGE-WINDOW-FIX.md"
    echo "               NAV ROBUSTE : 3 étapes draws/flips figées => nav retry 1: extra cross (cross@1:0.8,cross@2:0.8,start@3:0.8),"
    echo "               puis nav retry 2: restart app (stop+launch, md5+build-id revérifiés) ; abandon => ABORT monde non atteint"
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        echo "  SONDE frames-hist (--probe frames-hist) : sentinelle LocalState\\sessionframes (vide) +"
        echo "      env.txt GOWA_FRAMES_HIST=1 déposés et relus AVANT lancement (même mécanisme que fps_overlay) ;"
        echo "      preuve exigée en fin de manche dans LocalState\\session\\ps3base.log : 'sessionframes armed' (sinon manche refusée) ;"
        echo "      récupérés en fin de manche depuis LocalState\\session : frametimeline.csv, frames.bin,"
        echo "      frametimeline-summary.txt ; histogramme par image = frames.bin, sinon"
        echo "      hist_source=log-averaged(INTERDIT comme preuve) ⇒ manche invalide (code 4)"
        [ -n "$PROBE_ARMED_INFO" ] && echo "  $PROBE_ARMED_INFO"
        [ -n "$PROBE_WARN_STR" ] && echo "  $PROBE_WARN_STR"
    fi
    exit 0
fi

# ---- état de session / journaux ------------------------------------------------
mkdir -p "$OUT" || exit 1
JAR="$OUT/jar"; HDR="$OUT/hdr"; LOG="$OUT/session.log"
: > "$LOG"

say() { printf '%s  %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }

LOCKED=0; APP_PID=""; TOK=""; RESULT="unknown"; LAUNCHED=0
SHARE_TOUCHED=0; GROVE_DIRTY=""
RESTORED=0; CLEANUP_DONE=0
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
# get_session_file $1=nom $2=dest : artefacts de la sonde sessionframes sous
# LocalState\session (GOWA_SESSION_DIR posé par la sentinelle sessionframes ;
# cf. xbox-frametimeline-session.sh SESSION_REL=session, FIXED_PORTAL).
get_session_file() {
    get_file "$1" "$2" "${3:-180}" '\LocalState\session'
}
del_session_file() { # $1=nom sous LocalState\session (sorties sonde périmées)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState\session' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete session/$1 http %{http_code}\n" || true
}
del_file() { # $1=nom distant : supprime un fichier de LocalState (nettoyage sentinelles/sondes)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $1 http %{http_code}\n" || true
}
shoot() { # $1=dossier de manche $2=nom (t0|t20)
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
# restaure TOUJOURS la référence c36ba73b (invariant de sûreté, quel que
# soit le bras A utilisé — y compris avec override A) depuis l'artefact
# durable et PROUVE son md5 par relecture en flux tar ; 0 seulement si
# conforme (RESTORED=1 alors posé). Ne dépend jamais de A_DLL/A_MD5/A_SRC.
restore_ref() {
    local i
    for i in 1 2 3; do
        put_share "$REF_DLL" || { say "put de restauration $i refusé"; sleep 3; continue; }
        sleep 2
        if share_md5; then
            if [ "$SHARE_MD5" = "$REF_MD5" ] && { [ -z "${SHARE_SIZE:-}" ] || [ "$SHARE_SIZE" = "$REF_SIZE" ]; }; then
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
        lock_check_integrity release  # alerte durable si troncature/réécriture depuis la prise
        printf 'free %s (gta %s pid=%s)\n' "$(date -Iseconds)" "${AGENT:-gta-session}" "$$" >&9 2>/dev/null || true
        lock_mirror release           # copie durable des 5 dernières lignes (dont free)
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
    # mode sonde : sentinelle+env.txt retirés en trap (best-effort, comme le
    # live) — sans --probe, aucun fichier touché (sessionframes déjà purgé
    # en tête de manche suivante si un crash l'a laissé).
    if [ "$FRAMES_HIST_PROBE" = 1 ] && [ -n "${TOK:-}" ]; then
        del_file sessionframes >/dev/null 2>&1 || true
        del_file env.txt >/dev/null 2>&1 || true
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
# (t_inj+5,20 → t_inj+25,20, 20 s DETERMINISTIC-WINDOW) ; mode fixe
# (WALK_SCHED_FIXE=1, vpad vide, pas de marqueur ly-) : fenêtre ancrée sur
# $rdir/fixe-anchor.txt (horodatage du dépôt +5,20 → +25,20), sinon repli
# sur le span des flips ; compteurs sur TOUT le log ET sur la fenêtre ;
# série `pipelines (created)` ; histogramme des intervalles flip
# <33,4 / 33,4–50 / ≥50 ms + max frame (worst/slowframe).
# Le verdict (§4) se lit ici, pas au fps seul.
extract_precreate() { # $1=dossier de manche
    local rdir="$1" log="$1/ps3base.log" out="$1/precreate-extract.txt"
    python3 - "$log" "$out" "$rdir/fixe-anchor.txt" "$rdir" <<'PY'
import re, sys, os
log, out, anchor_path, rdir = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
inj = [t_of(l) for l in lines if "vpad file: ly-" in l]
inj = [t for t in inj if t is not None]
if inj:
    start, end = inj[-1] + 5.20, inj[-1] + 25.20
else:  # mode fixe : ancre dépôt, sinon span des flips
    start = end = None
    try:
        anchor = float(open(anchor_path).read().strip().splitlines()[0])
    except Exception:
        anchor = None
    flip_ts = [t_of(l) for l in lines if re.search(r"\brsx:\s*flip\s+\d+\b", l, re.I) and t_of(l) is not None]
    # les timestamps du log sont relatifs au démarrage du processus, pas
    # à l'horloge murale : l'ancre murale ne sert qu'à repérer le dépôt ;
    # la fenêtre fixe couvre le span des flips (20 s comme le trajet).
    if flip_ts:
        start, end = flip_ts[0] + 5.20, flip_ts[0] + 25.20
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
# intervalles flip + worst/slowframe pour histogramme et max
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
h_lt = sum(1 for v in intervals if v < 33.4)
h_mid = sum(1 for v in intervals if 33.4 <= v < 50.0)
h_hi = sum(1 for v in intervals if v >= 50.0)
# --- histogramme par image (sonde frames-hist, VARIANT-FRAMES-HIST) -------
# Source PRIORITAIRE : frames.bin de la sonde sessionframes (GFRM1, 1
# enregistrement/present, champ `gap` present-a-present ms, champ `t` =
# uptime s, MEME horloge que les horodatages du log), filtré sur la fenêtre
# de marche [start,end]. Buckets demi-ouverts [lo,hi) : <16,7 / [16,7,33,4) /
# [33,4,50) / [50,66,7) / >=66,7 ; hist_total = images retenues (aux bords
# pres : la 1re image apres `start` porte un gap mesure depuis avant la
# fenetre ; tolere +/-1) ; max_frame_ms = max des gaps retenus, donc
# coherent : max>=66,7 ssi hist_ge66_7>0.
# Sans frames.bin exploitable : hist_source=log-averaged(INTERDIT comme
# preuve) — moyennes sur les lignes rsx:flip loguees 1/60 (pics lisses,
# total != flips de la fenetre). Les verdicts doivent REFUSER, pas moyenner.
import struct as _struct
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
def _frames_hist(_rdir, _start, _end):
    p = os.path.join(_rdir, "frames.bin")
    if not (os.path.isfile(p) and os.path.getsize(p) > 88): return None
    try:
        data = open(p, "rb").read()
        if data[:5] != b"GFRM1": return None
        body = data[8:]; n = len(body) // _HREC.size
        vals = []
        for i in range(n):
            t = _HREC.unpack_from(body, i * _HREC.size)[0]
            g = _HREC.unpack_from(body, i * _HREC.size)[1]
            if _start is not None and not (_start <= t <= _end): continue
            if g == g and g != float("inf") and g >= 0: vals.append(float(g))
        if not vals: return None
        return _hist5(vals), max(vals), len(vals)
    except Exception:
        return None
fh = _frames_hist(rdir, start, end)
if fh is not None:
    (_hb0, _hb1, _hb2, _hb3, _hb4), _hmax, _htot = fh
    hist_source = "frames.bin"
else:
    _hb0 = _hb1 = _hb2 = _hb3 = _hb4 = _htot = 0
    _hmax = max(worst) if worst else (max(intervals) if intervals else 0.0)
    hist_source = "log-averaged(INTERDIT comme preuve)"
# queue par image : SOMME des compteurs par bloc (>50ms/>100ms, ~60 flips)
# des lignes flip en fenêtre (PAS des incréments : compteurs par bloc).
blk50 = blk100 = 0
for l in lines:
    if not inwin(l):
        continue
    m50 = re.search(r">50ms\s+(\d+)", l)
    m100 = re.search(r">100ms\s+(\d+)", l)
    if m50:
        blk50 += int(m50.group(1))
    if m100:
        blk100 += int(m100.group(1))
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
    f.write(f"hist_lt16_7={_hb0} hist_16_7_33_4={_hb1} hist_33_4_50={_hb2} hist_50_66_7={_hb3} hist_ge66_7={_hb4} hist_total={_htot}\n")
    f.write(f"hist_lt33_4={h_lt} hist_33_4_50={h_mid} hist_ge50={h_hi} hist_total={len(intervals)}\n")
    f.write(f"hist_source={hist_source}\n")
    f.write(f"blk_ge50={blk50} blk_ge100={blk100}\n")
    f.write(f"max_frame_ms={_hmax:.1f}\n")
    f.write(f"device_lost={cnt(r'DEVICE LOST|device lost')}\n")
PY
    say "extraction precreate $label -> $out"
    cat "$out" | tee -a "$LOG"
}
# ---- extraction équité (preuve par manche, FAIR-SESSION-PROTOCOL.md) ----------
# draws/flip de la fenêtre marche (t_inj+5,20 → t_inj+25,20) : delta des
# compteurs `counters: draws … frame F` (source cumulative, pas la somme),
# repli `drawprof2 (per draw, N draws)` si les compteurs sont absents ;
# flips = delta du compteur `rsx: flip` sur la même fenêtre. slowframes =
# lignes `slowframe:` (present gap) dans la fenêtre. crash = DEVICE LOST ou
# ligne crash/signal. fenêtre effective = span des flips dans la fenêtre.
extract_fair() { # $1=dossier de manche
    local rdir="$1" log="$1/ps3base.log" out="$1/fair-extract.txt"
    python3 - "$log" "$out" "$rdir/fixe-anchor.txt" <<'PY'
import re, sys, os
log, out, anchor_path = sys.argv[1], sys.argv[2], sys.argv[3]
lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
inj = [t_of(l) for l in lines if "vpad file: ly-" in l]
inj = [t for t in inj if t is not None]
if inj:
    start, end = inj[-1] + 5.20, inj[-1] + 25.20
else:  # mode fixe : span des flips (ancre dépôt murale non comparable, cf. precreate)
    flip_ts = [t_of(l) for l in lines if re.search(r"\brsx:\s*flip\s+\d+\b", l, re.I) and t_of(l) is not None]
    start, end = (flip_ts[0] + 5.20, flip_ts[0] + 25.20) if flip_ts else (None, None)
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
# queue par image : SOMME des compteurs par bloc (>50ms/>100ms) en fenêtre
blk50 = blk100 = 0
for l in lines:
    if not inwin(l):
        continue
    m50 = re.search(r">50ms\s+(\d+)", l)
    m100 = re.search(r">100ms\s+(\d+)", l)
    if m50:
        blk50 += int(m50.group(1))
    if m100:
        blk100 += int(m100.group(1))
def cnt(pat):
    rx = re.compile(pat, re.I)
    return sum(1 for l in lines if inwin(l) and rx.search(l))
slow = cnt(r"slowframe:")
lost = sum(1 for l in lines if re.search(r"DEVICE\s+LOST|device lost", l, re.I))
crash = sum(1 for l in lines if re.search(r"crash:\s*signal|segfault|abort\(\)|fatal error", l, re.I))
with open(out, "w") as f:
    f.write(f"t_inj={inj[-1] if inj else '?'}\n")
    f.write(f"window_start={start}\nwindow_end={end}\n")
    f.write(f"window_req_s={(end - start) if (start is not None and end is not None) else None}\n")
    f.write(f"window_span_s={win_span}\n")
    f.write(f"win_draws={win_draws} win_flips={win_flips} draws_source={src_draw}\n")
    f.write(f"draws_per_flip={per_frame_draws}\n")
    f.write(f"blk_ge50={blk50} blk_ge100={blk100}\n")
    f.write(f"slowframes_walk={slow}\n")
    f.write(f"device_lost={lost}\ncrash={crash}\n")
PY
    say "extraction fair $label -> $out"
    cat "$out" | tee -a "$LOG"
}
# ---- garde-charge grossière : avertissement seul dès ~10 s (docs/perf/CHARGE-POLICY.md) ----
# _charge_guard_eval LOG CENTRE PCT CUT_SPEC [CUT] :
#   draws/flip ALIGNÉ sur la fenêtre disponible du log PARTIEL :
#   flips `rsx: flip` dans [lo, hi], draws = compteur cumulatif
#   `counters: draws` interpolé (plus proche ≤ t) aux deux flips extrêmes,
#   lo = t_inj+5,20 (dernière injection ly-). Source disponible dès la
#   nav (déjà relue par la nav) : ni frames.bin (écrit en fin de manche)
#   ni `game clear` (Δdraws/ΔN faux : N compte les clears, pas les flips)
#   ne sont utilisés. échoue (return 1, sans rejet) si <2 flips dans la
#   fenêtre ou span de flips < 2,5 s (pas de preuve ≠ charge mauvaise) ;
#   sinon imprime « x<TAB>ecart_pct<TAB>source » et return 0 si dans
#   ±PCT % du centre, 2 si hors bande. Aucun contact console/SMB.
# CUT_SPEC : « win+<s> » (fin de fenêtre relative, ex. win+6.5) ou
#   « full » (fenêtre complète, contrôle post-manche). CUT optionnel =
#   horodatage absolu de fin (prioritaire sur CUT_SPEC).
_charge_guard_eval() {
    python3 - "$1" "$2" "$3" "$4" "${5:-}" <<'PY'
import os, re, sys
logp, centre, pct, cut_spec, cut = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4], sys.argv[5]
RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_CTR = re.compile(r"counters:\s*draws\s+(\d+)")
RE_FLIP = re.compile(r"\brsx:\s*flip\s+(\d+)\b")
if centre <= 0 or not os.path.isfile(logp):
    sys.exit(1)
lys, ctrs, flips = [], [], []
try:
    fh = open(logp, encoding="utf-8", errors="replace")
except Exception:
    sys.exit(1)
with fh:
    for line in fh:
        m = RE_TS.match(line)
        if not m: continue
        t = float(m.group(1))
        ml = RE_LY.search(line)
        if ml: lys.append((t, float(ml.group(1)), float(ml.group(2))))
        mc = RE_CTR.search(line)
        if mc: ctrs.append((t, int(mc.group(1))))
        mf = RE_FLIP.search(line)
        if mf: flips.append((t, int(mf.group(1))))
if lys:
    lys.sort(); lo = lys[-1][0] + lys[-1][1] + 5.0
else:
    lo = flips[0][0] if flips else None
if lo is None:
    sys.exit(1)
if cut:
    try: hi = float(cut)
    except Exception: sys.exit(1)
elif cut_spec.startswith("win+"):
    try: hi = lo + float(cut_spec[4:])
    except Exception: sys.exit(1)
elif cut_spec == "full":
    hi = float("inf")
else:
    sys.exit(1)
fs = [(t, c) for t, c in flips if lo <= t <= hi]
if len(fs) < 2:
    sys.exit(1)
def draws_at(t):
    v = None
    for tt, d in ctrs:
        if tt <= t: v = d
        else: break
    return v
d0, d1 = draws_at(fs[0][0]), draws_at(fs[-1][0])
df = fs[-1][1] - fs[0][1]
if d0 is None or d1 is None or df <= 0 or d1 < d0:
    sys.exit(1)
span = fs[-1][0] - fs[0][0]
if span < 2.5:
    sys.exit(1)
x = (d1 - d0) / float(df)
ec = (x - centre) / centre * 100.0
print("%.1f\t%+.1f\tcounters/flip" % (x, ec))
sys.exit(0 if abs(ec) <= pct else 2)
PY
}
# charge_guard_check RDIR LOG LABEL : hors bande ⇒ avertissement seul
# (charge-early-warn.txt) + continuation : aucun indicateur à ~10 s ne
# sépare BAS/HAUT (ρ=0,22, CHARGE-CALIBRATION.md) — la garde signale le
# grossier (gel/casse), le tri se fait post-manche sur le tardif.
# Le cutoff « win+6.5 » (fenêtre + 6,5 s ≈ fetch à ~10 s) garantit ≥2 flips
# sur 25/25 manches archivées (à +5,5 s : 24/25, un flip manquant).
charge_guard_check() {
    local rdir="$1" log="$2" lab="$3" out x ec src guard_rc=0
    [ "$CHARGE_GUARD" = 1 ] || { say "garde-charge désactivée (CHARGE_GUARD=0) manche $lab : aucun contrôle à ~10 s"; return 0; }
    out=$(_charge_guard_eval "$log" "$CHARGE_DPF" "$CHARGE_BAND_PCT" "win+6.5" "") && guard_rc=0 || guard_rc=$?
    if [ "$guard_rc" = 1 ]; then
        say "garde-charge manche $lab : source counters/flip absente ou <2 flips exploitables à ~10 s (win+6.5) — pas de rejet (pas de preuve ≠ hors bande)"
        return 0
    fi
    x=$(printf '%s' "$out" | cut -f1); ec=$(printf '%s' "$out" | cut -f2); src=$(printf '%s' "$out" | cut -f3)
    if [ "$guard_rc" = 2 ]; then
        printf 'CHARGE HORS BANDE (draws/flip %s,%s%%) — avertissement, manche poursuivie (manche %s, centre %s ±%s%%, source %s ; charge non mesurable à ~10 s, tri post-manche sur draws/image tardif)\n' "$x" "$ec" "$lab" "$CHARGE_DPF" "$CHARGE_BAND_PCT" "$src" | tee -a "$LOG"
        printf 'CHARGE HORS BANDE (draws/flip %s,%s%%) — avertissement, manche poursuivie (manche %s, centre %s ±%s%%, source %s)\n' "$x" "$ec" "$lab" "$CHARGE_DPF" "$CHARGE_BAND_PCT" "$src" > "$rdir/charge-early-warn.txt"
        return 0
    fi
    say "garde-charge manche $lab OK : draws/flip=$x (${ec}%, source $src, centre $CHARGE_DPF ±${CHARGE_BAND_PCT}%)"
}
# charge_post_check RDIR LABEL : contrôle APRÈS manche sur le log COMPLET
# (docs/perf/CHARGE-POLICY.md, CHARGE-WINDOW-FIX.md) : draws/image tardif
# (frames.bin sinon `game clear` Δdraws/ΔN, parse xbox-regime-check.py
# --pre). Tardif = 2ᵉ moitié de la fenêtre demandée (≥10 s sur 20 s ;
# ≥moitié en fenêtre longue, même définition que regime-check) ; domaine
# [850, 1200] pour cette métrique mi-fenêtre (bornes historiques
# [950, 1200] sur ≥20 s ; rejeu mirror-lite-0452 : 879–984 à ≥10 s) ⇒
# manche ajustée @1000 (avertissement si extrême vs CHARGE_BAND ±10 %,
# jamais d'invalidation) ; hors domaine / source ≠ frames.bin / n tardif
# <100 ⇒ ajustement impossible ⇒ marqueur charge-post-warn.txt, invalide
# le verdict (jamais d'abort ici). Fenêtre entière ≥300 images reste
# exigée par le verdict équité (FAIR_MIN_WIN_IMAGES, WIN flakes).
# Retourne 0 si ajustable/incalculable (ALARME journalisée), 2 si
# inajustable (le verdict est invalidé par l'appelant).
charge_post_check() {
    local rdir="$1" lab="$2" rc=0
    # draws/image tardif : même parse que regime-check (frames.bin sinon clears)
    if command -v python3 >/dev/null 2>&1; then
        local dpi_out dpi_rc=0
        dpi_out=$(python3 - "$rdir" "$CHARGE_BAND" <<'PY'
import math, os, re, struct, sys
rdir, centre = sys.argv[1], float(sys.argv[2])
REC = struct.Struct("<d12f6I"); GVBS = struct.Struct("<4q3q2Q2I")
RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_CLEAR = re.compile(r"game clear #(\d+).*\(draws\s+(\d+)\)")
logp = os.path.join(rdir, "ps3base.log")
lys, clears, recs, src = [], [], [], None
if os.path.isfile(logp):
    for line in open(logp, encoding="utf-8", errors="replace"):
        m = RE_TS.match(line)
        if not m: continue
        t = float(m.group(1))
        ml = RE_LY.search(line)
        if ml: lys.append((t, float(ml.group(1)), float(ml.group(2))))
        mc = RE_CLEAR.search(line)
        if mc: clears.append((t, int(mc.group(1)), int(mc.group(2))))
bp = os.path.join(rdir, "frames.bin")
if os.path.isfile(bp) and os.path.getsize(bp) > 88:
    try:
        data = open(bp, "rb").read()
        if data[:5] == b"GFRM1":
            body = data[8:]; nb = len(body) // REC.size
            blocks = [body[i * REC.size:(i + 1) * REC.size] for i in range(nb)]
            paired = False
            if nb >= 2:
                ok, cand = True, []
                for i in range(0, nb - 1, 2):
                    v = GVBS.unpack(blocks[i + 1])
                    if v[0] <= 0 or (v[3] != -1 and v[3] < v[0]) or v[7] > 10000:
                        ok = False; break
                    cand.append(v[8])
                if ok and cand and all(cand[i] <= cand[i + 1] for i in range(len(cand) - 1)):
                    paired = True
            for blk in (blocks[0::2] if paired else blocks):
                row = REC.unpack(blk)
                if math.isfinite(row[0]) and row[0] >= 0: recs.append((float(row[0]), float(row[13])))
            if recs: src = "frames.bin"
    except Exception:
        recs = []
if not recs:
    clears.sort()
    for (t0, n0, d0), (t1, n1, d1) in zip(clears, clears[1:]):
        if n1 > n0 and d1 >= d0: recs.append((t1, (d1 - d0) / float(n1 - n0)))
    if recs: src = "log (game clear)"
if not recs or src is None: sys.exit(1)
if lys:
    # Fenêtre demandée [t_inj+5,20 ; t_inj+25,20] (même ancrage que
    # regime-check). Tardif relatif à la fenêtre demandée : 2ᵉ moitié
    # (rel ≥ span/2 : ≥10 s sur 20 s ; fenêtre longue >25 s : ≥20 s
    # historique, même définition que regime-check — CHARGE-WINDOW-FIX).
    # L'ancien ≥15 s ne laissait que ~5 s / 66–98 images (<300) sur
    # mirror-lite-0452 ; rel ≥20 s était vide par construction.
    lys.sort(); lo = lys[-1][0] + 5.20; hi_req = lys[-1][0] + 25.20
    req_span = hi_req - lo
    late_s = 20.0 if req_span > 25.0 else req_span / 2.0
else:
    lo = recs[0][0]; hi_req = float("inf"); late_s = 20.0
vals = [d for t, d in recs if lo + late_s <= t <= hi_req and d > 0]
if len(vals) < 30 and src == "frames.bin": sys.exit(1)
if not vals: sys.exit(1)
x = sum(vals) / len(vals); ec = (x - centre) / centre * 100.0
print("%.1f\t%+.1f\t%s\t%d" % (x, ec, src, len(vals)))
# 0 = dans le domaine d'ajustement [850,1200] (métrique mi-fenêtre, voir
# en-tête de charge_post_check) ; 2 = hors domaine. Le seuil images
# tardif (≥100) est porté par l'appelant bash (n < 100 ⇒ inajustable).
DOM_LO = 850.0; DOM_HI = 1200.0
sys.exit(0 if DOM_LO <= x <= DOM_HI else 2)
PY
) && dpi_rc=0 || dpi_rc=$?
        if [ "$dpi_rc" = 1 ]; then
            printf 'CHARGE POST-MANCHE INAJUSTABLE (draws/image tardif incalculable — frames.bin/log absents ou <moitié fenêtre couverte) — ajustement impossible, manche %s à invalider\n' "$lab" | tee -a "$LOG"
            printf 'CHARGE POST-MANCHE INAJUSTABLE (draws/image tardif incalculable — frames.bin/log absents ou <moitié fenêtre couverte) — ajustement impossible, manche %s à invalider\n' "$lab" > "$rdir/charge-post-warn.txt"
            rc=2
        elif [ "$dpi_rc" = 2 ]; then
            local dx dec dsrc dn
            dx=$(printf '%s' "$dpi_out" | cut -f1); dec=$(printf '%s' "$dpi_out" | cut -f2); dsrc=$(printf '%s' "$dpi_out" | cut -f3); dn=$(printf '%s' "$dpi_out" | cut -f4)
            printf 'CHARGE POST-MANCHE HORS DOMAINE (draws/image tardif %s ∉ [850, 1200]) — ajustement impossible, manche %s à invalider (vs CHARGE_BAND %s (%s%%), source %s, n=%s tardif)\n' "$dx" "$lab" "$CHARGE_BAND" "$dec" "$dsrc" "$dn" | tee -a "$LOG"
            printf 'CHARGE POST-MANCHE HORS DOMAINE (draws/image tardif %s ∉ [850, 1200]) — ajustement impossible, manche %s à invalider (vs CHARGE_BAND %s (%s%%), source %s, n=%s tardif)\n' "$dx" "$lab" "$CHARGE_BAND" "$dec" "$dsrc" "$dn" > "$rdir/charge-post-warn.txt"
            rc=2
        else
            local dx dec dsrc dn
            dx=$(printf '%s' "$dpi_out" | cut -f1); dec=$(printf '%s' "$dpi_out" | cut -f2); dsrc=$(printf '%s' "$dpi_out" | cut -f3); dn=$(printf '%s' "$dpi_out" | cut -f4)
            if [ "$dsrc" != "frames.bin" ]; then
                printf 'CHARGE POST-MANCHE INAJUSTABLE (draws/image tardif %s ∈ [850, 1200] mais source %s ≠ frames.bin) — ajustement impossible sans frames.bin, manche %s à invalider\n' "$dx" "$dsrc" "$lab" | tee -a "$LOG"
                printf 'CHARGE POST-MANCHE INAJUSTABLE (draws/image tardif %s ∈ [850, 1200] mais source %s ≠ frames.bin) — ajustement impossible sans frames.bin, manche %s à invalider\n' "$dx" "$dsrc" "$lab" > "$rdir/charge-post-warn.txt"
                rc=2
            elif [ "${dn:-0}" -lt 100 ] 2>/dev/null; then
                printf 'CHARGE POST-MANCHE INAJUSTABLE (draws/image tardif %s ∈ [850, 1200] mais n=%s < 100 images tardives (fenêtre entière ≥300 exigée au verdict)) — ajustement impossible, manche %s à invalider\n' "$dx" "$dn" "$lab" | tee -a "$LOG"
                printf 'CHARGE POST-MANCHE INAJUSTABLE (draws/image tardif %s ∈ [850, 1200] mais n=%s < 100 images tardives (fenêtre entière ≥300 exigée au verdict)) — ajustement impossible, manche %s à invalider\n' "$dx" "$dn" "$lab" > "$rdir/charge-post-warn.txt"
                rc=2
            elif [ "$(python3 -c "print(1 if abs($dec) > 10 else 0)" 2>/dev/null)" = 1 ]; then
                printf 'CHARGE POST-MANCHE EXTRÊME (draws/image tardif %s,%s%% vs CHARGE_BAND %s) — manche %s ajustée @1000 (dans [850, 1200], source %s, n=%s tardif ≥100)\n' "$dx" "$dec" "$CHARGE_BAND" "$lab" "$dsrc" "$dn" | tee -a "$LOG"
            else
                say "charge post-manche $lab OK : draws/image tardif=$dx (${dec}%, source $dsrc, n=$dn tardif ≥100) ∈ [850, 1200] — manche ajustée @1000"
            fi
        fi
    fi
    return $rc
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
    [ "$vu" != "$EXPECT_A_ID" ] || [ "$FAIR_ALLOW_SAME_ID" = 1 ]   # EXPECT_B_ID non fixé : tout sauf le bras A (sauf MODE A/A même id)
}

# ---- une manche (A ou B), dans la prise de verrou courante ---------------------
# $1=label(A1|B1|B2|A2|A|B) $2=kind(local|url) $3=source $4=md5 attendu $5=taille attendue
# $6=build-id attendu dans le log (B) $7=manches restantes après celle-ci
run_round() {
    local label="$1" kind="$2" src="$3" wmd5="$4" wsz="$5" expect="$6" left="$7"
    local rdir="$OUT/$label" reserve=$(( 200 * left + 40 ))
    say "=== manche $label (source=$src md5=$wmd5 size=${wsz:-?} build-id attendu: ${expect:-TOUT-SAUF-UNVERSIONED}, manches restantes après: $left) ==="
    mkdir -p "$rdir" || die "dossier de manche illisible: $rdir"

    # sentinelles/sondes d'une session précédente : hors protocole (DLL prod,
    # §2.4/§6) — on les retire pour que frameprof.csv/critpath.bin relus
    # ensuite ne puissent venir que de CETTE manche.
    del_file chunk150 >/dev/null 2>&1 || true
    del_file ledger >/dev/null 2>&1 || true
    del_file frameprof.csv >/dev/null 2>&1 || true
    del_file critpath.bin >/dev/null 2>&1 || true
    # mode sonde (--probe frames-hist) : sorties périmées sous
    # LocalState\session purgées AVANT la manche, sinon un frames.bin d'une
    # manche antérieure passerait pour la preuve de CETTE manche (même
    # raison que live) ; un env.txt périmé partirait aussi (variable héritée).
    # Sans --probe : rien (sessions inchangées).
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        del_file env.txt >/dev/null 2>&1 || true
        for _stale in frametimeline.csv frames.bin frametimeline-summary.txt ps3base.log; do
            del_session_file "$_stale" >/dev/null 2>&1 || true
        done
    fi

    # PURGE cache shaders/pipelines (§6) : avant CHAQUE manche, sinon B
    # hérite du pipeplan/words écrit par A (ou B2 de B1) et le critère
    # « 0 dump / created plat » est déjà gagné d'avance. Prouvée dans
    # $rdir/purge.log ; non prouvée ⇒ die (restauration rejouée par le trap).
    NAV_RESTART_MD5=""
    purge_cache "$rdir"

    # déploiement + md5 relu en flux (avant lancement)
    # source : local:<chemin> (fichier durable) ou smb:<chemin NAS> ; sans
    # préfixe (ancien appel local $A_DLL historique) = fichier local.
    local deploysrc="$src"
    case "$deploysrc" in local:*) deploysrc="${deploysrc#local:}" ;; esac
    if [ "$kind" = url ]; then
        put_share_url "$deploysrc" || die "déploiement manche $label par lien signe échoué 3 fois"
    elif [ "$kind" = smb ]; then
        put_share_smb "$deploysrc" || die "copie NAS->jeu manche $label échouée 3 fois"
    else
        put_share "$deploysrc" || die "smbclient put manche $label échoué 3 fois"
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
    NAV_RESTART_MD5="$SHARE_MD5"   # relecture attendue au nav retry 2 (restart)

    # fps_overlay + vpad, prouvés par relecture (aucune sentinelle de sonde)
    printf '3' > "$rdir/fps_overlay"
    seed "$rdir/fps_overlay" fps_overlay '3' || die "fps_overlay manche $label non déposé"
    # sonde histogramme PAR IMAGE (opt-in --probe frames-hist) : même patron
    # que fps_overlay, déposé et relu AVANT le lancement — les DEUX dépôts
    # dans tous les cas : (a) env.txt « GOWA_FRAMES_HIST=1 » (variable
    # d'environnement lue par certains builds) ; (b) sentinelle vide
    # LocalState\sessionframes (seul mécanisme de frames-hist-2155).
    # Si le build déployé ignore env.txt (aucune chaîne GOWA_FRAMES_HIST/
    # env.txt au pré-contrôle), on le journalise : probe: armement par
    # sentinelle seule — env.txt déposé mais jamais invoqué comme preuve,
    # « sessionframes armed » reste exigée en fin de manche. Sans --probe :
    # rien.
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        printf 'GOWA_FRAMES_HIST=1\n' > "$rdir/env.txt"
        seed "$rdir/env.txt" env.txt 'GOWA_FRAMES_HIST=1' || die "env.txt (GOWA_FRAMES_HIST=1) manche $label non déposé"
        : > "$rdir/sessionframes"
        seed "$rdir/sessionframes" sessionframes '' || die "sentinelle sessionframes manche $label non déposée"
        if [ -n "$PROBE_ARMED_INFO" ]; then
            say "probe: armement par sentinelle seule — env.txt/GOWA_FRAMES_HIST ignorés par le build déployé (manche $label) ; preuve exigée : 'sessionframes armed'"
        fi
    fi
    # mode fixe : vpad.txt VIDE (aucune entrée) ; sinon trajet ly- déposé
    printf '%s' "${WALK_SCHED_EFFECTIF:-}" > "$rdir/vpad.txt"
    seed "$rdir/vpad.txt" vpad.txt "${WALK_SCHED_EFFECTIF:-}" || die "vpad.txt manche $label non déposé"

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

    # nav jusqu'au monde : draws > 1 000 000 ET flips > 2 000, build-id vérifié.
    # Robustesse (NAV-ROBUST.md) : 3 étapes draws/flips FIGÉES sur deux lectures
    # non vides (app restée au menu / dialogue attendant un cross) =>
    #   nav retry 1: extra cross (cross@1:0.8,cross@2:0.8,start@3:0.8), boucle relancée ;
    #   nav retry 2: restart app (stop+launch, md5 partage + build-id revérifiés),
    #   boucle relancée depuis l'étape 1 ; deadline NAV_SECONDS réarmée par tentative,
    #   garde-budget de manche inchangée. Échec persistant => ABORT monde non atteint.
    local nav_deadline=$(( $(date +%s) + NAV_SECONDS )) WORLD=no step=0 S D F seen_id=""
    local _prevD="" _prevF="" _seenDF=0 _stall=0
    # arme la détection : les deux compteurs sont présents/non vides
    _navn() { # $1=D $2=F : imprimer 1 si non vides, numériques et présents
        case "${1:-}" in ''|*[!0-9]*) echo 0 ;; *) case "${2:-}" in ''|*[!0-9]*) echo 0 ;; *) echo 1 ;; esac ;; esac
    }
    # une tentative = dépôt vpad + lecture log + vérifs build-id ; WORLD=yes si monde.
    # $1=label $2=expect $3=schedule $4=numéro d'étape (pour le vpad) ; lit/pose D F seen_id.
    _nav_one() {
        local _lab="$1" _exp="$2" _sched="$3" _n="$4" code
        printf '%s\n#n%s' "$_sched" "$_n" > "$rdir/vpad.txt"
        code=$(put_file "$rdir/vpad.txt" vpad.txt '%5CLocalState')
        say "nav $_lab $_n vpad http=$code schedule=$_sched"
        sleep "$NAV_STEP_SLEEP"; get_file ps3base.log "$rdir/nav.log"
        seen_id=$(build_id_of "$rdir/nav.log")
        if [ -n "$seen_id" ] && ! check_build_id "$_lab" "$_exp" "$seen_id"; then
            die "build-id manche $_lab = '$seen_id' != attendu '${_exp:-TOUT-SAUF-UNVERSIONED}' — mauvaise DLL déployée, manche invalide"
        fi
        D=$(max_counter "$rdir/nav.log" 'counters: draws [0-9]+')
        F=$(max_counter "$rdir/nav.log" 'rsx: flip [0-9]+')
        say "nav $_lab $_n draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?}"
        if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
            return 0
        fi
        return 1
    }
    # tentative 0 : séquence historique (étapes 1..4 puis cross@1 répété)
    while [ "$(date +%s)" -lt "$nav_deadline" ] && [ "$WORLD" != yes ]; do
        [ "$(budget_left)" -lt "$reserve" ] && die "budget insuffisant pour finir la manche $label (reste $(budget_left)s, réserve ${reserve}s)"
        step=$(( step + 1 ))
        case $step in
            1) S='cross@1:0.6' ;;
            2) S='cross@1:0.8,cross@3:0.8' ;;
            3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
            4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
            *) S='cross@1:0.8' ;;
        esac
        if _nav_one "$label" "$expect" "$S" "$step"; then WORLD=yes; break; fi
        # stagnation : 3 lectures (D,F présents) identiques à la précédente
        if [ "$(_navn "${D:-}" "${F:-}")" = 1 ]; then
            if [ "$_seenDF" = 1 ] && [ "${D:-}" = "$_prevD" ] && [ "${F:-}" = "$_prevF" ]; then
                _stall=$(( _stall + 1 ))
            else
                _stall=1
            fi
            _prevD="${D:-}"; _prevF="${F:-}"; _seenDF=1
        else
            _stall=0
        fi
        if [ "$_stall" -ge 3 ]; then break; fi
        [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav $label"; break; }
    done
    # tentative 1 : séquence de déblocage (2 cross espacés de 0,8 s, puis start), boucle relancée
    if [ "$WORLD" != yes ] && [ -n "$(ours_pid)" ]; then
        say "nav retry 1: extra cross (manche $label, draws=${D:-?} flips=${F:-?} figés)"
        nav_deadline=$(( $(date +%s) + NAV_SECONDS )); step=0; _prevD=""; _prevF=""; _seenDF=0; _stall=0
        while [ "$(date +%s)" -lt "$nav_deadline" ] && [ "$WORLD" != yes ]; do
            [ "$(budget_left)" -lt "$reserve" ] && die "budget insuffisant pour finir la manche $label (reste $(budget_left)s, réserve ${reserve}s)"
            step=$(( step + 1 ))
            if [ "$step" = 1 ]; then S='cross@1:0.8,cross@2:0.8,start@3:0.8'; else S='cross@1:0.8'; fi
            if _nav_one "$label" "$expect" "$S" "$step"; then WORLD=yes; break; fi
            if [ "$(_navn "${D:-}" "${F:-}")" = 1 ]; then
                if [ "$_seenDF" = 1 ] && [ "${D:-}" = "$_prevD" ] && [ "${F:-}" = "$_prevF" ]; then
                    _stall=$(( _stall + 1 ))
                else
                    _stall=1
                fi
                _prevD="${D:-}"; _prevF="${F:-}"; _seenDF=1
            else
                _stall=0
            fi
            if [ "$_stall" -ge 3 ]; then break; fi
            [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav $label (retry 1)"; break; }
        done
        say "nav retry 1 terminé manche $label: monde=$WORLD (draws=${D:-?} flips=${F:-?})"
    fi
    # tentative 2 : redémarrage propre UNE fois (stop+launch), md5+build-id revérifiés
    if [ "$WORLD" != yes ]; then
        say "nav retry 2: restart app (manche $label, draws=${D:-?} flips=${F:-?} figés)"
        case "$NAV_RESTART_MD5" in
            ''|*[!0-9a-fA-F]*) : ;;  # md5 attendu non posé : la relecture partage ci-dessous fait foi
            *)
                if ! share_md5 || [ "$SHARE_MD5" != "$NAV_RESTART_MD5" ]; then
                    die "nav retry 2 manche $label : md5 partage revérifié != attendu ($NAV_RESTART_MD5) — mauvaise DLL déployée, restart refusé"
                else
                    say "nav retry 2 manche $label : md5 partage revérifié ok ($SHARE_MD5)"
                fi ;;
        esac
        _oldpid=$(ours_pid)
        if [ -n "$_oldpid" ]; then
            if ! stop_ours "$_oldpid"; then
                say "nav retry 2 manche $label : arrêt non confirmé"
                APP_PID=""
            fi
        fi
        sleep 2
        rows=$(grove_rows) || die "liste des processus illisible avant relance manche $label"
        while IFS=$'\t' read -r pid pkg pstate; do
            [ -n "${pid:-}" ] || continue
            [ "$pkg" = "$PFN" ] || die "Grove étranger avant relance manche $label ($pid, $pkg)"
        done <<< "$rows"
        APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
        launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
            -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
            -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$rdir/launch-retry.out" -w '%{http_code}') || launch=000
        say "nav retry 2 manche $label launch http=$launch (aumid=$AUMID)"
        [ "$launch" = 200 ] || die "relance manche $label refusée (nav retry 2)"
        LAUNCHED=1
        APP_PID=""
        for i in $(seq 1 30); do
            pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
        done
        [ -n "${APP_PID:-}" ] || die "aucun Grove.exe après relance manche $label (nav retry 2)"
        say "nav retry 2 manche $label en cours pid=$APP_PID"
        nav_deadline=$(( $(date +%s) + NAV_SECONDS )); step=0; _prevD=""; _prevF=""; _seenDF=0; _stall=0; D=""; F=""; seen_id=""
        while [ "$(date +%s)" -lt "$nav_deadline" ] && [ "$WORLD" != yes ]; do
            [ "$(budget_left)" -lt "$reserve" ] && die "budget insuffisant pour finir la manche $label (reste $(budget_left)s, réserve ${reserve}s)"
            step=$(( step + 1 ))
            case $step in
                1) S='cross@1:0.6' ;;
                2) S='cross@1:0.8,cross@3:0.8' ;;
                3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
                4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
                *) S='cross@1:0.8' ;;
            esac
            if _nav_one "$label" "$expect" "$S" "$step"; then WORLD=yes; break; fi
            if [ "$(_navn "${D:-}" "${F:-}")" = 1 ]; then
                if [ "$_seenDF" = 1 ] && [ "${D:-}" = "$_prevD" ] && [ "${F:-}" = "$_prevF" ]; then
                    _stall=$(( _stall + 1 ))
                else
                    _stall=1
                fi
                _prevD="${D:-}"; _prevF="${F:-}"; _seenDF=1
            else
                _stall=0
            fi
            if [ "$_stall" -ge 3 ]; then break; fi
            [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav $label (retry 2)"; break; }
        done
        say "nav retry 2 terminé manche $label: monde=$WORLD (draws=${D:-?} flips=${F:-?})"
    fi
    say "monde atteint manche $label: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
    [ "$WORLD" = "yes" ] || die "monde non atteint manche $label (draws<=1M ou flips<=2000)"
    check_build_id "$label" "$expect" "$seen_id" || die "build-id attendu jamais journalisé manche $label (vu: '${seen_id:-rien}', attendu: '${expect:-TOUT-SAUF-UNVERSIONED}') — manche invalide"

    # marche mesurée 20 s [t_inj+5,20 ; t_inj+25,20] : vpad redéposé et
    # relu, capture t0, garde-charge grossière à ~10 s (avertissement seul),
    # capture t20, puis logs. Mode fixe : dépôt VIDE (aucune entrée) ;
    # ancre de fenêtre $rdir/fixe-anchor.txt.
    printf '%s' "${WALK_SCHED_EFFECTIF:-}" > "$rdir/vpad.txt"
    seed "$rdir/vpad.txt" vpad.txt "${WALK_SCHED_EFFECTIF:-}" || die "vpad de marche manche $label non relu"
    if [ "$WALK_SCHED_FIXE" = 1 ]; then
        date +%s.%N > "$rdir/fixe-anchor.txt"
        printf '%s\n' "mode fixe: vpad vide déposé, ancre dépôt $(cat "$rdir/fixe-anchor.txt")" > "$rdir/vpad-fixe-mode.txt"
    fi
    sleep 1
    shoot "$rdir" t0 || say "WARNING capture t0 manche $label manquante"
    # garde-charge grossière à ~10 s : draws/flip aligné (counters×flip) du log
    # PARTIEL (source dispo dès la nav ; frames.bin n'existe qu'en fin de
    # manche) ; hors bande ⇒ avertissement seul (charge-early-warn.txt),
    # manche poursuivie — aucun indicateur à 10 s ne sépare BAS/HAUT
    # (docs/perf/CHARGE-POLICY.md). Délai : sleep 10 (pas 9) pour
    # garantir ≥2 flips dans [t_inj+5,20 ; +6,5] (25/25 archivées).
    sleep 10
    get_file ps3base.log "$rdir/charge-guard.log" 60
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        rm -f "$rdir/frames.bin.partial"
        get_session_file frames.bin "$rdir/frames.bin.partial" 60 || true
        [ -s "$rdir/frames.bin.partial" ] && cp "$rdir/frames.bin.partial" "$rdir/frames.bin" 2>/dev/null || true
    fi
    charge_guard_check "$rdir" "$rdir/charge-guard.log" "$label"
    sleep 10; shoot "$rdir" t20 || say "WARNING capture t20 manche $label manquante"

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
    # sonde frames-hist : artefacts PAR IMAGE depuis LocalState\session
    # (GOWA_SESSION_DIR posé par la sentinelle sessionframes). L'arrêt du
    # Grove (plus bas) doit PRÉCÉDER la copie définitive : copiée avant
    # l'arrêt, la sonde s'arrête avant la fin de la fenêtre demandée
    # (counterbatch-0320 A : rel 16,3 s < 20 s — WINDOW-EQUITY-FIX.md).
    # La preuve « sessionframes armed » se lit dans
    # LocalState\session\ps3base.log (LOG_INFO session::begin apres
    # mirror_to) ; le say() va dans gowa.log, jamais dans ce ps3base.log
    # racine. Copie intermédiaire (avant arrêt) seulement pour vérifier
    # l'armement ; la copie définitive des artefacts est APRÈS l'arrêt,
    # avant l'extraction (qui choisit frames.bin sinon log-averaged
    # INTERDIT comme preuve).
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        rm -f "$rdir/ps3base-session.log"
        get_session_file ps3base.log "$rdir/ps3base-session.log" 180
        if [ -s "$rdir/ps3base-session.log" ] && grep -aq 'sessionframes armed' "$rdir/ps3base-session.log"; then
            say "probe: armement confirmé — 'sessionframes armed' vérifié (LocalState\\session\\ps3base.log, manche $label)${PROBE_ARMED_INFO:+ ; env.txt ignoré par ce build (sentinelle seule)}"
        else
            # Preuve « armed » absente = sonde non armée dans CETTE manche :
            # on refuse ici (même refus que hist_source=log-averaged, ligne
            # plus bas) plutôt que de conclure sur un histogramme lissé.
            die "sonde manche $label : 'sessionframes armed' ABSENT de LocalState\\session\\ps3base.log — sonde non armée, manche refusée"
        fi
    fi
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

    # arrêt du seul paquet, plus aucun Grove, restauration A prouvée.
    # L'arrêt PRÉCÈDE la copie définitive des artefacts sonde : copiée
    # avant, frames.bin s'arrête avant la fin de la fenêtre demandée
    # (WINDOW-EQUITY-FIX.md). L'extraction se fait ensuite sur la copie
    # complète, avant la restauration de la référence.
    pid=$(ours_pid)
    [ -n "$pid" ] && { stop_ours "$pid" || die "arrêt du Grove manche $label non confirmé"; }
    APP_PID=""
    rows=$(grove_rows) || die "liste des processus illisible après arrêt manche $label"
    [ -z "$rows" ] || die "Grove encore listé après arrêt manche $label: $rows"
    say "aucun Grove.exe restant après manche $label"
    LAUNCHED=0
    if [ "$FRAMES_HIST_PROBE" = 1 ]; then
        for _sf in frametimeline.csv frames.bin frametimeline-summary.txt; do
            rm -f "$rdir/$_sf"
            get_session_file "$_sf" "$rdir/$_sf" 180
            if [ -s "$rdir/$_sf" ]; then
                say "sonde manche $label : $_sf relu après arrêt ($(stat -c %s "$rdir/$_sf") o, LocalState\\session)"
            else
                alarm "sonde manche $label : $_sf ABSENT (LocalState\\session) — histogramme par image introuvable"
            fi
        done
    fi
    extract_precreate "$rdir"
    # preuve équité de la manche (draws/flip fenêtre, slowframes, crash)
    extract_fair "$rdir"
    # contrôle post-manche (CHARGE-WINDOW-FIX.md) : draws/image tardif
    # (2ᵉ moitié de la fenêtre demandée) vs domaine [850,1200] ; dans le
    # domaine ⇒ manche ajustée @1000 (avertissement si extrême vs
    # CHARGE_BAND, n tardif ≥100) ; hors domaine / sans frames.bin /
    # n tardif <100 ⇒ marqueur charge-post-warn.txt lu par le verdict
    # équité (invalide, jamais d'abort à mi-manche). Fenêtre entière
    # ≥300 images exigée par le verdict équité lui-même.
    charge_post_check "$rdir" "$label" || say "charge post-manche $label INAJUSTABLE (voir charge-post-warn.txt) — verdict équité invalidera"
    # mode sonde : histogramme log-averaged = INTERDIT comme preuve (moyennes
    # sur ~60 flips, pics lisses, total != flips). Refus de conclure.
    if [ "$FRAMES_HIST_PROBE" = 1 ] && { [ ! -s "$rdir/frames.bin" ] || grep -aq 'hist_source=log-averaged' "$rdir/precreate-extract.txt" 2>/dev/null; }; then
        die "histogramme log-averaged pour la manche $label — INTERDIT comme preuve (frames.bin par image absent), verdict refusé"
    fi
    restore_ref || die "c36ba73b NON restaurée après manche $label — ne pas continuer"
    say "=== fin manche $label (restaurée et prouvée) ==="
}

# ---- verrou (flock -n sur fd 9) -------------------------------------------------
lock_snapshot  # taille+md5 avant le verrou (base de comparaison, append simple exigé)
# garde de tour : AVANT verrou et tout contact console/SMB (exit 2 si refus, docs/perf/CONSOLE-TURN-GUARD.md)
[ "${DRY_RUN:-0}" = 1 ] && export TURN_DRY=1
turn_guard_check gta
exec 9>>"$LOCK" || die "impossible d'ouvrir $LOCK"
if ! flock -n 9; then die "console occupée: $(tail -n 1 "$LOCK" 2>/dev/null)"; fi
LOCKED=1
printf '%s %s pid=%s ordre=%s\n' "$AGENT" "$(date -Iseconds)" "$$" "$ORDER" >&9
if [ "$(stat -c %i "$LOCK" 2>/dev/null)" != "$(stat -Lc %i "/proc/$$/fd/9" 2>/dev/null)" ]; then
    LOCKED=0; exec 9>&-; die "console.lock remplacé après la prise du verrou"
fi
lock_check_integrity acquire   # alerte durable si troncature/réécriture pendant la prise
lock_snapshot                  # nouvelle base (inclut notre ligne) pour le rendu
lock_mirror acquire            # copie durable des 5 dernières lignes
DEADLINE=$(( $(date +%s) + BUDGET ))
say "verrou pris (ordre=$ORDER), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
[ "$FAIR_ALLOW_SAME_ID" = 1 ] && say "MODE A/A (même build-id autorisé) — variance de boot"
say "bras A: src=$A_SRC kind=$A_KIND md5=$A_MD5 size=${A_SIZE:-?} build-id attendu='$EXPECT_A_ID' (override=$A_OVERRIDE) ; restauration (toujours) : $REF_DLL md5=$REF_MD5"
say "B source=$B_SRC kind=$B_KIND md5=$B_MD5"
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

# ---- porte d entree : c36ba73b doit être en place (md5 relu en flux) -----------
share_md5 || die "lecture de la DLL du partage impossible"
prev_md5="$SHARE_MD5"; prev_size="${SHARE_SIZE:-}"
say "DLL du partage: md5=$prev_md5 size=${prev_size:-?}"
printf '%s  %s\n' "$prev_md5" "${prev_size:-flux-md5-seul}" > "$OUT/prev-md5.txt"
if [ "$prev_md5" != "$REF_MD5" ]; then
    die "c36ba73b absente du partage (md5=$prev_md5) — sonde précédente non restaurée : restaurer avant de mesurer"
fi

# ---- les manches, dans la même prise de verrou ---------------------------------
# ABBA (défaut, objectif 2 sessions) : A1 B1 B2 A2 — le 2e A encadre le
# dérive thermique/session ; AB/BA : 2 manches (une session). L'étiquette
# numérotée (A1/B1/…) garde chaque preuve séparée ; en AB/BA on retombe sur
# A/B pour rester comparable aux sessions bindlayout déjà archivées.
run_one() {
    case "$1" in
        A1|A2|A) run_round "$1" "$A_KIND" "$A_SRC" "$A_MD5" "${A_SIZE:-}" "$EXPECT_A_ID" "$2" ;;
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
[ "$SHARE_MD5" = "$REF_MD5" ] || die "partage final md5=$SHARE_MD5 != c36ba73b (restauration rejouée par le trap)"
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
[ "$A_OVERRIDE" = 1 ] && say "bras A utilisé (override): $A_SRC md5=$A_MD5 build-id attendu='$EXPECT_A_ID' — restauration toujours $REF_ID md5=$REF_MD5 (voir docs/perf/A-ARM-OVERRIDE.md)"
# MODE A/A (même build-id autorisé) — variance de boot : FAIR_ALLOW_SAME_ID=1
# lève le refus verdict (exit 4) ci-dessous ; journal explicite en tête.
[ "$FAIR_ALLOW_SAME_ID" = 1 ] && say "MODE A/A (même build-id autorisé) — variance de boot"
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
    if [ -n "$id_a" ] && [ "$id_a" = "$id_b" ] && [ "$FAIR_ALLOW_SAME_ID" != 1 ]; then
        RESULT="verdict=invalide build-id-identiques=$id_a"
        say "VERDICT: invalide (build-id identiques: $id_a) — même binaire des deux côtés, A/B refusé"
        printf '%s\n' '{"verdict":"invalide","reasons":["build-id identiques"]}' > "$OUT/verdict.json"
        exit 4
    fi
    [ "$FAIR_ALLOW_SAME_ID" != 1 ] || say "MODE A/A (même build-id autorisé) — variance de boot : build-id A/B identiques ($id_a) acceptés, verdict exit 4 levé"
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
       "a_src": "c36ba73b (témoin, override interdit)",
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
# DEVICE LOST/crash, si une manche a <FAIR_MIN_WIN_IMAGES images dans la
# fenêtre demandée [t_inj+5,20 ; t_inj+25,20] (comparaison sur la fenêtre
# temporelle relative demandée, pas sur le span observé — un écart de span
# n'invalide plus : WINDOW-EQUITY-FIX.md), ou si A1 vs A2 (même bras,
# ordre ABBA/ABA) diffère >FAIR_MAX_AA % en draws/flip (contrôle).
# draws/flip est un CONTRÔLE affiché (alerte >FAIR_MAX_DPF %),
# JAMAIS un motif d'invalidité (décision superviseur).
# En mode --aa le bruit (Δfps apparié + Δdraws/flip + Δslowframes) est écrit
# dans aa-noise.json et devient le seuil de significativité des A/B suivants.
say "verdict équité (inline ; voir $OUT/verdict.json)"
if python3 - "$OUT" "$FAIR_MAX_DPF" "$FAIR_MIN_WIN_IMAGES" "$FAIR_MAX_AA" "$A_SRC" "$A_MD5" "$EXPECT_A_ID" "$A_OVERRIDE" <<'PYEOF' | tee "$OUT/fair-verdict.md"
import json, os, sys
out, max_dpf, min_win_images, max_aa = sys.argv[1], float(sys.argv[2]), int(float(sys.argv[3])), float(sys.argv[4])
a_src, a_md5, expect_a, a_ovr = sys.argv[5:9]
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
# contrôle post-manche (CHARGE-WINDOW-FIX.md) : marqueur posé par
# charge_post_check si l'ajustement est impossible (hors domaine
# [850,1200] mi-fenêtre / sans frames.bin / n tardif <100 ; fenêtre
# entière ≥300 contrôlée juste ci-dessous) — invalide le verdict
# (jamais un abort en manche). Extrême dans le domaine = avertissement.
for lab, r in A + B:
    if os.path.exists(os.path.join(out, lab, "charge-post-warn.txt")):
        reasons.append("%s charge post-manche inajustable (voir %s/charge-post-warn.txt)" % (lab, lab))
dpf_a, dpf_b = mean(A, "draws_per_flip"), mean(B, "draws_per_flip")
win_a, win_b = mean(A, "window_span_s"), mean(B, "window_span_s")
d_dpf = pct(dpf_a, dpf_b); d_win = pct(win_a, win_b)
# Équité sur la fenêtre DEMANDÉE [t_inj+5,20 ; t_inj+25,20] : chaque manche
# doit contenir ≥min_win_images images (win_flips aux flips extrêmes) dans
# cette fenêtre. Un écart de span observé (premier/dernier flip dans la
# fenêtre) n'invalide plus — c'est la couverture demandée qui compte
# (WINDOW-EQUITY-FIX.md ; historique : écart de span >10 % rejetait tout).
def win_images(r):
    raw = r.get("win_draws", "")
    m = None
    try:
        m = float([p for p in raw.split() if p.startswith("win_flips=")][0].split("=", 1)[1])
    except Exception:
        pass
    if m is not None:
        return int(m)
    v = fv(r, "win_flips")
    return int(v) if v is not None else None
def req_span(r):
    return fv(r, "window_req_s")
winimg_a, winimg_b = mean(A, "win_flips"), mean(B, "win_flips")
# lecture directe win_flips (extract écrit win_flips= dans win_draws=)
def mean_win(rows):
    vals = [win_images(r) for _, r in rows]; vals = [v for v in vals if v is not None]
    return sum(vals) / len(vals) if vals else None
winimg_a, winimg_b = mean_win(A), mean_win(B)
req_a = req_span(A[0][1]) if A else None; req_b = req_span(B[0][1]) if B else None
# draws/flip : CONTRÔLE affiché seulement (alerte, jamais invalide).
alerts = []
if d_dpf is None: alerts.append("draws/flip fenêtre incalculable (counters/drawprof2 absents ?) — contrôle n/a")
elif d_dpf > max_dpf: alerts.append("ALERTE draws/flip A=%.1f B=%.1f écart %.1f %% > %.0f %% — scène peu comparable, verdict à relire" % (dpf_a, dpf_b, d_dpf, max_dpf))
if winimg_a is None or winimg_b is None:
    reasons.append("images fenêtre demandée incalculables (flips absents ?)")
else:
    for lab, rows in (("A", A), ("B", B)):
        for d, r in rows:
            wi = win_images(r)
            if wi is None or wi < min_win_images:
                reasons.append("%s images fenêtre demandée %s < %d (fenêtre [t_inj+5,20 ; t_inj+25,20])" % (d, wi, min_win_images))
    if d_win is not None:
        alerts.append("span observé A=%s s B=%s s (écart %.1f %% signalé, non rejetant : fenêtre demandée couverte)" % (("%.1f" % win_a) if win_a else "?", ("%.1f" % win_b) if win_b else "?", d_win))
# A1 vs A2 : même bras encadrant ; >seuil = dérive de session, A/B non fiable.
aa_draw = aa_win = None
if len(A) >= 2:
    aa_draw = pct(fv(A[0][1], "draws_per_flip"), fv(A[-1][1], "draws_per_flip"))
    aa_win = pct(fv(A[0][1], "window_span_s"), fv(A[-1][1], "window_span_s"))
    if aa_draw is not None and aa_draw > max_aa:
        alerts.append("A1 vs A2 draws/flip écart %.1f %% > %.0f %% — contrôle (dérive de scène, jamais invalide)" % (aa_draw, max_aa))
    if aa_win is not None and aa_win > max_aa:
        alerts.append("A1 vs A2 span observé écart %.1f %% > %.0f %% — signalé, non rejetant (fenêtre demandée : voir images)" % (aa_win, max_aa))
res = {"verdict": "invalide" if reasons else "comparable", "reasons": reasons, "alerts": alerts,
       "bras_A": {"source": a_src, "md5": a_md5, "build_id_attendu": expect_a,
                  "override": a_ovr == "1"},
       "seuils_pct": {"draws_per_flip_alerte": max_dpf, "fenetre_images_min": min_win_images, "aa": max_aa},
       "A_window_req_s": req_a, "B_window_req_s": req_b,
       "A_draws_per_flip": dpf_a, "B_draws_per_flip": dpf_b, "delta_draws_per_flip_pct": d_dpf,
       "A_window_span_s": win_a, "B_window_span_s": win_b, "delta_window_pct": d_win,
       "A_window_images": winimg_a, "B_window_images": winimg_b,
       "aa_delta_draws_per_flip_pct": aa_draw, "aa_delta_window_pct": aa_win,
       "A": dict(A), "B": dict(B)}
json.dump(res, open(os.path.join(out, "fair-verdict.json"), "w"), indent=2, ensure_ascii=False)
print("# Bras A (%s, %s, build-id attendu `%s`) — restauration toujours c36ba73b" % (a_src, a_md5, expect_a))
print("# Verdict équité : **%s** (draws/flip[contrôle] A=%s B=%s écart %s %%, images fenêtre demandée A=%s B=%s, span observé A=%s s B=%s s)" % (
    res["verdict"], ("%.1f" % dpf_a) if dpf_a else "?", ("%.1f" % dpf_b) if dpf_b else "?",
    ("%.1f" % d_dpf) if d_dpf is not None else "?",
    ("%.0f" % winimg_a) if winimg_a is not None else "?", ("%.0f" % winimg_b) if winimg_b is not None else "?",
    ("%.1f" % win_a) if win_a else "?", ("%.1f" % win_b) if win_b else "?"))
for r in reasons: print("- %s" % r)
for a in alerts: print("- ALERTE %s" % a)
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
# crosscheck par image (informata, ne bloque plus sur draws/flip) :
# 0 paire appariée n'invalide plus ; seul un verdict invalide du
# crosscheck (DEVICE LOST / build-id / N insuffisant) bloque.
case "${FAIR_MATCH_DRAWS}" in
    0|0.0) say "crosscheck apparié désactivé (FAIR_MATCH_DRAWS=0) — verdict fps = métriques brutes" ;;
    *)
        if [ -n "${A_LOG:-}" ] && [ -n "${B_LOG:-}" ]; then
            if ! run_crosscheck ab "$A_LOG" "$B_LOG"; then
                RESULT="verdict=invalide crosscheck-invalide equite=$fair_verdict id_a=$id_a id_b=$id_b ordre=$ORDER"
                printf '%s\n' '{"verdict":"invalide","reasons":["crosscheck invalide (DEVICE LOST/build-id/N insuffisant, voir crosscheck-ab.md)"]}' > "$OUT/verdict.json"
                exit 4
            fi
        else
            alarm "crosscheck apparié sauté: logs A/B absents ($A_LOG / $B_LOG)"
        fi ;;
esac
verdict=""
say "verdict compteurs precreate (inline ; voir $OUT/verdict.json)"
if python3 - "$OUT" "$ORDER" "$A_SRC" "$A_MD5" "$EXPECT_A_ID" "$A_OVERRIDE" <<'PYEOF' | tee "$OUT/verdict.md"
import json, os, sys
out, order = sys.argv[1], sys.argv[2]
a_src, a_md5, expect_a, a_ovr = sys.argv[3:7]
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
# queue par image : somme des compteurs par bloc (>50ms) / flips de fenêtre
def blk_share(rows):
    n = sum(iv(r, "blk_ge50") for r in rows); t = sum(iv(r, "hist_total") for r in rows)
    return (100.0 * n / t) if t else None
a_blk, b_blk = blk_share(A), blk_share(B)
lost = any(iv(r, "device_lost") > 0 for r in A + B)
if lost:
    verdict = "invalide"; reasons.append("DEVICE LOST present — invalide")
elif reasons:
    verdict = "rejete"
elif (a_blk is not None and b_blk is not None and a_blk > 0
      and b_blk <= 0.70 * a_blk):
    verdict = "gain prouve"
    reasons.append("taux >=50 ms (somme blocs) A=%.2f %% -> B=%.2f %% (-%.1f %% relatif, seuil -30 %%)" % (a_blk, b_blk, 100.0 * (a_blk - b_blk) / a_blk))
elif a_blk == 0 and b_blk == 0:
    verdict = "neutre"
    reasons.append("taux >=50 ms 0 des deux cotes (somme blocs)")
elif b_hi < a_hi and b_max < a_max:
    verdict = "gain prouve"
    reasons.append("histogramme intervalles >=50 ms B=%.2f %% < A=%.2f %% et max B=%.1f < A=%.1f" % (b_hi, a_hi, b_max, a_max))
else:
    verdict = "neutre"
try:
    fair = json.load(open(os.path.join(out, "fair-verdict.json")))
except Exception:
    fair = {}
res = {"verdict": verdict, "reasons": reasons, "ordre": order,
       "bras_A": {"source": a_src, "md5": a_md5, "build_id_attendu": expect_a,
                  "override": a_ovr == "1"},
       "equite": fair.get("verdict", "?"), "alertes": fair.get("alerts", []),
       "A_hist_ge50_pct": round(a_hi, 2), "B_hist_ge50_pct": round(b_hi, 2),
       "A_hist_lt33_4_pct": round(a_lt, 2), "B_hist_lt33_4_pct": round(b_lt, 2),
       "A_blk_ge50_pct": round(a_blk, 2) if a_blk is not None else None,
       "B_blk_ge50_pct": round(b_blk, 2) if b_blk is not None else None,
       "A_max_frame_ms": a_max, "B_max_frame_ms": b_max, "A": A, "B": B}
json.dump(res, open(os.path.join(out, "verdict.json"), "w"), indent=2, ensure_ascii=False)
print("# Bras A : %s (md5 %s, build-id attendu `%s`) — restauration toujours c36ba73b" % (a_src, a_md5, expect_a))
print("# Verdict compteurs : **%s** (ordre %s, équité %s)" % (verdict, order, res.get("equite", "?")))
print("- histogramme >=50 ms : B %.2f %% (A %.2f %%) ; <33,4 ms : B %.2f %% (A %.2f %%)" % (b_hi, a_hi, b_lt, a_lt))
print("- somme blocs >=50 ms (%% des flips) : B %s (A %s)" % (
    ("%.2f" % b_blk) if b_blk is not None else "n/a",
    ("%.2f" % a_blk) if a_blk is not None else "n/a"))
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
# ---- annexe variance de boot (FAIR_ALLOW_SAME_ID=1) -------------------------
# En plus du verdict normal : A1 vs A2, B1 vs B2, A poolé vs B poolé sur
# gap moyen, % >=3 vb, % >=4 vb ; INVALIDE si |A1-A2| > 5 pts sur >=3 vb.
# Sources : frames.bin GFRM1 par manche (gap moyen, vb = round(gap/16,6667),
# source estimée) ; repli hist_total/hist_ge50 de precreate-extract. INVALIDE
# signalé dans le journal, verdict.json et sortie 4 (session instable).
aa_same_id_invalide=0
if [ "$FAIR_ALLOW_SAME_ID" = 1 ]; then
    say "MODE A/A (même build-id autorisé) — variance de boot"
    if python3 - "$OUT" <<'PYEOF' | tee "$OUT/aa-same-id.md"
import json, math, os, struct, sys
out = sys.argv[1]
VB_MS = 1000.0 / 60.0
def rd_labels(labels):
    res = {}
    for lab in labels:
        d = os.path.join(out, lab)
        if not os.path.isdir(d): continue
        rec = {"label": lab}
        p = os.path.join(d, "frames.bin")
        vals = []
        try:
            data = open(p, "rb").read()
            if data[:5] == b"GFRM1" and len(data) > 88:
                body = data[8:]
                rec_sz = struct.Struct("<d12f6I").size
                n = len(body) // rec_sz
                for i in range(n):
                    g = struct.unpack_from("<d12f6I", body, i * rec_sz)[1]
                    if g == g and g != float("inf") and g >= 0: vals.append(float(g))
        except Exception:
            pass
        if vals:
            rec["gap_values"] = vals
            rec["gap_mean_ms"] = sum(vals) / len(vals)
            rec["vb_n"] = len(vals)
            rec["vb_ge3_n"] = sum(1 for g in vals if int(round(g / VB_MS)) >= 3)
            rec["vb_ge4_n"] = sum(1 for g in vals if int(round(g / VB_MS)) >= 4)
            rec["gap_source"] = "frames.bin (vb estimé round(gap/16,6667))"
        else:
            pe = {}
            try:
                for l in open(os.path.join(d, "precreate-extract.txt")):
                    if "=" in l:
                        k, v = l.strip().split("=", 1)
                        pe[k] = v
            except Exception:
                pass
            def _i(k):
                try: return int(float(pe.get(k, 0) or 0))
                except Exception: return 0
            tot = _i("hist_total")
            rec["gap_source"] = "precreate-extract (repli, gap moyen n/a)"
            rec["gap_mean_ms"] = None
            rec["vb_n"] = tot
            rec["vb_ge3_n"] = _i("hist_ge50")
            rec["vb_ge4_n"] = None
        res[lab] = rec
    return res
legs = rd_labels(["A1", "A2", "B1", "B2"])
def pct_pt(k, n):
    return None if (k is None or not n) else 100.0 * k / n
def gap_pool(labs):
    vals = []
    for lab in labs:
        r = legs.get(lab)
        if r and r.get("gap_values"): vals.extend(r["gap_values"])
    return (sum(vals) / len(vals)) if vals else None
def vb_pool(labs, key):
    n = sum(legs[l]["vb_n"] for l in labs if l in legs and legs[l].get("vb_n") is not None)
    k = sum(legs[l][key] for l in labs if l in legs and legs[l].get(key) is not None)
    return (k, n, pct_pt(k, n) if n else None)
def stats(lab):
    r = legs.get(lab, {"label": lab})
    n = r.get("vb_n") or 0
    return {"gap_mean_ms": r.get("gap_mean_ms"),
            "ge3_pct": pct_pt(r.get("vb_ge3_n"), n) if n else (r.get("vb_ge3_n") is not None and pct_pt(r.get("vb_ge3_n"), n)),
            "ge4_pct": pct_pt(r.get("vb_ge4_n"), n) if r.get("vb_ge4_n") is not None else None,
            "n": n, "ge3_n": r.get("vb_ge3_n"), "ge4_n": r.get("vb_ge4_n"),
            "gap_source": r.get("gap_source", "absent")}
def cmp_pair(x, y):
    return {"gap_mean_ms_a": x["gap_mean_ms"], "gap_mean_ms_b": y["gap_mean_ms"],
            "gap_mean_delta_ms": (None if x["gap_mean_ms"] is None or y["gap_mean_ms"] is None else y["gap_mean_ms"] - x["gap_mean_ms"]),
            "ge3_pct_a": x["ge3_pct"], "ge3_pct_b": y["ge3_pct"],
            "ge3_delta_pts": (None if x["ge3_pct"] is None or y["ge3_pct"] is None else y["ge3_pct"] - x["ge3_pct"]),
            "ge4_pct_a": x["ge4_pct"], "ge4_pct_b": y["ge4_pct"],
            "ge4_delta_pts": (None if x["ge4_pct"] is None or y["ge4_pct"] is None else y["ge4_pct"] - x["ge4_pct"])}
legs_s = {lab: stats(lab) for lab in ("A1", "A2", "B1", "B2")}
a1a2 = cmp_pair(legs_s["A1"], legs_s["A2"])
b1b2 = cmp_pair(legs_s["B1"], legs_s["B2"])
poolA_gap, poolB_gap = gap_pool(["A1", "A2"]), gap_pool(["B1", "B2"])
_, _, poolA_ge3 = vb_pool(["A1", "A2"], "vb_ge3_n")
_, _, poolB_ge3 = vb_pool(["B1", "B2"], "vb_ge3_n")
_, _, poolA_ge4 = vb_pool(["A1", "A2"], "vb_ge4_n")
_, _, poolB_ge4 = vb_pool(["B1", "B2"], "vb_ge4_n")
pool = {"gap_mean_ms": {"A": poolA_gap, "B": poolB_gap,
                        "delta_ms": (None if poolA_gap is None or poolB_gap is None else poolB_gap - poolA_gap)},
        "ge3_pct": {"A": poolA_ge3, "B": poolB_ge3,
                    "delta_pts": (None if poolA_ge3 is None or poolB_ge3 is None else poolB_ge3 - poolA_ge3)},
        "ge4_pct": {"A": poolA_ge4, "B": poolB_ge4,
                    "delta_pts": (None if poolA_ge4 is None or poolB_ge4 is None else poolB_ge4 - poolA_ge4)}}
drift_pts = a1a2["ge3_delta_pts"]
invalide = drift_pts is not None and abs(drift_pts) > 5.0
res = {"mode": "MODE A/A (même build-id autorisé) — variance de boot",
       "verdict_annexe": "INVALIDE" if invalide else "comparable",
       "seuil_pts_ge3": 5.0, "legs": legs_s,
       "A1_vs_A2": a1a2, "B1_vs_B2": b1b2, "pool": pool,
       "drift_ge3_pts": drift_pts,
       "sources": {lab: legs_s[lab]["gap_source"] for lab in legs_s}}
json.dump(res, open(os.path.join(out, "aa-same-id.json"), "w"), indent=2, ensure_ascii=False)
try:
    v = json.load(open(os.path.join(out, "verdict.json")))
    v["aa_same_id"] = {"mode": res["mode"], "verdict_annexe": res["verdict_annexe"],
                       "A1_vs_A2": a1a2, "B1_vs_B2": b1b2, "pool": pool,
                       "drift_ge3_pts": drift_pts}
    json.dump(v, open(os.path.join(out, "verdict.json"), "w"), indent=2, ensure_ascii=False)
except Exception:
    pass
def f(v, n=2):
    return "n/a" if v is None else ("%%.%df" % n) % v
print("# MODE A/A (même build-id autorisé) — variance de boot")
print("# Annexe variance : **%s** (seuil |A1-A2| > 5 pts sur ≥3 vb, écart = %s pts)" % (
    res["verdict_annexe"], f(drift_pts, 1)))
for lab in ("A1", "A2", "B1", "B2"):
    s = legs_s[lab]
    print("- %s : gap moyen %s ms, ≥3 vb %s %%, ≥4 vb %s %% (n=%s, source %s)" % (
        lab, f(s["gap_mean_ms"], 2), f(s["ge3_pct"], 1), f(s["ge4_pct"], 1), s["n"] or "?", s["gap_source"]))
print("- A1 vs A2 : gap %s ms, ≥3 vb %s pts, ≥4 vb %s pts" % (
    f(a1a2["gap_mean_delta_ms"], 2), f(a1a2["ge3_delta_pts"], 1), f(a1a2["ge4_delta_pts"], 1)))
print("- B1 vs B2 : gap %s ms, ≥3 vb %s pts, ≥4 vb %s pts" % (
    f(b1b2["gap_mean_delta_ms"], 2), f(b1b2["ge3_delta_pts"], 1), f(b1b2["ge4_delta_pts"], 1)))
print("- A poolé vs B poolé : gap %s vs %s ms (Δ %s), ≥3 vb %s vs %s %% (Δ %s pts), ≥4 vb %s vs %s %% (Δ %s pts)" % (
    f(poolA_gap, 2), f(poolB_gap, 2), f(pool["gap_mean_ms"]["delta_ms"], 2),
    f(poolA_ge3, 1), f(poolB_ge3, 1), f(pool["ge3_pct"]["delta_pts"], 1),
    f(poolA_ge4, 1), f(poolB_ge4, 1), f(pool["ge4_pct"]["delta_pts"], 1)))
PYEOF
    then
        [ -r "$OUT/aa-same-id.json" ] && aa_same_id_invalide=$(python3 -c 'import json,sys; print(1 if json.load(open(sys.argv[1])).get("verdict_annexe")=="INVALIDE" else 0)' "$OUT/aa-same-id.json" 2>/dev/null || echo 0)
        if [ "$aa_same_id_invalide" = 1 ]; then
            RESULT="verdict=INVALIDE variance-boot id_a=$id_a id_b=$id_b ordre=$ORDER"
            say "MODE A/A (même build-id autorisé) — variance de boot : INVALIDE (|A1-A2| > 5 pts sur ≥3 vb, voir $OUT/aa-same-id.md)"
        else
            say "MODE A/A (même build-id autorisé) — variance de boot : annexe variance comparable (voir $OUT/aa-same-id.md)"
        fi
    else
        alarm "annexe variance de boot (MODE A/A même build-id) a échoué — voir $OUT/aa-same-id.md"
    fi
fi
xbox_immutable_check verdict
if [ "$aa_same_id_invalide" = 1 ]; then
    exit 4
fi
case "$verdict" in
    "gain prouve"|neutre|perte) exit 0 ;;
    rejete) exit 0 ;;
    *) exit 4 ;;
esac
