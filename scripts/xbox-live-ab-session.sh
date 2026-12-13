#!/usr/bin/env bash
# UNE session console Live A/B en phases (un seul démarrage, protocole
# docs/perf/LIVE-AB-PROTOCOL.md) : DLL `*-live` déployée, caméra fixe
# (vpad.txt vide après la nav, aucune entrée ensuite), sentinelle
# LocalState déposée/retirée dans le MÊME démarrage selon --phases
# (défaut ABA : off 60 s → on 60 s → off 60 s ; ABAB : off,on,off,on).
# La DLL relit la sentinelle toutes les 60 frames (latence ≤60 frames
# ≈2 s) et logue chaque bascule `live: mode=on|off` (preuve de
# régime). Modèle : xbox-frametimeline-session.sh (verrou flock fd9,
# garde de tour, garde append-only, portail, md5 en flux,
# restauration c36ba73b, trap EXIT) — réduit à la mesure live :
# un démarrage, phases ordonnées, budget 600 s (900 max).
#
# Anti-flou sentinelle : elle est créée DANS LocalState par le
# partage du portail (même mécanisme que vpad.txt : put_file path=
# %5CLocalState, relecture GET), jamais en local seulement. La
# session relit sa présence après chaque dépôt (contenu « 1 ») et
# après chaque retrait (absente ou contenu ≠ « 1 ») ; un miroir
# local optionnel (LIVE_LOCALSTATE_DIR) n'est qu'un journal de bord,
# jamais la preuve. Nom/patch (défaut déduit du build-id local, --sentinel force) :
# texmemo2-live → texmemo_off, ringbatch-live → ringbatch_off,
# pollless-live → pollchunk_off, unifone-live → unifone_off,
# putspin-live → putspin_off. Avant déploiement le binaire local est
# vérifié : chaîne sentinelle ET chaîne `live:` doivent être présentes
# (sinon exit 2).
# Fenêtres par image : bornées par les lignes `live:` (±5 s aux
# bascules), jamais par la ligne d'amorçage ; première phase ancrée au
# dépôt fixe (fixe-anchor.txt écrit avant lancement). Si les phases off
# dérivent >2 % entre elles (moyenne ms/image), la première off est
# rejetée (chauffe) et la comparaison on/off exclut cette phase ;
# sinon toutes les phases off contre toutes les phases on.
# Validation refuse (code 4) : séquence live ≠ phases attendues,
# ancre absente, phase <300 images, DEVICE LOST, build-id inattendu.
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR. Ne
#   construit rien : la DLL *-live doit déjà exister.
#
# Usage :
#   xbox-live-ab-session.sh [--dry-run] [--validate-only DIR] [--presentmode]
#                           [--sentinel <nom>] [--phases <liste>]
#                           [source] [tag]
#   source : lien signé http(s), smb:_candidates/gta/<id>-live.dll
#            (LIVE_MD5 requis), ou DLL locale durable (md5/taille
#            calculés ; chaînes sentinelle + `live:` exigées sinon exit 2).
#            Omis : premier artifacts/xbox/*-live*.dll trouvé.
#   --sentinel <nom> : sentinelle LocalState (défaut : déduit du build-id
#            de la source : texmemo2-live→texmemo_off,
#            ringbatch-live→ringbatch_off, pollless-live→pollchunk_off,
#            unifone-live→unifone_off, putspin-live→putspin_off ;
#            inconnu → texmemo_off).
#   --phases off:60,on:60,off:60[,on:60] : phases ordonnées du démarrage
#            (défaut ABA off:60,on:60,off:60). Chaque phase : mode on|off
#            et durée ≥10 s (conseillé 60 s) ; alternance stricte on/off
#            exigée,-au moins une phase off et une phase on, total
#            ≤ BUDGET-NAV-180 s. Phases invalides → exit 2 avant contact.
#   --dry-run : pré-contrôles seuls, AUCUN contact console/SMB.
#   --presentmode (désactivé par défaut, gta-unif uniquement) : déploie/restaure la coquille présentmode (fa0ce0c4…) après préflight officiel ; tout autre partage refusé (jamais lego-unif ni local.privategrove.shell).
#   --validate-only DIR : rejoue la validation sur un dossier
#            récupéré (ps3base.log, fixe-anchor.txt, captures,
#            live-phases.txt si phases non défaut),
#            aucun contact ; écrit validation.txt, verdict.json,
#            live-report.md, phase-N-<mode>.log, segments.json.
# Options (variables d'environnement) :
#   LIVE_MD5=<32 hex, requis si lien/smb> LIVE_SIZE=<octets, optionnel>
#   LIVE_SENTINEL=texmemo_off|ringbatch_off|pollchunk_off|unifone_off|putspin_off
#       (défaut : déduit de la source ; --sentinel prioritaire)
#   LIVE_LOCALSTATE_DIR=/root/Dev/ps3/xbox-live-ab-localstate (miroir local)
#   EXPECT_ID=<préfixe build-id attendu, optionnel : vide = présent exigé>
#   A_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll (md5/taille
#       c36ba73bee…/69076418 FIXES, validés contre le fichier)
#   NAV_SECONDS=180 NAV_STEP_SLEEP=12 REGIME_SECONDS=60 (durée des phases du défaut ABA)
#   LIVE_PHASES=off:60,on:60,off:60 (même valeur que --phases ; option prioritaire)
#   BUDGET=600 (plafond dur 900 s)
#   OUT=/root/Dev/ps3/xbox-proof/live-session[-tag]
#   BASE=https://192.168.100.6:11443  PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
#   AUMID=local.privategrove.unif_6w2t429x7kbpe!App
#   SMB_AUTH (défaut : /root/.config/xbox-smb-rw.auth passé en direct à smbclient -A)
# Sorties : $OUT/{session.log,prev-md5.txt,share-md5.txt,ps3base.log,
#               fixe-anchor.txt,live-sentinel.txt,live-phases.txt,
#               validation.txt,verdict.json,live-report.md,segments.json,
#               phase-1-off.log,...,t0.png,t-phase-1-off.png,...}
# Codes retour : 0 session ok + validation VALIDE ;
#   1 abort en cours (restauration tentée par le trap) ;
#   2 pré-contrôle refusé (rien touché, aucun contact si --dry-run) ;
#   3 restauration c36ba73b NON prouvée (alarme) ;
#   4 validation INVALIDE (séquence live, ancre, N, DEVICE LOST — à refaire).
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
LIVE_SRC_ARG=""
TAG=""
VALIDATE_ONLY=""
SENTINEL_ARG=""
PHASES_ARG="${LIVE_PHASES:-}"
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --presentmode) GROVE_PRESENTMODE=1 ;;
        --presentmode=*) GROVE_PRESENTMODE="${1#--presentmode=}" ;;
        --validate-only)   VALIDATE_ONLY="${2:?--validate-only attend un dossier}"; shift ;;
        --validate-only=*) VALIDATE_ONLY="${1#--validate-only=}" ;;
        --sentinel)        SENTINEL_ARG="${2:?--sentinel attend un nom}"; shift ;;
        --sentinel=*)      SENTINEL_ARG="${1#--sentinel=}" ;;
        --phases)          PHASES_ARG="${2:?--phases attend une liste off:60,on:60,off:60}"; shift ;;
        --phases=*)        PHASES_ARG="${1#--phases=}" ;;
        -h|--help)
            awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
            exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *)
            if [ -z "$LIVE_SRC_ARG" ]; then LIVE_SRC_ARG="$1"
            elif [ -z "$TAG" ]; then TAG="$1"
            else echo "arguments en trop: $1" >&2; exit 2; fi ;;
    esac
    shift
done
[ -z "$SENTINEL_ARG" ] || LIVE_SENTINEL="$SENTINEL_ARG"

