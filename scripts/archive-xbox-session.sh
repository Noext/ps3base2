#!/usr/bin/env bash
# Archive une session A/B Xbox (bindlayout vs c36ba73b) dans le worktree
# perf-final : extraits de logs ≤200 lignes, captures réduites ≤200 Ko,
# manifest.md + RESUME-10-LIGNES.md chiffré depuis verdict.json.
# Entrée : dossier produit par xbox-bindlayout-ab-session.sh
#   $SESSION/{session.log,prev-md5.txt,verdict.json,verdict.md,
#             A|B/{ps3base.log,t0.png,t30.png,t60.png,share-md5.txt}}
# Sortie : $EVIDENCE_BASE/xbox-bindlayout-<date>/{manifest.md,
#   RESUME-10-LIGNES.md,verdict.json,verdict.md,*-extract.log,A-t*.jpg,B-t*.jpg}
# Garde-fous (refus exit 2, rien écrit) : ps3base.log A/B, verdict.json/.md,
#   captures (≥1/manche ; manquantes = WARN), md5 déployés A/B (share-md5.txt
#   vs référence A et $B_MD5/$B_DLL), md5/taille de la DLL de référence,
#   build-id A≠B (et = attendus si fournis), verdict ≠ invalide/indetermine,
#   restauration c36ba73b PROUVÉE dans session.log (ligne « restaurée/
#   prouvée md5=c36ba73bee… », aucun restore=FAILED/NON restaurée).
# Taille totale archivée < 2 Mio vérifiée après copie (sinon l'archive est
#   retirée, exit 3) ; chaque capture finale ≤200 Ko (convert/PIL).
# Aucun contact console : lecture locale seule. Aucun fichier >50 Mo lu
#   en entier hors verdict/logs de session (déjà locaux).
#
# Usage :
#   archive-xbox-session.sh [--dry-run|--check] [--force] [--date AAAA-MM-JJ]
#                           [--dest DIR|--dest-base DIR] [SESSION_DIR]
#   SESSION_DIR  dossier de session (défaut : $SESSION_DIR, sinon $OUT)
#   --dry-run    validation + plan affiché, AUCUNE écriture
#   --check      validation seule (rapport OK/KO par contrôle), aucune écriture
#   --force      remplace un dossier de destination existant (xbox-bindlayout-*)
#   --date D     date du dossier cible (défaut : generated_at du verdict,
#                sinon mtime session.log, sinon aujourd'hui UTC)
#   --dest DIR   dossier cible exact (défaut : $EVIDENCE_BASE/xbox-bindlayout-<date>)
#   --dest-base DIR / $EVIDENCE_BASE : base evidence (défaut : worktree
#                perf-final docs/perf/evidence, candidats connus)
# Options (variables d'environnement) :
#   A_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll
#   REF_MD5=c36ba73beeb2ce327c031a3249c4a6ff REF_SIZE=69076418 (fixes par défaut)
#   SKIP_REF=1  saute le contrôle md5/taille de la DLL de référence (WARN)
#   B_MD5=587b4646ac44bceacf97ffc9d9621b49 (défaut : candidate clean-1435 ;
#                B_MD5= vide explicite = md5 observé consigné, WARN)  B_DLL=…
#   EXPECT_A_ID=unversioned EXPECT_B_ID=bindlayout-clean-1435 (si posés :
#                exigés ; vidés = non exigés, seule la distinction A≠B compte)
#   METRICS_PY  xbox-metrics.py pour % à 2 vb / crashs (défaut : à côté de ce
#                script, sinon xbox-proof/scripts/) ; absent = « — » + WARN
# Codes retour : 0 ok (archive écrite / --check OK / --dry-run applicable) ;
#   1 erreur d'E/S pendant la copie ; 2 refus de validation (rien écrit) ;
#   3 archive ≥2 Mio après copie (archive retirée).
set -uo pipefail
export LC_ALL=C

# ---- arguments ------------------------------------------------------------------
DRY_RUN=0; CHECK=0; FORCE=0
SESSION_DIR="${SESSION_DIR:-${OUT:-}}"
DEST_EXACT=""; DEST_BASE_ARG="${EVIDENCE_BASE:-}"; DATE_ARG=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --check)   CHECK=1 ;;
        --force)   FORCE=1 ;;
        --date)    DATE_ARG="${2:?--date attend AAAA-MM-JJ}"; shift ;;
        --date=*)  DATE_ARG="${1#--date=}" ;;
        --dest)    DEST_EXACT="${2:?--dest attend un dossier}"; shift ;;
        --dest=*)  DEST_EXACT="${1#--dest=}" ;;
        --dest-base) DEST_BASE_ARG="${2:?--dest-base attend un dossier}"; shift ;;
        --dest-base=*) DEST_BASE_ARG="${1#--dest-base=}" ;;
        -h|--help)
            awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"; exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *)
            [ -z "$SESSION_DIR" ] || { echo "arguments en trop: $1" >&2; exit 2; }
            SESSION_DIR="$1" ;;
    esac
    shift
done
[ -n "$SESSION_DIR" ] || { echo "dossier de session requis (argument, \$SESSION_DIR ou \$OUT) — voir --help" >&2; exit 2; }
[ "$DRY_RUN" = 0 ] || [ "$CHECK" = 0 ] || { echo "--dry-run et --check sont exclusifs" >&2; exit 2; }
case "$DATE_ARG" in ''|????-??-??) ;; *) echo "--date invalide: $DATE_ARG (AAAA-MM-JJ attendu)" >&2; exit 2 ;; esac

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REF_MD5_EXP="${REF_MD5:-c36ba73beeb2ce327c031a3249c4a6ff}"
REF_SIZE_EXP="${REF_SIZE:-69076418}"
REF_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
B_MD5_EXP="${B_MD5-587b4646ac44bceacf97ffc9d9621b49}"   # B_MD5= (vide explicite) = contrôle B sauté
B_DLL="${B_DLL:-}"
EXPECT_A_ID="${EXPECT_A_ID-unversioned}"
EXPECT_B_ID="${EXPECT_B_ID-bindlayout-clean-1435}"
TOTAL_CAP=2097152          # 2 Mio
CAPTURE_CAP=204800         # 200 Ko
EXTRACT_LINES=200
LOG_PAT='build:[[:space:]]*id|fps_overlay|vpad file:|counters:|wgpu: counters|rsx: flip|rsx: renderer|drawprof2:|vblank sonde|slowframe:|SPIKE|DEVICE LOST|panic|fifo 5s'
NAV_PAT='nav [AB]|build_id=|monde atteint'
SESSION_PAT='manche|VERDICT|verdict|build-id|partage|restaur|restore=|md5|aucun Grove|totaux fin|verrou|charge|loadavg'

ERRORS=(); WARNS=()
err()  { ERRORS+=("$*"); echo "ERREUR: $*" >&2; }
warn() { WARNS+=("$*"); echo "WARN: $*" >&2; }
say()  { printf '%s\n' "$*"; }

build_id_of() { # $1=log -> premier 'build: id <X>' ou vide (même regex que la session)
    grep -a -oE 'build:[[:space:]]*id[[:space:]]+[^[:space:]]+' "$1" 2>/dev/null | head -n1 | awk '{print $NF}'
}
first_md5() { # $1=fichier -> premier jeton md5 32 hex, ou vide
    [ -r "$1" ] || return 0
    grep -aEo '[0-9a-fA-F]{32}' "$1" 2>/dev/null | head -n1 | tr 'A-F' 'a-f'
}
jget() { # $1=json $2=chemin.pointé -> valeur (vide si absent) ; nombres bruts
    python3 - "$1" "$2" <<'PY' 2>/dev/null
import json, sys
try:
    cur = json.load(open(sys.argv[1], encoding="utf-8-sig"))
except Exception:
    sys.exit(0)
for k in sys.argv[2].split("."):
    if not isinstance(cur, dict) or k not in cur:
        sys.exit(0)
    cur = cur[k]
if cur is None:
    pass
elif isinstance(cur, bool):
    print("true" if cur else "false")
elif isinstance(cur, list):
    print("; ".join(str(x) for x in cur))
else:
    print(cur)
PY
}

# ---- métriques mono-log (pour % à 2 vb et crashs, non présents en --paired) ----
METRICS_PY="${METRICS_PY:-}"
if [ -z "$METRICS_PY" ]; then
    for cand in "$SCRIPT_DIR/xbox-metrics.py" /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py; do
        [ -r "$cand" ] && { METRICS_PY="$cand"; break; }
    done