# ---- phases : normalisation/validation paresseuse (exit 2 si invalide) --------
# PHASES_RAW = liste « mode:secondes » jointe par virgules (défaut ABA).
# PHASE_MODES / PHASE_SECS : tableaux bash des phases ; PHASE_COUNT, PHASE_TOTAL.
# Validation précoce : seuls les pré-contrôles (exit 2) et la session lisent
# ces valeurs ; --validate-only ne les valide pas (il relit live-phases.txt).
PHASES_RAW=""
PHASE_MODES=()
PHASE_SECS=()
PHASE_COUNT=0
PHASE_TOTAL=0
SENTINEL_SOURCE="--sentinel"
_phases_error() { echo "REFUS phases: $* (attendu: off:60,on:60,off:60 ou ABAB off:60,on:60,off:60,on:60)" >&2; exit 2; }
parse_phases() { # $1=liste brute -> pose PHASES_RAW/PHASE_MODES/PHASE_SECS ou exit 2
    local raw="${1:-off:60,on:60,off:60}" e mode secs prev="" has_off=0 has_on=0
    [ -n "$raw" ] || _phases_error "liste vide"
    [ "${raw#,}" != "$raw" ] && _phases_error "virgule initiale: $raw"
    [ "${raw%,}" != "$raw" ] && _phases_error "virgule finale: $raw"
    [[ "$raw" == *",,\x00"* ]] && _phases_error "phase vide: $raw"
    PHASES_RAW=""; PHASE_MODES=(); PHASE_SECS=()
    local IFS_backup=$IFS; IFS=','
    set -- $raw
    IFS=$IFS_backup
    [ $# -ge 2 ] || _phases_error "au moins 2 phases exigées (un off et un on) : $raw"
    [ $# -le 8 ] || _phases_error "au plus 8 phases : $raw"
    for e in "$@"; do
        [ -n "$e" ] || _phases_error "phase vide dans: $raw"
        case "$e" in *:*) : ;; *) _phases_error "phase sans « mode:secondes »: $e" ;; esac
        mode="${e%%:*}"; secs="${e#*:}"
        case "$mode" in on|off) : ;; *) _phases_error "mode invalide: '$mode' (on ou off attendu)" ;; esac
        case "$secs" in ''|*[!0-9]*) _phases_error "durée invalide: '$secs' dans $e" ;; esac
        [ "$secs" -ge 10 ] || _phases_error "durée <10 s dans $e (régime trop court pour 300 images)"
        [ "$secs" -le 300 ] || _phases_error "durée >300 s dans $e"
        [ "$mode" != "$prev" ] || _phases_error "phases consécutives identiques ($mode) : $raw"
        [ "$mode" = on ] && has_on=1 || has_off=1
        prev="$mode"
        PHASE_MODES+=("$mode"); PHASE_SECS+=("$secs")
        PHASES_RAW="${PHASES_RAW:+$PHASES_RAW,}$mode:$secs"
    done
    [ "$has_off" = 1 ] && [ "$has_on" = 1 ] || _phases_error "il faut au moins une phase off et une phase on : $raw"
    PHASE_COUNT=${#PHASE_MODES[@]}
    PHASE_TOTAL=0
    for secs in "${PHASE_SECS[@]}"; do PHASE_TOTAL=$(( PHASE_TOTAL + secs )); done
}
parse_phases "${PHASES_ARG:-off:${REGIME_SECONDS:-60},on:${REGIME_SECONDS:-60},off:${REGIME_SECONDS:-60}}"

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
OUT="${OUT:-/root/Dev/ps3/xbox-proof/live-session${TAG:+-$TAG}}"
AGENT="live-ab${TAG:+:$TAG}"
# Miroir local de la sentinelle : journal de bord lisible hors console,
# JAMAIS la preuve (la preuve est LocalState, relue par le portail).
LIVE_LOCALSTATE_DIR="${LIVE_LOCALSTATE_DIR:-/root/Dev/ps3/xbox-live-ab-localstate}"
NAV_SECONDS="${NAV_SECONDS:-180}"
NAV_STEP_SLEEP="${NAV_STEP_SLEEP:-12}"
BUDGET="${BUDGET:-600}"   # plafond dur : >900 refusé au pré-contrôle
REGIME_SECONDS="${REGIME_SECONDS:-60}"   # durée des phases du défaut ABA
DEADLINE=0
SENTINEL_LOCAL=0

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
LIVE_DLL_DEFAULT=""
for cand in /root/Dev/ps3/artifacts/xbox/*texmemo2-live*.dll \
            /root/Dev/ps3/artifacts/xbox/*ringbatch-live*.dll \
            /root/Dev/ps3/artifacts/xbox/*-live*.dll; do
    [ -r "$cand" ] && { LIVE_DLL_DEFAULT="$cand"; break; }
done
LIVE_SRC="${LIVE_SRC_ARG:-${LIVE_DLL:-$LIVE_DLL_DEFAULT}}"
LIVE_MD5="${LIVE_MD5-}"
LIVE_SIZE="${LIVE_SIZE-}"
EXPECT_ID="${EXPECT_ID:-}"   # vide = build-id présent exigé, valeur libre

# ---- sentinelle : nom déduit du build-id de la source -------------------------
# --sentinel a déjà posé LIVE_SENTINEL (prioritaire) ; sinon déduction sur le
# nom de la source (build-id-*-live.dll) ; inconnu → texmemo_off.
if [ -z "${LIVE_SENTINEL:-}" ]; then
    case "${LIVE_SRC:-}" in
        *texmemo2-live*|*texmemo*)       LIVE_SENTINEL=texmemo_off ;;
        *ringbatch-live*|*ringbatch*)    LIVE_SENTINEL=ringbatch_off ;;
        *pollless-live*|*pollless*)      LIVE_SENTINEL=pollchunk_off ;;
        *unifone-live*|*unifone*)        LIVE_SENTINEL=unifone_off ;;
        *putspin-live*|*putspin*)        LIVE_SENTINEL=putspin_off ;;
        *)                                LIVE_SENTINEL=texmemo_off ;;
    esac
    SENTINEL_SOURCE="déduit de la source"
fi

# ---- extraction des régimes live (aucun contact) -------------------------------
# $1=log $2=dossier $3=liste de phases (« off:60,on:60,off:60[,on:60] »)
# -> écrit phase-1-off.log, phase-2-on.log, ... + segments.json (fenêtres
# bornées par les lignes `live:`, jamais par l'amorçage). Fenêtres
# resserrées de 5 s aux bascules (latence ≤60 frames) : phase i =
# [t_i+5, t_{i+1}-5) bornée par les bascules observées ; première phase
# ancrée au dépôt fixe [t_1-R_1+5, t_1-5) borné par l'amorçage et le
# début des flips (R surestimé → borne [amorçage, t_1-5) plutôt que vide).
live_extract() {
    local log="$1" dir="$2" phases="${3:-off:60,on:60,off:60}"
    python3 - "$log" "$dir" "$phases" <<'PY'
import json, os, re, sys
logp, outdir, phases_raw = sys.argv[1], sys.argv[2], sys.argv[3]
spec = []
for e in phases_raw.split(","):
    e = e.strip()
    if ":" in e:
        m, sec = e.split(":", 1)
        try:
            spec.append((m.strip().lower(), float(sec)))
        except ValueError:
            pass
if not spec:
    spec = [("off", 60.0), ("on", 60.0), ("off", 60.0)]
try:
    lines = open(logp, encoding="utf-8", errors="replace").read().splitlines()
except Exception:
    lines = []
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
def num(pat, l):
    m = re.search(pat, l)
    return float(m.group(1)) if m else None
RE_LIVE = re.compile(r"live:\s*mode=(on|off)\b", re.I)
RE_SAVED = re.compile(r"\bsaved=(\d+)", re.I)
RE_EMITTED = re.compile(r"\bemitted=(\d+)", re.I)
RE_FLIP = re.compile(r"\brsx:\s*flip\s+(\d+)\b", re.I)
RE_WORST = re.compile(r"\bworst\s+([0-9]+(?:\.[0-9]+)?)\s*ms\b", re.I)
RE_GE50 = re.compile(r">50ms\s+(\d+)", re.I)
RE_GE100 = re.compile(r">100ms\s+(\d+)", re.I)
RE_CNTR = re.compile(r"counters:\s*draws\s+(\d+).*?\bframe\s+(\d+)", re.I)
events = []   # (t, mode, frame, saved, emitted)
for l in lines:
    if "live:" in l:
        m = RE_LIVE.search(l)
        t = t_of(l)
        if m and t is not None:
            fr = num(r"frame=(\d+)", l)
            sv = RE_SAVED.search(l)
            em = RE_EMITTED.search(l)
            events.append((t, m.group(1).lower(),
                           int(fr) if fr is not None else None,
                           int(sv.group(1)) if sv else None,
                           int(em.group(1)) if em else None))
flips = []    # (t, compteur, worst_ms|None, bloc_ge50|None, bloc_ge100|None)
for l in lines:
    m = RE_FLIP.search(l)
    t = t_of(l)
    if m and t is not None:
        w = RE_WORST.search(l)
        g50 = RE_GE50.search(l)
        g100 = RE_GE100.search(l)
        flips.append((t, int(m.group(1)),
                      float(w.group(1)) if w else None,
                      int(g50.group(1)) if g50 else None,
                      int(g100.group(1)) if g100 else None))
counters = []
for l in lines:
    m = RE_CNTR.search(l)
    t = t_of(l)
    if m and t is not None:
        counters.append((t, int(m.group(1)), int(m.group(2))))
last_t = flips[-1][0] if flips else None
if last_t is None:
    ts = [t_of(l) for l in lines]
    ts = [t for t in ts if t is not None]
    last_t = ts[-1] if ts else None
# amorçage : premier « off » (état initial, sentinelle présente dès le boot).
# La DLL logue « mode=off » à frame 0/60 au boot (état initial avant même
# la première bascule programmée) : ce premier off n'est une bascule que
# si la phase 1 attendue est « off » ET qu'il existe une bascule « on »
# ensuite — ambigu avec une phase 1 off réelle. Règle déterministe :
# si le compte d'événements utile (sans le premier) égale exactement le
# nombre de phases attendues, on retire l'amorçage ; sinon on garde tout
# (phase 1 off = premier événement, amorçage confondu avec elle).
ev_modes = [e[1] for e in events]
useful = events
exp_modes = [m for m, _s in spec]
if len(events) == len(spec) + 1 and ev_modes[0] == "off" and ev_modes[1:] == exp_modes:
    useful = events[1:]
elif len(events) >= 2 and ev_modes[0] == "off" and ev_modes[1] == "on" and len(spec) == len(events) - 1:
    useful = events[1:]
# borne basse de la phase 1 : amorçage (ou premier flip), jamais l'ancre.
t_seed = events[0][0] if events else None
# bascules : t de la i-ième phase utile (mode confirmé au log).
starts = [e[0] for e in useful]
def inwin(t, w):
    return w is not None and t is not None and w[0] is not None and w[1] is not None and w[0] <= t <= w[1]
win = {}
for i, (mode, sec) in enumerate(spec):
    name = "phase-%d-%s" % (i + 1, mode)
    if i >= len(starts):
        win[name] = None
        continue
    t_start = starts[i]
    if i == 0:
        lo = t_start - sec + 5.0
        if t_seed is not None:
            lo = max(lo, t_seed)
        if flips:
            lo = max(lo, min(t for t, _c, *_r in flips))
        hi = t_start - 5.0
        # amorçage confondu avec la phase 1 off : la « bascule » est le
        # premier événement (boot), la fenêtre utile commence aux flips
        # et se termine à la bascule suivante (starts[1]) si elle existe.
        if t_seed is not None and abs(t_start - t_seed) < 1e-9 and len(starts) > 1:
            lo = min(t for t, _c, *_r in flips) if flips else lo
            hi = starts[1] - 5.0
    else:
        lo = t_start + 5.0
        hi = (starts[i + 1] - 5.0) if i + 1 < len(starts) else last_t
    # bornes croisées : fenêtre jamais vide ni inversée
    if hi is not None and lo is not None and lo > hi:
        lo, hi = min(lo, hi), max(lo, hi)
    win[name] = [lo, hi]
def regime_stats(w):
    inside = [(t, c) for t, c, *_r in flips if inwin(t, w)]
    intervals = []
    prev_t = None
    for idx, (t, c, *_r) in enumerate(flips):
        if prev_t is not None and inwin(t, w):
            pt, pc = flips[idx - 1][0], flips[idx - 1][1]
            dt, dc = t - pt, c - pc
            if dc > 0 and dt > 0:
                intervals.append(dt / dc * 1000.0)
        prev_t = t
    intervals.sort()
    def pct(q):
        if not intervals:
            return None
        k = min(len(intervals) - 1, max(0, int(q * len(intervals) + 0.5)))
        return round(intervals[k], 3)
    n = len(intervals)
    mean = round(sum(intervals) / n, 3) if n else None
    fdelta = (inside[-1][1] - inside[0][1]) if len(inside) >= 2 else 0
    # compteurs par blocs ≥50/>100 ms : champs par bloc (60 flips), JAMAIS
    # cumulatifs — somme simple des blocs dans la fenêtre (xbox-metrics.py).
    blocks = [(t, g50, g100) for t, _c, _w, g50, g100 in flips if inwin(t, w) and (g50 is not None or g100 is not None)]
    ge50_c = sum(g50 or 0 for _t, g50, _g in blocks) if blocks else None
    ge100_c = sum(g100 or 0 for _t, _g, g100 in blocks) if blocks else None
    ge50_p = round(100.0 * ge50_c / fdelta, 3) if (ge50_c is not None and fdelta) else None
    ge100_p = round(100.0 * ge100_c / fdelta, 3) if (ge100_c is not None and fdelta) else None
    worsts = [wv for t, _c, wv, _g, _h in flips if inwin(t, w) and wv is not None]
    before = [c for c in counters if w is not None and c[0] < w[0]]
    cin = [c for c in counters if inwin(c[0], w)]
    ddraws = None
    if cin:
        base = before[-1] if before else cin[0]
        ddraws = cin[-1][1] - base[1]
    return {"n_intervals": n, "flips_delta": fdelta,
            "mean_ms": mean, "median_ms": pct(0.50), "p50_ms": pct(0.50),
            "p95_ms": pct(0.95), "p99_ms": pct(0.99),
            "max_ms": round(max(intervals), 3) if intervals else None,
            "worst_block_ms": round(max(worsts), 3) if worsts else None,
            "ge50_count": ge50_c, "ge50_pct": ge50_p,
            "ge100_count": ge100_c, "ge100_pct": ge100_p,
            "draws_delta": ddraws, "window": w}
names = ["phase-%d-%s" % (i + 1, m) for i, (m, _s) in enumerate(spec)]
stats = {nm: regime_stats(win.get(nm)) for nm in names}
for nm in names:
    w = win.get(nm)
    dest = os.path.join(outdir, nm + ".log")
    if w is None:
        open(dest, "w").close()
        continue
    with open(dest, "w") as f:
        for l in lines:
            if inwin(t_of(l), w):
                f.write(l + "\n")
def pooled_intervals(mode_names):
    vals = []
    for nm in mode_names:
        w = win.get(nm)
        for idx, (t, c, *_r) in enumerate(flips):
            if idx == 0 or not inwin(t, w):
                continue
            pt, pc = flips[idx - 1][0], flips[idx - 1][1]
            dt, dc = t - pt, c - pc
            if dc > 0 and dt > 0:
                vals.append(dt / dc * 1000.0)
    return vals
off_names = [nm for nm, (m, _s) in zip(names, spec) if m == "off"]
on_names = [nm for nm, (m, _s) in zip(names, spec) if m == "on"]
off_means = [stats[nm]["mean_ms"] for nm in off_names if stats[nm]["mean_ms"] is not None]
# chauffe : la première phase off dérive >2 % des phases off suivantes
rejected = []
if len(off_means) >= 2 and off_means[0] is not None and off_means[1]:
    drift = round(abs(off_means[1] - off_means[0]) / abs(off_means[1]) * 100.0, 3)
    if drift > 2.0:
        rejected = [off_names[0]]
else:
    drift = None
off_used = [nm for nm in off_names if nm not in rejected] or off_names
def mean_of(vals):
    return round(sum(vals) / len(vals), 3) if vals else None
off_vals = pooled_intervals(off_used)
on_vals = pooled_intervals(on_names)
off_mean = mean_of(off_vals)
on_mean = mean_of(on_vals)
delta = None
if off_mean and on_mean is not None:
    delta = round((on_mean - off_mean) / off_mean * 100.0, 3)
# ≥50 ms agrégé (somme des blocs on vs off, % = somme/flips de la fenêtre)
def agg_ge50(mode_names):
    tot = 0; ok = False; fd = 0
    for nm in mode_names:
        st = stats[nm]
        if st.get("ge50_count") is not None:
            tot += st["ge50_count"]; ok = True
        fd += st.get("flips_delta") or 0
    return (tot if ok else None), (round(100.0 * tot / fd, 3) if (ok and fd) else None)
off_ge50, off_ge50p = agg_ge50(off_used)
on_ge50, on_ge50p = agg_ge50(on_names)
anchor = None
try:
    anchor = float(open(os.path.join(outdir, "fixe-anchor.txt")).read().strip().splitlines()[0])
except Exception:
    anchor = None
seg = {"anchor_wall": anchor, "phases_raw": phases_raw,
       "phases": [{"index": i + 1, "mode": m, "seconds": s, "name": nm,
                   "start_t": starts[i] if i < len(starts) else None}
                  for i, ((m, s), nm) in enumerate(zip(spec, names))],
       "live_events": [{"t": t, "mode": m, "frame": fr, "saved": sv, "emitted": em}
                       for t, m, fr, sv, em in events],
       "windows": win, "per_regime": stats,
       "drift_off_pct": drift, "off_rejected_chauffe": rejected,
       "comparison": {"off_phases": off_used,
                      "off_rejected_chauffe": rejected,
                      "off_mean_ms": off_mean, "on_mean_ms": on_mean,
                      "delta_on_vs_off_pct": delta,
                      "off_ge50_count": off_ge50, "off_ge50_pct": off_ge50p,
                      "on_ge50_count": on_ge50, "on_ge50_pct": on_ge50p}}
with open(os.path.join(outdir, "segments.json"), "w") as f:
    json.dump(seg, f, indent=1, sort_keys=True)
PY
}

# ---- validation post-session (définie tôt : --validate-only l'appelle seul) ----
# $1=dossier récupéré $2=phases (défaut off:60,on:60,off:60) -> 0 VALIDE,
# 4 INVALIDE ; écrit validation.txt, verdict.json, live-report.md.
# Aucun contact console/SMB ici.
validate_live() {
    local dir="$1"
    local phases="${2:-off:60,on:60,off:60}"
    local seg_ok=0
    if [ -s "$dir/ps3base.log" ]; then
        live_extract "$dir/ps3base.log" "$dir" "$phases" >/dev/null 2>&1 || true
        [ -s "$dir/segments.json" ] && seg_ok=1
    fi
    python3 - "$dir" "$EXPECT_ID" "$LIVE_SENTINEL" "$seg_ok" "$phases" <<'PY'
import json, os, re, sys
d, expect_id, sentinel, seg_ok, phases_raw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4] == "1", sys.argv[5]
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
chk("aucun DEVICE LOST", "DEVICE LOST" not in log, "")
seg = {}
if seg_ok:
    try:
        seg = json.load(open(os.path.join(d, "segments.json"), encoding="utf-8"))
    except Exception:
        seg = {}
# phases attendues (depuis segments.json si présent, sinon l'argument)
phases = seg.get("phases") or []
expected_modes = [p.get("mode") for p in phases]
if not expected_modes:
    for e in (phases_raw or "off:60,on:60,off:60").split(","):
        e = e.strip()
        if ":" in e:
            expected_modes.append(e.split(":", 1)[0].strip().lower())
ev = [e.get("mode") for e in seg.get("live_events") or []]
# amorçage : même règle que l'extraction (retrait seulement si le compte
# colle exactement aux phases attendues).
clean = ev
if len(ev) == len(expected_modes) + 1 and ev and ev[0] == "off" and ev[1:] == expected_modes:
    clean = ev[1:]
# séquence stricte : chaque phase a sa bascule loguée ; une séquence
# tronquée (bascule finale absente à l'arrêt) reste invalide via le
# contrôle N ci-dessous (phase terminale sans fenêtre → 0 image).
seq_ok = (clean == expected_modes)
chk("séquence live == phases attendues (%s)" % ("→".join(expected_modes) or "?"), seq_ok,
    "événements=%s attendus=%s" % (",".join(ev) if ev else "aucun", ",".join(expected_modes)))
anchor_path = os.path.join(d, "fixe-anchor.txt")
anchor_ok = False
try:
    float(open(anchor_path).read().strip().splitlines()[0]); anchor_ok = True
except Exception:
    anchor_ok = False
chk("ancre dépôt fixe présente (fixe-anchor.txt)", anchor_ok,
    anchor_path if not anchor_ok else "dépôt sentinelle+vpad vide horodaté")
per = seg.get("per_regime") or {}
names = [p.get("name") for p in phases if p.get("name")] or list(per.keys())
for nm in names:
    st = per.get(nm) or {}
    chk("%s ≥300 images" % nm, (st.get("flips_delta") or 0) >= 300,
        "flips_delta=%s" % (st.get("flips_delta") if st else "segment absent"))
caps = []
for p in phases:
    fn = "t-%s.png" % (p.get("name") or "")
    if os.path.exists(os.path.join(d, fn)) and os.path.getsize(os.path.join(d, fn)) > 0:
        caps.append(fn)
if os.path.exists(os.path.join(d, "t0.png")) and os.path.getsize(os.path.join(d, "t0.png")) > 0:
    caps.append("t0.png")
need = max(1, len(phases))
chk("captures frontières caméra fixe (%d/%d)" % (len(caps), need + 1), len(caps) >= need,
    "%d captures présentes" % len(caps))
comp = seg.get("comparison") or {}
chk("distribution par image calculable (off vs on)",
    comp.get("off_mean_ms") is not None and comp.get("on_mean_ms") is not None,
    "off=%s on=%s" % (comp.get("off_mean_ms"), comp.get("on_mean_ms")))
warns = []
rej = seg.get("off_rejected_chauffe") or []
if rej:
    warns.append("phase(s) off rejetée(s) (chauffe) : %s — dérive=%s %% > 2 %%" % (",".join(rej), seg.get("drift_off_pct")))
invalide = [k for k, v in checks.items() if not v["ok"]]
verdict = "valide" if not invalide else "invalide"
with open(os.path.join(d, "validation.txt"), "w") as f:
    for k, v in checks.items():
        f.write("%s %s %s\n" % ("PASS" if v["ok"] else "FAIL", k, v["detail"]))
    for w in warns:
        f.write("WARN %s\n" % w)
    f.write("validation: %s\n" % verdict)
with open(os.path.join(d, "verdict.json"), "w") as f:
    json.dump({"validation": verdict, "checks": checks, "warnings": warns,
               "segments": {"live_events": seg.get("live_events"), "windows": seg.get("windows"),
                            "phases": phases, "phases_raw": seg.get("phases_raw"),
                            "per_regime": per, "drift_off_pct": seg.get("drift_off_pct"),
                            "off_rejected_chauffe": rej,
                            "comparison": comp}}, f, indent=1, sort_keys=True)
# rapport humain : tableau par phase + comparaison on/off
def g(st, k):
    if not st:
        return "n/a"
    v = st.get(k)
    return "n/a" if v is None else str(v)
def row(p):
    nm = p.get("name") or "?"
    st = per.get(nm) or {}
    rej_mark = " ✕" if nm in rej else ""
    return "| %s%s | %s | %s | %s | %s | %s | %s | %s (%s%%) | %s (%s%%) | %s |" % (
        nm, rej_mark, p.get("mode"), g(st, "flips_delta"), g(st, "mean_ms"),
        g(st, "p50_ms"), g(st, "p95_ms"), g(st, "p99_ms"),
        g(st, "ge50_count"), g(st, "ge50_pct"), g(st, "ge100_count"), g(st, "ge100_pct"),
        g(st, "draws_delta"))
with open(os.path.join(d, "live-report.md"), "w") as f:
    f.write("# Live A/B — rapport (%s)\n\n" % verdict)
    f.write("- sentinelle : `LocalState\\%s` (présence = off, absence = on ; relecture ≤60 frames)\n" % (sentinel or "?"))
    f.write("- phases : `%s`\n" % (seg.get("phases_raw") or phases_raw))
    f.write("- événements live : `%s`\n" % (", ".join("%s@%.2fs" % (e.get("mode"), e.get("t") or 0) for e in (seg.get("live_events") or [])) or "aucun"))
    drift = seg.get("drift_off_pct")
    f.write("- dérive off : %s %% %s\n" % (drift, "(phase off rejetée, chauffe)" if rej else ""))
    f.write("\n| phase | mode | flips | moy ms | p50 ms | p95 ms | p99 ms | ≥50ms (blocs) | >100ms (blocs) | draws |\n|---|---|---|---|---|---|---|---|---|---|\n")
    for p in phases:
        f.write(row(p) + "\n")
    f.write("\nComparaison : off (%s) = %s ms, on = %s ms, Δ on vs off = %s %%.\n"
            % (",".join(comp.get("off_phases") or []), comp.get("off_mean_ms"), comp.get("on_mean_ms"), comp.get("delta_on_vs_off_pct")))
    f.write("≥50 ms blocs : off %s (%s %%) vs on %s (%s %%).\n"
            % (comp.get("off_ge50_count"), comp.get("off_ge50_pct"),
               comp.get("on_ge50_count"), comp.get("on_ge50_pct")))
print(open(os.path.join(d, "validation.txt")).read(), end="")
sys.exit(0 if verdict == "valide" else 4)
PY
}

# ---- mode --validate-only : aucun contact, validation seule --------------------
if [ -n "$VALIDATE_ONLY" ]; then
    [ -d "$VALIDATE_ONLY" ] || { echo "REFUS: dossier absent: $VALIDATE_ONLY" >&2; exit 2; }
    command -v python3 >/dev/null || { echo "REFUS: python3 absent" >&2; exit 2; }
    if [ -z "${LIVE_SENTINEL:-}" ] && [ -r "$VALIDATE_ONLY/live-sentinel.txt" ]; then
        LIVE_SENTINEL=$(tr -d '\r\n' < "$VALIDATE_ONLY/live-sentinel.txt")
    fi
    : "${LIVE_SENTINEL:=texmemo_off}"
    VO_PHASES="${PHASES_RAW}"
    [ -n "$VO_PHASES" ] || VO_PHASES="off:60,on:60,off:60"
    if [ -r "$VALIDATE_ONLY/live-phases.txt" ]; then
        VO_PHASES=$(tr -d '\r\n' < "$VALIDATE_ONLY/live-phases.txt")
        [ -n "$VO_PHASES" ] || VO_PHASES="off:60,on:60,off:60"
    fi
    validate_live "$VALIDATE_ONLY" "$VO_PHASES"
    exit $?
fi

# ---- pré-contrôles : AUCUN contact console/SMB (exit 2 si refus) --------------
preflight_fail() { echo "REFUS: $*" >&2; exit 2; }
case "$LIVE_SENTINEL" in
    ''|*[!A-Za-z0-9_]*) preflight_fail "LIVE_SENTINEL invalide: '$LIVE_SENTINEL' (A-Za-z0-9_ attendu)" ;;
esac
[ -r "$A_DLL" ] || preflight_fail "référence A absente/illisible: $A_DLL"
a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
[ "$a_md5" = "$A_MD5" ] || preflight_fail "référence A $A_DLL md5=$a_md5 != $A_MD5"
a_size=$(stat -c %s "$A_DLL")
[ "$a_size" = "$A_SIZE" ] || preflight_fail "référence A $A_DLL taille=$a_size != $A_SIZE"

case "$BUDGET" in ''|*[!0-9]*) preflight_fail "BUDGET malformé: $BUDGET" ;; esac
[ "$BUDGET" -le 900 ] || preflight_fail "BUDGET=$BUDGET > 900 (session plafonnée)"
case "$NAV_SECONDS" in ''|*[!0-9]*) preflight_fail "NAV_SECONDS malformé: $NAV_SECONDS" ;; esac
case "$REGIME_SECONDS" in ''|*[!0-9]*) preflight_fail "REGIME_SECONDS malformé: $REGIME_SECONDS" ;; esac
[ "$REGIME_SECONDS" -ge 10 ] || preflight_fail "REGIME_SECONDS=$REGIME_SECONDS < 10 (régime trop court pour 300 images)"
[ $(( NAV_SECONDS + PHASE_TOTAL + 180 )) -le "$BUDGET" ] \
    || preflight_fail "NAV_SECONDS=$NAV_SECONDS + phases=${PHASE_TOTAL}s ($PHASES_RAW) + réserve 180s > BUDGET=$BUDGET (augmenter BUDGET ou réduire NAV/phases)"

LIVE_KIND=local
live_md5_now=""; live_size_now=""
case "$LIVE_SRC" in
    http://*|https://*)
        LIVE_KIND=url
        [ -n "$LIVE_MD5" ] || preflight_fail "lien signé *-live sans md5 attendu (\$LIVE_MD5 vide)"
        case "$LIVE_MD5" in *[!0-9a-f]*|'') preflight_fail "LIVE_MD5 malformé: $LIVE_MD5" ;; esac
        [ "${#LIVE_MD5}" -eq 32 ] || preflight_fail "LIVE_MD5 doit faire 32 hex: $LIVE_MD5 ($LIVE_SRC)"
        ;;
    smb:*)
        LIVE_KIND=smb
        [ -n "$LIVE_MD5" ] || preflight_fail "source NAS smb: sans md5 attendu (\$LIVE_MD5 vide)"
        case "$LIVE_MD5" in *[!0-9a-f]*|'') preflight_fail "LIVE_MD5 malformé: $LIVE_MD5" ;; esac
        [ "${#LIVE_MD5}" -eq 32 ] || preflight_fail "LIVE_MD5 doit faire 32 hex: $LIVE_MD5"
        ;;
    '')
        preflight_fail "source *-live manquante (aucun lien signé ni fichier local)" ;;
    *)
        [ -r "$LIVE_SRC" ] || preflight_fail "DLL *-live illisible: $LIVE_SRC (construire le patch live depuis 76ae9448, copie durable sous artifacts/, ou lien signé ; md5 à passer via \$LIVE_MD5)"
        live_md5_now=$(md5sum "$LIVE_SRC" | cut -d' ' -f1)
        live_size_now=$(stat -c %s "$LIVE_SRC")
        if [ -n "$LIVE_MD5" ]; then
            [ "$live_md5_now" = "$LIVE_MD5" ] || preflight_fail "DLL *-live $LIVE_SRC md5=$live_md5_now != attendu $LIVE_MD5"
        else
            LIVE_MD5="$live_md5_now"   # fichier local : le md5 lu fait foi (journalisé, relu sur le partage)
            live_warn_md5="md5 lu sur le fichier local (LIVE_MD5 non fixé)"
        fi
        [ -z "$LIVE_SIZE" ] || [ "$live_size_now" = "$LIVE_SIZE" ] || preflight_fail "DLL *-live taille=$live_size_now != attendue $LIVE_SIZE"
        ;;
esac
[ "$LIVE_MD5" != "$A_MD5" ] || preflight_fail "DLL *-live et référence ont le même md5 ($LIVE_MD5) — patch live absent, session invalide d'avance"

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"
command -v strings >/dev/null || preflight_fail "strings absent du PATH (contrôle binaire de la chaîne live:)"

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r /root/.config/xbox-smb-rw.auth ] || [ -r /root/.xbox-smb ] \
        || preflight_fail "auth SMB absente: ni \$SMB_AUTH ni /root/.config/xbox-smb-rw.auth ni /root/.xbox-smb"
fi

# Anti-flou binaire : une DLL sans chaîne `live:` ou sans le nom de la
# sentinelle ne basculera jamais en session — refus AVANT déploiement
# (local seulement ; lien/smb : preuve exigée au log, lignes live: mode=).
live_has_string() { # $1=fichier local $2=chaîne -> 0 si présente (ASCII ou UTF-16LE)
    local f="$1" needle="$2" tmp hits=0
    tmp=$(mktemp "${TMPDIR:-/tmp}/xbox-live-strings.XXXXXX") || return 1
    if { strings -a "$f" > "$tmp" 2>/dev/null || true; } \
       && grep -aqF "$needle" "$tmp"; then
        hits=1
    else
        strings -a -e l "$f" > "$tmp" 2>/dev/null || true
        grep -aqF "$needle" "$tmp" && hits=1
    fi
    rm -f "$tmp"
    [ "$hits" = 1 ]
}
if [ "$LIVE_KIND" = local ]; then
    live_has_string "$LIVE_SRC" "$LIVE_SENTINEL" \
        || preflight_fail "DLL $LIVE_SRC sans chaîne sentinelle '$LIVE_SENTINEL' — variante live incompatible avec cette sentinelle (bonne variante ?), session refusée"
    live_has_string "$LIVE_SRC" 'live:' \
        || preflight_fail "DLL $LIVE_SRC sans chaîne 'live:' — patch *-live absent (sentinelle jamais relue, bascule impossible), session refusée"
else
    live_warn_str="(chaînes sentinelle + live: non vérifiables localement pour une source $LIVE_KIND — preuve exigée au log : lignes live: mode=)"
fi

if [ "$DRY_RUN" = 1 ]; then
    turn_guard_check gta --dry-run || true
    echo "  Grove.exe: préflight md5 relu en flux AVANT/APRES les manches (8014db23…/295424 o) ; écart ⇒ GROVE-DIRTY.txt + exit 3 ; presentmode=$( [ "${GROVE_PRESENTMODE:-0}" = 1 ] && echo OUI-gta-unif-seul || echo non)"
    echo "DRY-RUN live A/B ABA (un démarrage) — aucun contact console/SMB, aucun verrou pris"
    if [ "$LIVE_KIND" = url ]; then
        echo "  DLL : lien signé $LIVE_SRC (pipe curl|smbclient) md5 attendu=$LIVE_MD5 size=${LIVE_SIZE:-?}"
    elif [ "$LIVE_KIND" = smb ]; then
        echo "  DLL : $LIVE_SRC (copie NAS->jeu en flux) md5 attendu=$LIVE_MD5 size=${LIVE_SIZE:-?}"
    else
        echo "  DLL : $LIVE_SRC md5=$LIVE_MD5 size=${LIVE_SIZE:-$live_size_now}${live_warn_md5:+ ($live_warn_md5)}"
    fi
    [ -n "${live_warn_str:-}" ] && echo "  $live_warn_str"
    echo "  référence A : $A_DLL md5=$A_MD5 size=$A_SIZE (restaurée et prouvée en fin de session)"
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR budget=${BUDGET}s nav=${NAV_SECONDS}s phases=$PHASES_RAW"
    echo "  sentinelle : LocalState\\$LIVE_SENTINEL (source: $SENTINEL_SOURCE ; présence=off, absence=on ; créée dans LocalState par le portail, relue après chaque dépôt/retrait ; relecture DLL toutes les 60 frames ≈2 s)"
    echo "  caméra fixe : vpad.txt vide déposé et relu après la nav, aucune entrée ensuite (captures t0/t-phase-*)"
    echo "  NAV ROBUSTE : 3 étapes draws/flips figées => nav retry 1: extra cross (cross@1:0.8,cross@2:0.8,start@3:0.8), puis nav retry 2: restart app (stop+launch, md5+build-id revérifiés) ; abandon => ABORT monde non atteint"
    echo "  validation post-session : séquence live == phases + ancre + ≥300 images/phase + 0 DEVICE LOST — sinon code 4"
    echo "  sortie : $OUT/  (rejouable hors console : --validate-only $OUT)"
    echo "  garde-fous : flock -n fd9, garde de tour + append-only, porte d'entrée c36ba73b exigée, md5 relu par flux avant lancement,"
    echo "               BUDGET ≤ 900 refusé au-delà, restauration A prouvée + trap EXIT, aucun Grove étranger touché"
    exit 0
fi

# ---- état de session / journaux ------------------------------------------------
mkdir -p "$OUT" || exit 1
JAR="$OUT/jar"; HDR="$OUT/hdr"; LOG="$OUT/session.log"
: > "$LOG"
printf '%s\n' "$LIVE_SENTINEL" > "$OUT/live-sentinel.txt"
printf '%s\n' "$PHASES_RAW" > "$OUT/live-phases.txt"

say() { printf '%s  %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }

LOCKED=0; APP_PID=""; TOK=""; RESULT="unknown"; LAUNCHED=0
SHARE_TOUCHED=0; GROVE_DIRTY=""
 RESTORED=0; CLEANUP_DONE=0
SMB_AUTH="${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}"
[ -r "$SMB_AUTH" ] || SMB_AUTH=/root/.xbox-smb
die() { say "ABORT: $*"; exit 1; }

# ---- outillage (repris de xbox-frametimeline-session.sh) ------------------------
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
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $1 http %{http_code}\n" || true
}
# liste LocalState du portail : "nom<TAB>taille" par entrée (vide si illisible).
list_localstate() {
    curl -sS -k --connect-timeout 10 --max-time 30 -b "$JAR" -G \
        "$BASE/api/filesystem/apps/files" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' 2>/dev/null | python3 -c '
import json, sys
try: d = json.load(sys.stdin)
except Exception: raise SystemExit(0)
for i in d.get("Items") or []:
    print("%s\t%s" % (i.get("Name") or "", i.get("FileSize") or 0))
' 2>/dev/null || true
}
shoot_to() { # $1=dossier hôte $2=nom (t0|t-phase-N-<mode>)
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
seed_to() { # $1=dossier hôte $2=fichier local $3=nom distant $4=contenu attendu
    local code rb
    code=$(put_file "$2" "$3" '%5CLocalState'); say "put $3 http=$code"
    [ "$code" = 200 ] || return 1
    sleep 1; get_file "$3" "$1/$3.readback"
    rb=$(cat "$1/$3.readback" 2>/dev/null | tr -d '\r\n')
    [ "$rb" = "$4" ] || { say "relecture $3 = '$rb' (attendu '$4')"; return 1; }
    say "$3 déposé et relu = $4"; return 0
}
# --- sentinelle live dans LocalState (même mécanisme que vpad.txt) -------------
# Création DANS LocalState via le portail (put_file '%5CLocalState'), puis
# relecture GET : présence prouvée seulement si le contenu relu == « 1 ».
# Le miroir local LIVE_LOCALSTATE_DIR n'est qu'un journal de bord.
SENTINEL_LOCAL_FILE="$LIVE_LOCALSTATE_DIR/$LIVE_SENTINEL"
localstate_has() { # contenu de LocalState\<sentinelle> == « 1 » ? (relecture portail)
    local rb
    get_file "$LIVE_SENTINEL" "$OUT/.sentinel.readback" 30
    rb=$(cat "$OUT/.sentinel.readback" 2>/dev/null | tr -d '\r\n')
    rm -f "$OUT/.sentinel.readback"
    [ "$rb" = 1 ]
}
localstate_put() { # dépose la sentinelle dans LocalState et la relit (off)
    local i
    mkdir -p "$LIVE_LOCALSTATE_DIR" 2>/dev/null || true
    for i in 1 2 3; do
        printf '1\n' > "$OUT/$LIVE_SENTINEL"
        local code
        code=$(put_file "$OUT/$LIVE_SENTINEL" "$LIVE_SENTINEL" '%5CLocalState')
        say "put sentinelle $LIVE_SENTINEL (LocalState) http=$code tentative $i"
        [ "$code" = 200 ] || { sleep 2; continue; }
        sleep 1
        if localstate_has; then
            SENTINEL_LOCAL=1
            printf '1\n' > "$SENTINEL_LOCAL_FILE" 2>/dev/null || true
            say "sentinelle $LIVE_SENTINEL présente dans LocalState (relecture = 1) — régime off"
            return 0
        fi
        say "sentinelle $LIVE_SENTINEL non relue présente (tentative $i)"; sleep 2
    done
    return 1
}
localstate_remove() { # retire la sentinelle de LocalState et prouve l'absence (on)
    local i out
    for i in 1 2 3; do
        out=$(del_file "$LIVE_SENTINEL" 2>&1 || true)
        say "retrait sentinelle $LIVE_SENTINEL : $out tentative $i"
        rm -f "$SENTINEL_LOCAL_FILE" 2>/dev/null || true
        sleep 1
        if ! localstate_has; then
            SENTINEL_LOCAL=0
            # absence double preuve : contenu ≠ « 1 » ET hors listage LocalState
            if list_localstate | grep -q "^$LIVE_SENTINEL	"; then
                say "sentinelle $LIVE_SENTINEL encore listée dans LocalState malgré le retrait — attente"
                sleep 2; continue
            fi
            say "sentinelle $LIVE_SENTINEL absente de LocalState (relecture + listage) — régime on"
            return 0
        fi
        say "sentinelle $LIVE_SENTINEL encore présente après retrait (tentative $i)"; sleep 2
    done
    return 1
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
        say "déploiement par lien signe tentative $i échouée"; sleep 3
    done
    return 1
}
# déploiement d'une DLL NAS (smb:_candidates/gta/<id>-live.dll) en flux.
put_share_smb() { # $1=chemin relatif au partage (smb:_candidates/gta/<id>-live.dll)
    local rel="${1#smb:}" i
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
# trap EXIT : arrêt de l'app, suppression de la sentinelle (LocalState +
# miroir local), RESTAURATION c36ba73b (si le partage a été touché et
# n'est pas déjà prouvé restauré), temporaires purgés, verrou rendu.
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
        del_file "$LIVE_SENTINEL" >/dev/null 2>&1 || true
        del_file sessionframes >/dev/null 2>&1 || true
        say "cleanup: sentinelle $LIVE_SENTINEL supprimée de LocalState (best-effort)"
    fi
    if [ "${SENTINEL_LOCAL:-0}" = 1 ]; then
        rm -f "$SENTINEL_LOCAL_FILE" 2>/dev/null || true
        SENTINEL_LOCAL=0
    fi
    if [ "$SHARE_TOUCHED" = 1 ] && [ "$RESTORED" != 1 ]; then
        say "cleanup: restauration c36ba73b (lancée=$LAUNCHED)"
        restore_ref || alarm "c36ba73b NON restaurée sur $SHARE/$SHARE_DIR — intervention manuelle requise (voir l'en-tête de ce script)"
    else
        RESTORED=1   # partage intact, ou relecture déjà conforme
    fi
    rm -f "$OUT"/*.readback "$OUT"/.sentinel.readback "$OUT"/share-current.dll "$OUT"/readback.dll \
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

# ---- verrou (flock -n sur fd 9) -------------------------------------------------
lock_snapshot  # taille+md5 avant le verrou (base de comparaison, append simple exigé)
# garde de tour : AVANT verrou et tout contact console/SMB (exit 2 si refus, docs/perf/CONSOLE-TURN-GUARD.md)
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
say "verrou pris (live A/B ABA, un démarrage), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
say "A=$A_DLL md5=$A_MD5 ; DLL *-live source=$LIVE_SRC kind=$LIVE_KIND md5=$LIVE_MD5"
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

# ---- porte d'entrée : c36ba73b doit être en place (md5 relu en flux) -----------
share_md5 || die "lecture de la DLL du partage impossible"
prev_md5="$SHARE_MD5"; prev_size="${SHARE_SIZE:-}"
say "DLL du partage: md5=$prev_md5 size=${prev_size:-?}"
printf '%s  %s\n' "$prev_md5" "${prev_size:-flux-md5-seul}" > "$OUT/prev-md5.txt"
if [ "$prev_md5" != "$A_MD5" ]; then
    die "c36ba73b absente du partage (md5=$prev_md5) — session précédente non restaurée : restaurer avant de mesurer"
fi

# sentinelles/sondes d'une session précédente : on les retire pour que les
# fichiers relus ensuite ne puissent venir que de CETTE session.
for stale in ledger call_counters chunk150 mirrorphases.csv callperf.csv critpath.bin frameprof.csv sessionframes texmemo_off ringbatch_off; do
    del_file "$stale" >/dev/null 2>&1 || true
done
say "LocalState nettoyé des sentinelles/sondes précédentes"
list_localstate > "$OUT/dirs-before.txt" 2>/dev/null || true
say "LocalState avant lancement : $(wc -l < "$OUT/dirs-before.txt" 2>/dev/null || echo 0) entrées"

# ---- déploiement de la DLL *-live + md5 relu en flux (avant lancement) ----------
if [ "$LIVE_KIND" = url ]; then
    put_share_url "$LIVE_SRC" || die "déploiement DLL *-live par lien signé échoué 3 fois"
elif [ "$LIVE_KIND" = smb ]; then
    put_share_smb "$LIVE_SRC" || die "copie NAS->jeu DLL *-live échouée 3 fois"
else
    put_share "$LIVE_SRC" || die "smbclient put DLL *-live échoué 3 fois"
fi
sleep 2
verified=0
for i in 1 2 3; do
    if share_md5; then
        if [ "$SHARE_MD5" = "$LIVE_MD5" ] && { [ -z "$LIVE_SIZE" ] || [ "$SHARE_SIZE" = "$LIVE_SIZE" ]; }; then verified=1; break; fi
        say "relecture $i différente: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
    else say "relecture $i expirée"; fi
    sleep 3
done
[ "$verified" = 1 ] || die "md5 DLL *-live non vérifié sur le partage (attendu $LIVE_MD5)"
say "DLL *-live vérifiée sur le partage: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
printf '%s\n' "$SHARE_MD5" > "$OUT/share-md5.txt"

# sentinelle DÉPOSÉE AVANT LANCEMENT dans LocalState (off dès le boot) +
# ancre du dépôt fixe, fps_overlay=3 et vpad vide (caméra fixe), tous
# prouvés par relecture (LocalState). La DLL relit la sentinelle toutes
# les 60 frames : la déposer/retirer en cours de session bascule le régime.
localstate_put || die "sentinelle $LIVE_SENTINEL non déposée dans LocalState avant lancement"
date +%s.%N > "$OUT/fixe-anchor.txt"
say "ancre dépôt fixe (sentinelle + vpad vide) : $(cat "$OUT/fixe-anchor.txt")"
printf '3' > "$OUT/fps_overlay"
seed_to "$OUT" "$OUT/fps_overlay" fps_overlay '3' || die "fps_overlay non déposé"
printf '' > "$OUT/vpad.txt"
seed_to "$OUT" "$OUT/vpad.txt" vpad.txt '' || die "vpad.txt vide (caméra fixe) non déposé"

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
say "launch live http=$launch (aumid=$AUMID)"
[ "$launch" = 200 ] || die "lancement refusé"
LAUNCHED=1
for i in $(seq 1 30); do
    pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
done
[ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement"
say "en cours pid=$APP_PID"

# ---- nav jusqu'au monde : draws > 1 000 000 ET flips > 2 000 --------------------
# Réserve : phases (--phases) + arrêt/récupération/restauration (180 s).
# Robustesse (NAV-ROBUST.md) : 3 étapes draws/flips FIGÉES sur deux lectures
# non vides (app restée au menu / dialogue attendant un cross) =>
#   nav retry 1: extra cross (cross@1:0.8,cross@2:0.8,start@3:0.8), boucle relancée ;
#   nav retry 2: restart app (stop+launch, md5 partage + build-id revérifiés),
#   boucle relancée depuis l'étape 1 ; deadline NAV_SECONDS réarmée par tentative,
#   garde-budget phases inchangée. Échec persistant => ABORT monde non atteint.
nav_deadline=$(( $(date +%s) + NAV_SECONDS )); WORLD=no; step=0; S=""; D=""; F=""; seen_id=""
_prevD=""; _prevF=""; _seenDF=0; _stall=0
# arme la détection : les deux compteurs sont présents/non vides
_naven() { # $1=D $2=F : imprimer 1 si non vides, numériques et présents
    case "${1:-}" in ''|*[!0-9]*) echo 0 ;; *) case "${2:-}" in ''|*[!0-9]*) echo 0 ;; *) echo 1 ;; esac ;; esac
}
# une tentative = dépôt vpad + lecture log + vérif build-id ; 0 si monde atteint.
# $1=schedule $2=numéro d'étape (pour le vpad) ; lit/pose D F seen_id.
_nav_one() {
    local _sched="$1" _n="$2" code
    printf '%s\n#n%s' "$_sched" "$_n" > "$OUT/vpad.txt"
    code=$(put_file "$OUT/vpad.txt" vpad.txt '%5CLocalState')
    say "nav $_n vpad http=$code schedule=$_sched"
    sleep "$NAV_STEP_SLEEP"; get_file ps3base.log "$OUT/nav.log"
    seen_id=$(build_id_of "$OUT/nav.log")
    if [ -n "$seen_id" ] && [ -n "$EXPECT_ID" ]; then
        case "$seen_id" in
            "$EXPECT_ID"*) : ;;
            *) die "build-id = '$seen_id' hors préfixe attendu '$EXPECT_ID' — mauvaise DLL déployée, mesure invalide" ;;
        esac
    fi
    D=$(max_counter "$OUT/nav.log" 'counters: draws [0-9]+')
    F=$(max_counter "$OUT/nav.log" 'rsx: flip [0-9]+')
    say "nav $_n draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?}"
    if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
        return 0
    fi
    return 1
}
# tentative 0 : séquence historique (étapes 1..4 puis cross@1 répété)
while [ "$(date +%s)" -lt "$nav_deadline" ] && [ "$WORLD" != yes ]; do
    [ "$(budget_left)" -lt $(( PHASE_TOTAL + 180 )) ] \
        && die "budget insuffisant pour finir les phases (reste $(budget_left)s, réserve $(( PHASE_TOTAL + 180 ))s)"
    step=$(( step + 1 ))
    case $step in
        1) S='cross@1:0.6' ;;
        2) S='cross@1:0.8,cross@3:0.8' ;;
        3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
        4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
        *) S='cross@1:0.8' ;;
    esac
    if _nav_one "$S" "$step"; then WORLD=yes; break; fi
    if [ "$(_naven "${D:-}" "${F:-}")" = 1 ]; then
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
    [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav"; break; }
done
# tentative 1 : séquence de déblocage (2 cross espacés de 0,8 s, puis start), boucle relancée
if [ "$WORLD" != yes ] && [ -n "$(ours_pid)" ]; then
    say "nav retry 1: extra cross (draws=${D:-?} flips=${F:-?} figés)"
    nav_deadline=$(( $(date +%s) + NAV_SECONDS )); step=0; _prevD=""; _prevF=""; _seenDF=0; _stall=0
    while [ "$(date +%s)" -lt "$nav_deadline" ] && [ "$WORLD" != yes ]; do
        [ "$(budget_left)" -lt $(( PHASE_TOTAL + 180 )) ] \
            && die "budget insuffisant pour finir les phases (reste $(budget_left)s, réserve $(( PHASE_TOTAL + 180 ))s)"
        step=$(( step + 1 ))
        if [ "$step" = 1 ]; then S='cross@1:0.8,cross@2:0.8,start@3:0.8'; else S='cross@1:0.8'; fi
        if _nav_one "$S" "$step"; then WORLD=yes; break; fi
        if [ "$(_naven "${D:-}" "${F:-}")" = 1 ]; then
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
        [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav (retry 1)"; break; }
    done
    say "nav retry 1 terminé: monde=$WORLD (draws=${D:-?} flips=${F:-?})"
fi
# tentative 2 : redémarrage propre UNE fois (stop+launch), md5+build-id revérifiés
if [ "$WORLD" != yes ]; then
    say "nav retry 2: restart app (draws=${D:-?} flips=${F:-?} figés)"
    case "$LIVE_MD5" in
        ''|*[!0-9a-fA-F]*) : ;;  # md5 attendu non posé : la relecture partage ci-dessous fait foi
        *)
            if ! share_md5 || [ "$SHARE_MD5" != "$LIVE_MD5" ]; then
                die "nav retry 2 : md5 partage revérifié != attendu ($LIVE_MD5) — mauvaise DLL déployée, restart refusé"
            else
                say "nav retry 2 : md5 partage revérifié ok ($SHARE_MD5)"
            fi ;;
    esac
    _oldpid=$(ours_pid)
    if [ -n "$_oldpid" ]; then
        if ! stop_ours "$_oldpid"; then
            say "nav retry 2 : arrêt non confirmé"
            APP_PID=""
        fi
    fi
    sleep 2
    rows=$(grove_rows) || die "liste des processus illisible avant relance"
    while IFS=$'\t' read -r pid pkg pstate; do
        [ -n "${pid:-}" ] || continue
        [ "$pkg" = "$PFN" ] || die "Grove étranger avant relance ($pid, $pkg)"
    done <<< "$rows"
    APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
    launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$OUT/launch-retry.out" -w '%{http_code}') || launch=000
    say "nav retry 2 launch http=$launch (aumid=$AUMID)"
    [ "$launch" = 200 ] || die "relance refusée (nav retry 2)"
    LAUNCHED=1
    APP_PID=""
    for i in $(seq 1 30); do
        pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
    done
    [ -n "${APP_PID:-}" ] || die "aucun Grove.exe après relance (nav retry 2)"
    say "nav retry 2 en cours pid=$APP_PID"
    nav_deadline=$(( $(date +%s) + NAV_SECONDS )); step=0; _prevD=""; _prevF=""; _seenDF=0; _stall=0; D=""; F=""; seen_id=""
    while [ "$(date +%s)" -lt "$nav_deadline" ] && [ "$WORLD" != yes ]; do
        [ "$(budget_left)" -lt $(( PHASE_TOTAL + 180 )) ] \
            && die "budget insuffisant pour finir les phases (reste $(budget_left)s, réserve $(( PHASE_TOTAL + 180 ))s)"
        step=$(( step + 1 ))
        case $step in
            1) S='cross@1:0.6' ;;
            2) S='cross@1:0.8,cross@3:0.8' ;;
            3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
            4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
            *) S='cross@1:0.8' ;;
        esac
        if _nav_one "$S" "$step"; then WORLD=yes; break; fi
        if [ "$(_naven "${D:-}" "${F:-}")" = 1 ]; then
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
        [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav (retry 2)"; break; }
    done
    say "nav retry 2 terminé: monde=$WORLD (draws=${D:-?} flips=${F:-?})"
fi
say "monde atteint: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
[ "$WORLD" = "yes" ] || die "monde non atteint (draws<=1M ou flips<=2000)"

# ---- caméra fixe : vpad vide redéposé et relu, AUCUNE entrée ensuite -----------
printf '' > "$OUT/vpad.txt"
seed_to "$OUT" "$OUT/vpad.txt" vpad.txt '' || die "vpad vide de mesure non relu"
# l'état initial doit correspondre à la première phase (off = sentinelle
# déposée avant lancement ; on = retirée avant lancement — cas rare).
if [ "${PHASE_MODES[0]}" = off ]; then
    localstate_has || die "sentinelle $LIVE_SENTINEL absente de LocalState avant la phase 1 (off attendue)"
else
    localstate_remove || die "sentinelle $LIVE_SENTINEL non retirée avant la phase 1 (on attendue)"
fi
say "caméra fixe + phase 1 (${PHASE_MODES[0]}) — aucune entrée manette à partir d'ici (phases: $PHASES_RAW)"
sleep 1
shoot_to "$OUT" t0 || say "WARNING capture t0 manquante"

# ---- phases : sentinelle déposée (off) / retirée (on) à chaque bascule -------
for _pi in "${!PHASE_MODES[@]}"; do
    _mode="${PHASE_MODES[$_pi]}"; _secs="${PHASE_SECS[$_pi]}"
    _name="phase-$((_pi + 1))-${_mode}"
    [ "$_mode" = off ] && _state="sentinelle présente" || _state="sentinelle absente ; latence DLL ≤60 frames ≈2 s"
    say "phase $((_pi + 1))/${PHASE_COUNT} ${_mode} (${_secs}s, ${_state})"
    sleep "$_secs"
    shoot_to "$OUT" "t-${_name}" || say "WARNING capture t-${_name} manquante"
    if [ $((_pi + 1)) -lt "$PHASE_COUNT" ]; then
        if [ "${PHASE_MODES[$((_pi + 1))]}" = off ]; then
            localstate_put || die "sentinelle $LIVE_SENTINEL non déposée dans LocalState (phase $((_pi + 2)) off introuvable)"
        else
            localstate_remove || die "sentinelle $LIVE_SENTINEL non retirée de LocalState (phase $((_pi + 2)) on introuvable)"
        fi
    fi
done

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
[ "$log_size" -gt 0 ] || die "ps3base.log absent/vide — session sans preuve, on restaure quand même"
grep -a 'build:' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a 'live:' "$OUT/ps3base.log" 2>/dev/null | tee -a "$LOG" || true
grep -a 'fps_overlay' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a 'vpad file:' "$OUT/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG" || true
D=$(max_counter "$OUT/ps3base.log" 'counters: draws [0-9]+'); F=$(max_counter "$OUT/ps3base.log" 'rsx: flip [0-9]+')
say "totaux fin: draws=${D:-?} flips=${F:-?} build_id=$(build_id_of "$OUT/ps3base.log")"
bid=$(build_id_of "$OUT/ps3base.log")
if [ -n "$EXPECT_ID" ] && [ -n "$bid" ]; then
    case "$bid" in
        "$EXPECT_ID"*) : ;;
        *) die "build-id final = '$bid' hors préfixe attendu '$EXPECT_ID' — mauvaise DLL déployée, mesure invalide" ;;
    esac
fi

# extraction des régimes (fenêtres par image bornées par les lignes live:)
live_extract "$OUT/ps3base.log" "$OUT" "$PHASES_RAW" \
    || alarm "extraction des régimes live échouée — validation post-session tranchera (INVALIDE)"
grep -a 'live:' "$OUT/ps3base.log" 2>/dev/null | head -20 | tee -a "$LOG" || true

# ---- suppression des sentinelles, restauration A prouvée -------------------------
localstate_remove || alarm "sentinelle $LIVE_SENTINEL non retirée en fin de session (best-effort, nettoyage)"
del_file sessionframes >/dev/null 2>&1 || true
say "sentinelle $LIVE_SENTINEL retirée de LocalState"
restore_ref || die "c36ba73b NON restaurée — ne pas relancer de session"
say "c36ba73b restaurée et prouvée (md5 relu en flux)"

# ---- contrôle final : plus aucun Grove, partage sur A ----------------------------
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

# ---- validation post-session (séquence live, ancre, N, distributions) ----------
say "validation post-session sur $OUT (rejouable : --validate-only $OUT)"
xbox_immutable_check validation
validate_live "$OUT" | tee -a "$LOG"
vrc=${PIPESTATUS[0]:-0}
if [ "$vrc" = 0 ]; then
    RESULT="validation=valide build=$(build_id_of "$OUT/ps3base.log") draws=${D:-?} flips=${F:-?}"
    say "VALIDATION: VALIDE — séquence live prouvée, tableau par phase + comparaison on/off dans live-report.md"
    exit 0
fi
RESULT="validation=invalide build=$(build_id_of "$OUT/ps3base.log") dll_md5=$LIVE_MD5"
alarm "VALIDATION: INVALIDE — voir $OUT/validation.txt (mesure à refaire, pas un résultat neutre)"
exit 4