fi
metrics_of() { # $1=log -> "pct2vb|lost|vb_med|fps_avg" (champs vides si indispo)
    local out
    [ -n "$METRICS_PY" ] && [ -r "$1" ] || { echo '|||'; return 0; }
    out=$(timeout 120 python3 "$METRICS_PY" "$1" --json 2>/dev/null) || { echo '|||'; return 0; }
    printf '%s' "$out" | python3 -c '
import json, sys
try: d = json.load(sys.stdin)
except Exception: print("|||"); raise SystemExit
def g(*ks):
    c = d
    for k in ks:
        if not isinstance(c, dict) or k not in c: return ""
        c = c[k]
    return "" if c is None else c
print("|".join(str(g(*ks)) for ks in (
    ("vblanks", "pct_2vb"), ("device_lost",),
    ("vblanks", "sonde_vblanks_per_flip_median"), ("fps", "avg"))))'
}
M_A=$(metrics_of "$SESSION_DIR/A/ps3base.log"); M_B=$(metrics_of "$SESSION_DIR/B/ps3base.log")
[ -n "$METRICS_PY" ] || warn "xbox-metrics.py introuvable (\$METRICS_PY) : % à 2 vb / crashs = — (repli grep DEVICE LOST)"

# ---- résolution de la destination ----------------------------------------------
find_dest_base() {
    if [ -n "$DEST_BASE_ARG" ]; then echo "$DEST_BASE_ARG"; return 0; fi
    local cand
    for cand in \
        "/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-final/docs/perf/evidence" \
        "$SCRIPT_DIR/../../moteur/ps3base2/.agents/worktrees/perf-final/docs/perf/evidence" \
        "$SCRIPT_DIR/../docs/perf/evidence"; do
        [ -d "$cand" ] && { echo "$cand"; return 0; }
    done
    return 1
}
DEST_BASE=$(find_dest_base || true)

# ---- validation (lecture seule) --------------------------------------------------
V_VERDICT=""; ID_A=""; ID_B=""; SHARE_A=""; SHARE_B=""; REF_MD5_OBS=""; REF_SIZE_OBS=""
PROOF_LINE=""; SHARE_FINAL_MD5=""; DSTAMP=""; GEN_AT=""; SESS_MTIME=""
cap_found() { # $1=label(A|B) -> liste des captures présentes (chemins)
    local f t
    for t in t0 t30 t60; do
        for ext in png jpg jpeg; do
            f="$SESSION_DIR/$1/$t.$ext"
            [ -s "$f" ] && { printf '%s\n' "$f"; break; }
        done
    done
}
validate() {
    [ -d "$SESSION_DIR" ] || { err "dossier de session absent: $SESSION_DIR"; return 1; }
    case "$SESSION_DIR" in
        /tmp/*) warn "session sous /tmp (provenance fragile, règle xbox-proof : jamais /tmp pour les données console)" ;;
    esac
    local L
    for L in A B; do
        [ -s "$SESSION_DIR/$L/ps3base.log" ] || err "manche $L: ps3base.log absent/vide"
        [ -n "$(cap_found "$L")" ] || err "manche $L: aucune capture t0/t30/t60"
    done
    [ -s "$SESSION_DIR/verdict.json" ] || err "verdict.json absent/vide"
    [ -s "$SESSION_DIR/verdict.md" ]   || err "verdict.md absent/vide"
    [ -s "$SESSION_DIR/session.log" ]  || err "session.log absent/vide (restauration non prouvable)"

    # verdict
    V_VERDICT=$(jget "$SESSION_DIR/verdict.json" verdict)
    case "$(printf '%s' "$V_VERDICT" | tr 'A-Z' 'a-z')" in
        '') err "verdict.json illisible ou champ 'verdict' absent" ;;
        invalide) err "verdict invalide — archive refusée" ;;
        indetermine|indeterminé) err "verdict indéterminé — archive refusée (session exit 4, à relancer)" ;;
        adopte|neutre|rejete) : ;;
        *) warn "verdict inattendu: '$V_VERDICT' (accepté)" ;;
    esac
    GEN_AT=$(jget "$SESSION_DIR/verdict.json" generated_at)

    # build-ids
    ID_A=$(build_id_of "$SESSION_DIR/A/ps3base.log"); ID_B=$(build_id_of "$SESSION_DIR/B/ps3base.log")
    [ -n "$ID_A" ] || err "manche A: build-id absent du log"
    [ -n "$ID_B" ] || err "manche B: build-id absent du log"
    if [ -n "$ID_A" ] && [ "$ID_A" = "$ID_B" ]; then err "build-id identiques ($ID_A) — même binaire des deux côtés, A/B invalide"; fi
    if [ -n "$EXPECT_A_ID" ] && [ -n "$ID_A" ] && [ "$ID_A" != "$EXPECT_A_ID" ]; then
        err "build-id A='$ID_A' != attendu '$EXPECT_A_ID'"; fi
    if [ -n "$EXPECT_B_ID" ] && [ -n "$ID_B" ] && [ "$ID_B" != "$EXPECT_B_ID" ]; then
        err "build-id B='$ID_B' != attendu '$EXPECT_B_ID' (poser EXPECT_B_ID= pour un autre candidat)"; fi
    local jb_a jb_b
    jb_a=$(jget "$SESSION_DIR/verdict.json" a.build_id); jb_b=$(jget "$SESSION_DIR/verdict.json" b.build_id)
    if [ -n "$jb_a" ] && [ -n "$ID_A" ] && [ "$jb_a" != "$ID_A" ]; then warn "verdict.json a.build_id='$jb_a' != log A='$ID_A'"; fi
    if [ -n "$jb_b" ] && [ -n "$ID_B" ] && [ "$jb_b" != "$ID_B" ]; then warn "verdict.json b.build_id='$jb_b' != log B='$ID_B'"; fi

    # md5 déployés (share-md5.txt de chaque manche)
    SHARE_A=$(first_md5 "$SESSION_DIR/A/share-md5.txt")
    SHARE_B=$(first_md5 "$SESSION_DIR/B/share-md5.txt")
    [ -n "$SHARE_A" ] || err "manche A: share-md5.txt absent/illisible (md5 déployé non prouvé)"
    [ -n "$SHARE_B" ] || err "manche B: share-md5.txt absent/illisible (md5 déployé non prouvé)"
    if [ -n "$SHARE_A" ] && [ "$SHARE_A" != "$REF_MD5_EXP" ]; then
        err "manche A déployée md5=$SHARE_A != référence $REF_MD5_EXP"; fi
    local b_exp="$B_MD5_EXP"
    if [ -z "$b_exp" ] && [ -n "$B_DLL" ]; then
        [ -r "$B_DLL" ] && b_exp=$(md5sum "$B_DLL" | cut -d' ' -f1) \
                        || err "B_DLL illisible: $B_DLL"
    fi
    if [ -n "$b_exp" ]; then
        [ -n "$SHARE_B" ] && [ "$SHARE_B" != "$b_exp" ] && err "manche B déployée md5=$SHARE_B != attendu $b_exp (poser B_MD5= pour une autre candidate, B_MD5= vide pour sauter)"
    else
        warn "md5 attendu de B non fourni (\$B_MD5/\$B_DLL vides) : md5 observé consigné au manifest, non confronté"
    fi

    # md5 de la DLL de référence locale
    if [ "${SKIP_REF:-0}" = 1 ]; then
        warn "SKIP_REF=1 : contrôle de la DLL de référence sauté"
    elif [ ! -r "$REF_DLL" ]; then
        err "DLL de référence illisible: $REF_DLL (poser A_DLL= ou SKIP_REF=1)"
    else
        REF_MD5_OBS=$(md5sum "$REF_DLL" | cut -d' ' -f1)
        REF_SIZE_OBS=$(stat -c %s "$REF_DLL")
        [ "$REF_MD5_OBS" = "$REF_MD5_EXP" ] || err "référence $REF_DLL md5=$REF_MD5_OBS != $REF_MD5_EXP"
        [ -z "$REF_SIZE_EXP" ] || [ "$REF_SIZE_OBS" = "$REF_SIZE_EXP" ] \
            || err "référence $REF_DLL taille=$REF_SIZE_OBS != $REF_SIZE_EXP"
    fi

    # restauration c36ba73b prouvée (session.log)
    if [ -s "$SESSION_DIR/session.log" ]; then
        local fails
        fails=$(grep -aEc 'restore=FAILED|NON restaurée|RESTAURATION KO' "$SESSION_DIR/session.log" || true)
        [ "${fails:-0}" = 0 ] || err "session.log contient $fails ligne(s) d'échec restauration (restore=FAILED/NON restaurée)"
        PROOF_LINE=$(grep -aF "md5=$REF_MD5_EXP" "$SESSION_DIR/session.log" 2>/dev/null \
            | grep -aE 'restaurée|prouvée' | tail -n1 || true)
        [ -n "$PROOF_LINE" ] || err "restauration $REF_MD5_EXP non prouvée dans session.log (aucune ligne « restaurée/prouvée » avec ce md5)"
        SHARE_FINAL_MD5="$REF_MD5_EXP"
        SESS_MTIME=$(stat -c %y "$SESSION_DIR/session.log" 2>/dev/null | cut -d' ' -f1)
    fi

    # date de destination
    if [ -n "$DATE_ARG" ]; then DSTAMP="$DATE_ARG"
    elif [ -n "$GEN_AT" ]; then DSTAMP=$(printf '%s' "$GEN_AT" | grep -aoE '^[0-9]{4}-[0-9]{2}-[0-9]{2}' || true)
    fi
    [ -n "$DSTAMP" ] || DSTAMP="${SESS_MTIME:-$(date -u +%F)}"
    case "$DSTAMP" in ????-??-??) ;; *) DSTAMP=$(date -u +%F); warn "date verdict incompréhensible, repli aujourd'hui UTC" ;; esac

    [ ${#ERRORS[@]} -eq 0 ]
}
validate || true

DEST=""
if [ -n "$DEST_EXACT" ]; then DEST="$DEST_EXACT"
elif [ -n "$DEST_BASE" ]; then DEST="$DEST_BASE/xbox-bindlayout-$DSTAMP"; fi

report() {
    local kind="$1"
    say "--- archive-xbox-session ($kind) ---"
    say "session      : $SESSION_DIR"
    say "destination  : ${DEST:-<base evidence introuvable : passer --dest ou --dest-base>}"
    say "verdict      : ${V_VERDICT:-?}  build-id A=$ID_A B=$ID_B"
    say "md5 déployés : A=$SHARE_A B=$SHARE_B (référence attendue $REF_MD5_EXP)"
    say "restauration : ${PROOF_LINE:+prouvée — }${PROOF_LINE:-NON PROUVÉE}"
    local L n
    for L in A B; do n=$(cap_found "$L" | grep -c . || true); say "captures $L    : $n/3 (t0/t30/t60)"; done
    say "metrics %2vb/crashs : A=$M_A B=$M_B"
    [ ${#WARNS[@]} -eq 0 ] || { say "avertissements (${#WARNS[@]}) :"; printf '  WARN %s\n' "${WARNS[@]}"; }
    if [ ${#ERRORS[@]} -gt 0 ]; then
        say "REFUS (${#ERRORS[@]} erreur(s)) — rien écrit :"
        printf '  ERREUR %s\n' "${ERRORS[@]}"
    fi
}

# ---- modes lecture seule ---------------------------------------------------------
if [ "$CHECK" = 1 ]; then
    [ ${#ERRORS[@]} -eq 0 ] || { report check; exit 2; }
    if [ -n "$DEST" ] && [ -d "$DEST" ]; then
        local_sz=$(du -sb "$DEST" 2>/dev/null | cut -f1)
        say "destination existante : $DEST ($local_sz o, cap $TOTAL_CAP)"
        [ "${local_sz:-0}" -lt "$TOTAL_CAP" ] || { report check; echo "ERREUR: archive existante ≥2 Mio" >&2; exit 2; }
    fi
    report check; say "CHECK OK — session archivable, aucune écriture effectuée"; exit 0
fi
if [ "$DRY_RUN" = 1 ]; then
    report dry-run
    [ ${#ERRORS[@]} -eq 0 ] || exit 2
    [ -n "$DEST" ] || { echo "ERREUR: base evidence introuvable (poser --dest/--dest-base/\$EVIDENCE_BASE)" >&2; exit 2; }
    say "plan (aucune écriture) :"
    say "  mkdir -p $DEST"
    say "  extraits ≤$EXTRACT_LINES lignes : A/B-ps3base-extract.log, session-extract.log (+nav si présent)"
    say "  captures ≤$((CAPTURE_CAP/1024)) Ko : A-t{0,30,60}.jpg B-t{0,30,60}.jpg (convert/PIL)"
    say "  copies : verdict.json verdict.md ; génération : manifest.md RESUME-10-LIGNES.md"
    say "  taille totale vérifiée < $TOTAL_CAP o après copie (sinon archive retirée, exit 3)"
    [ ! -e "$DEST" ] || say "  NOTE: destination déjà présente (rejouer avec --force pour remplacer)"
    say "DRY-RUN OK — applicable, aucune écriture effectuée"; exit 0
fi

# ---- écriture (validation passée) -------------------------------------------------
report write
[ ${#ERRORS[@]} -eq 0 ] || exit 2
[ -n "$DEST" ] || { echo "ERREUR: base evidence introuvable (poser --dest/--dest-base/\$EVIDENCE_BASE)" >&2; exit 2; }
case "$DEST" in */xbox-bindlayout-*) : ;; *) warn "destination hors motif xbox-bindlayout-* : $DEST (--force ne la purge pas)" ;; esac
if [ -e "$DEST" ]; then
    if [ "$FORCE" != 1 ]; then
        echo "ERREUR: destination existante: $DEST (relancer avec --force pour la remplacer)" >&2; exit 2
    fi
    case "$DEST" in
        */xbox-bindlayout-*) rm -rf -- "$DEST" || { echo "ERREUR: purge $DEST refusée" >&2; exit 1; }
            say "destination purgée (--force) : $DEST" ;;
        *) echo "ERREUR: --force refuse de purger hors motif xbox-bindlayout-* : $DEST" >&2; exit 2 ;;
    esac
fi
mkdir -p "$DEST" || { echo "ERREUR: mkdir $DEST" >&2; exit 1; }

extract_log() { # $1=src $2=dst $3=pattern $4=maxlignes
    local src="$1" dst="$2" pat="$3" cap="${4:-$EXTRACT_LINES}" lines total first last
    lines=$(grep -aE "$pat" "$src" 2>/dev/null | wc -l); lines=${lines//[[:space:]]/}
    if [ "${lines:-0}" = 0 ]; then head -n "$cap" "$src" > "$dst" 2>/dev/null || : > "$dst"; return 0; fi
    if [ "$lines" -le "$cap" ]; then grep -aE "$pat" "$src" > "$dst" || true; return 0; fi
    total=$lines; first=$((cap/2)); last=$((cap-first-1))
    { grep -aE "$pat" "$src" 2>/dev/null | head -n "$first";
      printf '...[%s lignes omises sur %s, extrait tronque a %s lignes]...\n' "$((total-first-last))" "$total" "$cap";
      grep -aE "$pat" "$src" 2>/dev/null | tail -n "$last"; } > "$dst" || true
}
reduce_capture() { # $1=src $2=dstbase(label-tN) -> 0 si produit <=CAPTURE_CAP
    local src="$1" base="$2" dst="$2.jpg" q sz
    if command -v convert >/dev/null 2>&1; then
        for q in 80 60 40; do
            convert "$src" -resize 640x -quality "$q" "$dst" 2>/dev/null || continue
            sz=$(stat -c %s "$dst" 2>/dev/null || echo 999999999)
            [ "$sz" -le "$CAPTURE_CAP" ] && return 0
        done
        convert "$src" -resize 480x -quality 40 "$dst" 2>/dev/null || true
        sz=$(stat -c %s "$dst" 2>/dev/null || echo 999999999)
        [ "$sz" -le "$CAPTURE_CAP" ] && return 0
        rm -f "$dst"; return 1
    fi
    if python3 -c 'import PIL.Image' >/dev/null 2>&1; then
        python3 - "$src" "$dst" "$CAPTURE_CAP" <<'PY' && return 0 || return 1
import sys
from PIL import Image
src, dst, cap = sys.argv[1], sys.argv[2], int(sys.argv[3])
im = Image.open(src).convert("RGB")
for w, q in ((640, 80), (640, 55), (480, 40)):
    im2 = im.copy(); im2.thumbnail((w, 100000))
    im2.save(dst, "JPEG", quality=q)
    import os
    if os.path.getsize(dst) <= cap:
        sys.exit(0)
sys.exit(1)
PY
    fi
    sz=$(stat -c %s "$src" 2>/dev/null || echo 999999999)
    if [ "$sz" -le "$CAPTURE_CAP" ]; then cp "$src" "$dst" && return 0; fi
    return 1
}

IO_FAIL=0
extract_log "$SESSION_DIR/A/ps3base.log" "$DEST/A-ps3base-extract.log" "$LOG_PAT" || IO_FAIL=1
extract_log "$SESSION_DIR/B/ps3base.log" "$DEST/B-ps3base-extract.log" "$LOG_PAT" || IO_FAIL=1
extract_log "$SESSION_DIR/session.log" "$DEST/session-extract.log" "$SESSION_PAT" || IO_FAIL=1
for L in A B; do
    [ -s "$SESSION_DIR/$L/nav.log" ] && extract_log "$SESSION_DIR/$L/nav.log" "$DEST/$L-nav-extract.log" "$NAV_PAT" 50
    while IFS= read -r cap_src; do
        [ -n "$cap_src" ] || continue
        tname=$(basename "$cap_src"); tname=${tname%.*}
        if reduce_capture "$cap_src" "$DEST/$L-$tname"; then :; else
            warn "capture $cap_src non réduite ≤200 Ko (convert/PIL indisponibles ou insuffisants) — omise"
            rm -f "$DEST/$L-$tname.jpg"
        fi
    done <<EOF
$(cap_found "$L")
EOF
done
cp "$SESSION_DIR/verdict.json" "$DEST/verdict.json" || IO_FAIL=1
cp "$SESSION_DIR/verdict.md" "$DEST/verdict.md" || IO_FAIL=1
[ "$IO_FAIL" = 0 ] || { echo "ERREUR: copie échouée (archive partielle conservée sous $DEST pour diagnostic)" >&2; exit 1; }

# ---- RESUME-10-LIGNES.md (squelette chiffré depuis verdict.json) ------------------
fmt_num() { [ -n "${1:-}" ] && printf '%s' "$1" || printf '—'; }
FMT_A_FPS=$(jget "$DEST/verdict.json" a.fps);      FMT_B_FPS=$(jget "$DEST/verdict.json" b.fps)
FMT_D_FPS=$(jget "$DEST/verdict.json" delta.fps);  FMT_D_PCT=$(jget "$DEST/verdict.json" delta.fps_pct)
FMT_A_DR=$(jget "$DEST/verdict.json" a.draw_median_ms); FMT_B_DR=$(jget "$DEST/verdict.json" b.draw_median_ms)
FMT_D_DR=$(jget "$DEST/verdict.json" delta.draw_median_ms)
FMT_A_MI=$(jget "$DEST/verdict.json" a.mirror_us_median); FMT_B_MI=$(jget "$DEST/verdict.json" b.mirror_us_median)
FMT_D_MI=$(jget "$DEST/verdict.json" delta.mirror_us_median)
FMT_A_BE=$(jget "$DEST/verdict.json" a.before_us_median); FMT_B_BE=$(jget "$DEST/verdict.json" b.before_us_median)
FMT_A_VB=$(jget "$DEST/verdict.json" a.vblanks_per_flip);  FMT_B_VB=$(jget "$DEST/verdict.json" b.vblanks_per_flip)
FMT_D_VB=$(jget "$DEST/verdict.json" delta.vblanks_per_flip)
FMT_REASONS=$(jget "$DEST/verdict.json" reasons)
IFS='|' read -r M2_A MLOST_A MVB_A MFPS_A <<<"$M_A"
IFS='|' read -r M2_B MLOST_B MVB_B MFPS_B <<<"$M_B"
[ -n "$FMT_A_VB" ] || FMT_A_VB="$MVB_A"; [ -n "$FMT_B_VB" ] || FMT_B_VB="$MVB_B"
GREP_LOST_A=$(grep -aic 'DEVICE LOST' "$SESSION_DIR/A/ps3base.log" 2>/dev/null || echo 0)
GREP_LOST_B=$(grep -aic 'DEVICE LOST' "$SESSION_DIR/B/ps3base.log" 2>/dev/null || echo 0)
[ -n "$MLOST_A" ] || MLOST_A="$GREP_LOST_A"; [ -n "$MLOST_B" ] || MLOST_B="$GREP_LOST_B"
{
    printf '# RESUME — xbox-bindlayout %s (A=c36ba73b, B=%s)\n' "$DSTAMP" "$ID_B"
    printf '1. Verdict : **%s** (%s) — build-id A=`%s` B=`%s`.\n' "$V_VERDICT" "${FMT_REASONS:-à compléter}" "$ID_A" "$ID_B"
    printf '2. fps A/B : %s / %s (Δ %s, %s %%) — à compléter : stabilité/écart-type.\n' "$(fmt_num "$FMT_A_FPS")" "$(fmt_num "$FMT_B_FPS")" "$(fmt_num "$FMT_D_FPS")" "$(fmt_num "$FMT_D_PCT")"
    printf '3. draw médian A/B (ms) : %s / %s (Δ %s ; critère protocole −0,5 ms).\n' "$(fmt_num "$FMT_A_DR")" "$(fmt_num "$FMT_B_DR")" "$(fmt_num "$FMT_D_DR")"
    printf '4. mirror médian A/B (µs/draw) : %s / %s (Δ %s) ; before mirror : %s / %s.\n' "$(fmt_num "$FMT_A_MI")" "$(fmt_num "$FMT_B_MI")" "$(fmt_num "$FMT_D_MI")" "$(fmt_num "$FMT_A_BE")" "$(fmt_num "$FMT_B_BE")"
    printf '5. vblanks/flip (sonde) A/B : %s / %s (Δ %s).\n' "$(fmt_num "$FMT_A_VB")" "$(fmt_num "$FMT_B_VB")" "$(fmt_num "$FMT_D_VB")"
    printf '6. %% trames à 2 vb A/B : %s %% / %s %% (metrics mono-log, fenêtre par défaut).\n' "$(fmt_num "$M2_A")" "$(fmt_num "$M2_B")"
    printf '7. Crashs (DEVICE LOST) A/B : %s / %s.\n' "$(fmt_num "$MLOST_A")" "$(fmt_num "$MLOST_B")"
    printf '8. md5 partage : final restauré `%s` ; déployés A=`%s` B=`%s`.\n' "$SHARE_FINAL_MD5" "$SHARE_A" "$SHARE_B"
    printf '9. Captures : A-t{0,30,60}.jpg B-t{0,30,60}.jpg (≤200 Ko) + extraits logs ≤200 lignes — voir manifest.md.\n'
    printf '10. À compléter : décision (adopter/rejeter), écarts de monde/trajet signalés dans verdict.md, limites.\n'
} > "$DEST/RESUME-10-LIGNES.md" || IO_FAIL=1

# ---- manifest.md -------------------------------------------------------------------
MACHINE_HOST=$(hostname 2>/dev/null || echo '?')
MACHINE_UNAME=$(uname -srm 2>/dev/null || echo '?')
MACHINE_CPU=$(grep -m1 'model name' /proc/cpuinfo 2>/dev/null | cut -d: -f2- | sed 's/^ *//' || echo '?')
ARCHIVED_AT=$(date -u +%FT%TZ)
{
    printf '# Manifeste — session xbox bindlayout %s\n\n' "$DSTAMP"
    printf -- '- Archive générée le %s (UTC) par `%s`.\n' "$ARCHIVED_AT" "$0"
    printf -- '- Session source : `%s`\n' "$SESSION_DIR"
    printf -- '- Verdict : **%s** (%s)\n' "$V_VERDICT" "${FMT_REASONS:-—}"
    printf -- '- Build-id : A=`%s` B=`%s`\n' "$ID_A" "$ID_B"
    printf -- "- Machine d'archivage : \`%s\` (%s ; %s)\n" "$MACHINE_HOST" "$MACHINE_UNAME" "$MACHINE_CPU"
    printf -- "- Machine console : Xbox (portail https://192.168.100.6:11443, paquet local.privategrove.unif) — session.log à l'appui.\n"
    printf -- '- Restauration prouvée : `%s`\n' "$PROOF_LINE"
    printf -- '- Référence A : `%s` md5=%s taille=%s (attendu %s/%s)\n' "$REF_DLL" "${REF_MD5_OBS:-—}" "${REF_SIZE_OBS:-—}" "$REF_MD5_EXP" "$REF_SIZE_EXP"
    printf -- '- md5 déployés (share-md5.txt) : A=`%s` B=`%s` (B attendu : %s)\n' "$SHARE_A" "$SHARE_B" "${B_MD5_EXP:-${B_DLL:+md5($B_DLL)}-non fourni}"
    printf -- '- Horodatages sources : session.log=%s verdict.generated_at=%s\n\n' "${SESS_MTIME:-—}" "${GEN_AT:-—}"
    printf '| Fichier archivé | Taille (o) | md5 | Source (mtime) |\n|---|---:|---|---|\n'
    for f in "$DEST"/*; do
        [ -f "$f" ] || continue
        bn=$(basename "$f")
        [ "$bn" = manifest.md ] && { printf '| manifest.md | — | (auto-référence exclue) | — |\n'; continue; }
        printf '| %s | %s | %s | %s |\n' "$bn" "$(stat -c %s "$f")" "$(md5sum "$f" | cut -d' ' -f1)" "$(stat -c %y "$f" | cut -d'.' -f1)"
    done
    printf '\nExtraits : logs filtrés (build/fps/vpad/counters/flips/renderer/drawprof2/vblank/spike) '
    printf 'tronqués à %s lignes (marqueur « lignes omises » si coupé) ; captures 640 px JPEG ≤200 Ko.\n' "$EXTRACT_LINES"
    printf 'Total < 2 Mio vérifié après copie. Aucun binaire DLL, aucune donnée de jeu archivée.\n'
    if [ ${#WARNS[@]} -gt 0 ]; then printf '\nAvertissements :\n'; printf -- '- %s\n' "${WARNS[@]}"; fi
} > "$DEST/manifest.md" || IO_FAIL=1
[ "$IO_FAIL" = 0 ] || { echo "ERREUR: écriture manifest/RESUME échouée" >&2; exit 1; }

# ---- garde-fou taille totale ---------------------------------------------------------
TOTAL_SZ=$(du -sb "$DEST" 2>/dev/null | cut -f1)
if [ -z "$TOTAL_SZ" ] || [ "$TOTAL_SZ" -ge "$TOTAL_CAP" ]; then
    echo "ERREUR: taille totale ${TOTAL_SZ:-?} o ≥ $TOTAL_CAP o — archive retirée" >&2
    case "$DEST" in */xbox-bindlayout-*) rm -rf -- "$DEST" ;; esac
    exit 3
fi
say "ARCHIVE OK : $DEST ($TOTAL_SZ o < $TOTAL_CAP o)"
for f in "$DEST"/*; do [ -f "$f" ] && printf '  %s (%s o)\n' "$(basename "$f")" "$(stat -c %s "$f")"; done
exit 0
