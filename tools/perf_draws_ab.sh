#!/usr/bin/env bash
# perf_draws_ab.sh -- banc A/B entrelace pour le rejeu de draws (sans build).
#
# Enchaine une liste de binaires etiquetes dans UN meme bac GPU, en tourniquet
# A B A B ..., chaque invocation avec son propre CSV et son propre log :
#
#   PS3BASE_WGPU=1 PS3BASE_LEDGER_PROBE=1 \
#   PS3BASE_DRAW_REPLAY=<capture> PS3BASE_DRAW_REPLAY_REPS=<reps> \
#   PS3BASE_DRAW_REPLAY_CSV=<csv> <binaire>
#
# tools/perf_draws_ab.py agrege ensuite p50/p95 us/draw (mediane des reps en
# ignorant la rep 0 froide de chaque invocation), la ventilation par etape, le
# ratio vs la reference, et les compteurs wgpu lus dans les logs.
#
# Usage :
#   tools/perf_draws_ab.sh --out DIR --capture CAPTURE --ref LABEL \
#       --bin LABEL=PATH [--bin LABEL=PATH ...] \
#       [--reps N] [--cycles N] [--timeout S] [--workdir DIR] \
#       [--env K=V]... [--force] [--allow-busy] [--alternate]
#
#   --reps     repetitions internes du rejeu par invocation (defaut 5 ; la rep 0
#              est froide et jetee par l'agregation)
#   --cycles   nombre de tours du tourniquet, chaque binaire une fois par tour
#              (defaut 1). Total = cycles * binaires invocations.
#   --alternate  inverse l'ordre aux tours impairs (A B, B A, A B...) pour
#              annuler le biais de position ; le defaut reste A B A B.
#   --ref      etiquette de reference pour les ratios (defaut : le premier --bin)
#   --out      repertoire de sortie (defaut out/perf-draws-ab-<horodatage>)
#   --workdir  cwd des runs (defaut /workspace/perf-src s'il existe, sinon PWD)
#   --env      variable supplementaire a passer aux runs (repetable)
#
# Sorties dans --out : runs/<label>.c<cycle>.{csv,log}, manifest.tsv, bins.tsv,
# ab_reps.csv, ab_summary.csv, noise.csv, ab.md (aussi affiche sur stdout).
#
# Le harnais ne tue AUCUN processus : s'il trouve un ps3base/replay/run-gta
# actif il refuse de mesurer (--allow-busy pour passer outre, a ses risques).
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PY=${PYTHON:-python3}

die() { echo "perf_draws_ab: $*" >&2; exit 2; }
usage() { sed -n '2,36p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }

OUT=""
CAPTURE="${PS3BASE_DRAW_REPLAY:-}"
REPS="${PS3BASE_DRAW_REPLAY_REPS:-5}"
CYCLES=1
REF=""
TIMEOUT="${PERF_AB_TIMEOUT:-900}"
WORKDIR="${PERF_AB_WORKDIR:-}"
FORCE=0
ALLOW_BUSY=0
ALTERNATE=0
LABELS=()
PATHS=()
EXTRA_ENV=()

while [ "$#" -gt 0 ]; do
    case "$1" in
        --out)      [ "$#" -ge 2 ] || die "--out attend un repertoire"; OUT=$2; shift 2 ;;
        --capture)  [ "$#" -ge 2 ] || die "--capture attend un chemin"; CAPTURE=$2; shift 2 ;;
        --reps)     [ "$#" -ge 2 ] || die "--reps attend un entier"; REPS=$2; shift 2 ;;
        --cycles)   [ "$#" -ge 2 ] || die "--cycles attend un entier"; CYCLES=$2; shift 2 ;;
        --ref)      [ "$#" -ge 2 ] || die "--ref attend une etiquette"; REF=$2; shift 2 ;;
        --bin)      [ "$#" -ge 2 ] || die "--bin attend LABEL=PATH"; pair=$2
                    case "$pair" in
                        *=*) ;;
                        *) die "--bin attend LABEL=PATH (recu: $pair)" ;;
                    esac
                    label=${pair%%=*}; path=${pair#*=}
                    [ -n "$label" ] && [ -n "$path" ] || die "--bin LABEL=PATH incomplet: $pair"
                    case "$label" in
                        *[!A-Za-z0-9_.-]*) die "etiquette invalide (A-Za-z0-9_.-): $label" ;;
                    esac
                    LABELS+=("$label"); PATHS+=("$path"); shift 2 ;;
        --timeout)  [ "$#" -ge 2 ] || die "--timeout attend des secondes"; TIMEOUT=$2; shift 2 ;;
        --workdir)  [ "$#" -ge 2 ] || die "--workdir attend un chemin"; WORKDIR=$2; shift 2 ;;
        --env)      [ "$#" -ge 2 ] || die "--env attend K=V"; case "$2" in *=*) ;; *) die "--env attend K=V"; esac
                    EXTRA_ENV+=("$2"); shift 2 ;;
        --force)    FORCE=1; shift ;;
        --alternate) ALTERNATE=1; shift ;;
        --allow-busy) ALLOW_BUSY=1; shift ;;
        -h|--help)  usage 0 ;;
        *)          die "argument inconnu: $1 (--help)" ;;
    esac
done

[ "${#LABELS[@]}" -gt 0 ] || die "aucun --bin fourni"
[ -n "$CAPTURE" ] || die "aucune capture (--capture ou PS3BASE_DRAW_REPLAY)"
[ -r "$CAPTURE" ] || die "capture illisible: $CAPTURE"
case "$REPS" in ''|*[!0-9]*) die "--reps doit etre un entier positif" ;; esac
case "$CYCLES" in ''|*[!0-9]*) die "--cycles doit etre un entier positif" ;; esac
[ "$REPS" -ge 1 ] || die "--reps doit etre >= 1"
[ "$CYCLES" -ge 1 ] || die "--cycles doit etre >= 1"
[ -n "$REF" ] || REF=${LABELS[0]}

# etiquettes uniques + reference connue + binaires executables
for i in "${!LABELS[@]}"; do
    for j in "${!LABELS[@]}"; do
        [ "$i" -lt "$j" ] || continue
        [ "${LABELS[$i]}" != "${LABELS[$j]}" ] || die "etiquette dupliquee: ${LABELS[$i]}"
    done
done
found_ref=0
for label in "${LABELS[@]}"; do [ "$label" = "$REF" ] && found_ref=1; done
[ "$found_ref" -eq 1 ] || die "--ref $REF n'est pas dans les --bin"
for i in "${!LABELS[@]}"; do
    bin=${PATHS[$i]}
    [ -f "$bin" ] || die "binaire absent: $bin"
    [ -x "$bin" ] || die "binaire non executable: $bin"
done

[ -z "$WORKDIR" ] && { [ -d /workspace/perf-src ] && WORKDIR=/workspace/perf-src || WORKDIR=$PWD; }
[ -d "$WORKDIR" ] || die "workdir absent: $WORKDIR"

# Un banc deja actif rend la mesure caduque. On ne tue rien : on le dit.
# On lit comm (nom court du processus), pas la ligne de commande : le harnais
# lui-meme recoit des chemins contenant « ps3base » dans ses arguments.
if [ "$ALLOW_BUSY" -eq 0 ]; then
    busy=""
    busy=$(ps -eo pid=,comm= 2>/dev/null | awk '$2 ~ /^ps3base/ {printf "%s:%s ", $2, $1}')
    busy="$busy$(ps -eo pid=,comm= 2>/dev/null | awk '$2 ~ /^(replay|run-gta)/ {printf "%s:%s ", $2, $1}')"
    [ -z "$busy" ] || die "processus de banc actifs: $busy-- rien n'a ete tue ; --allow-busy pour mesurer quand meme"
fi

[ -n "$OUT" ] || OUT="out/perf-draws-ab-$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$OUT" || die "impossible de creer $OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd) || die "impossible de resoudre $OUT"
RUNS="$OUT/runs"
if [ -e "$OUT/ab_summary.csv" ] && [ "$FORCE" -eq 0 ]; then
    die "$OUT contient deja une mesure (--force pour ecraser)"
fi
if [ "$FORCE" -eq 1 ]; then rm -rf "$RUNS"; fi
mkdir -p "$RUNS"

# Environnement du rejeu (herite par les runs). On ne remplace pas ce qui est
# deja pose par l'appelant.
export PS3BASE_WGPU="${PS3BASE_WGPU:-1}"
export PS3BASE_LEDGER_PROBE="${PS3BASE_LEDGER_PROBE:-1}"
export DISPLAY="${DISPLAY:-:0}"
export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-harbor}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/harbor-display}"
if [ -z "${LD_LIBRARY_PATH:-}" ] && [ -d /workspace/wgpu/lib ]; then
    export LD_LIBRARY_PATH=/workspace/wgpu/lib
fi

# Horloge GPU : la RX 6600 partagee bascule entre plusieurs etats DPM, ce qui
# domine le bruit entre invocations. On l'echantillonne (lecture seule ; le
# sysfs est read-only dans le bac) pour pouvoir l'attribuer.
SCLK=""
for f in /sys/class/drm/renderD128/device/pp_dpm_sclk /sys/class/drm/card*/device/pp_dpm_sclk; do
    [ -r "$f" ] && { SCLK=$f; break; }
done
clock_mhz() {
    [ -n "$SCLK" ] || { echo ""; return; }
    sed -n 's/.* \([0-9][0-9]*\)Mhz.*\*.*/\1/p' "$SCLK" 2>/dev/null | head -1
}

MANIFEST="$OUT/manifest.tsv"
BINS="$OUT/bins.tsv"
META="$OUT/meta.tsv"
printf 'key\tvalue\n' > "$META"
printf 'capture\t%s\n' "$CAPTURE" >> "$META"
printf 'reps\t%s\n' "$REPS" >> "$META"
printf 'cycles\t%s\n' "$CYCLES" >> "$META"
printf 'alternate\t%s\n' "$ALTERNATE" >> "$META"
printf 'ref\t%s\n' "$REF" >> "$META"
printf 'started\t%s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')" >> "$META"
printf '# label\tcycle\tbin\tcsv\tlog\texit\tstart\tend\tload\tsclk\n' > "$MANIFEST"
printf 'label\tpath\trealpath\tsha256\tsize\n' > "$BINS"
for i in "${!LABELS[@]}"; do
    label=${LABELS[$i]}; bin=${PATHS[$i]}
    real=$(readlink -f "$bin" 2>/dev/null || echo "$bin")
    sha=$(sha256sum "$bin" 2>/dev/null | awk '{print $1}')
    size=$(stat -c %s "$bin" 2>/dev/null || echo 0)
    printf '%s\t%s\t%s\t%s\t%s\n' "$label" "$bin" "$real" "$sha" "$size" >> "$BINS"
done

echo "== perf_draws_ab : $OUT"
echo "== capture $CAPTURE | reps $REPS | cycles $CYCLES | timeout ${TIMEOUT}s | ref $REF"
echo "== binaires : ${LABELS[*]}"
for i in "${!LABELS[@]}"; do
    ln=$(awk -F'\t' -v l="${LABELS[$i]}" '$1==l{print $4}' "$BINS")
    echo "   ${LABELS[$i]} = ${PATHS[$i]} sha256 ${ln:0:12}"
done
load=$(cut -d' ' -f1 /proc/loadavg 2>/dev/null || echo na)
echo "== debut $(date -u '+%Y-%m-%dT%H:%M:%SZ') load1=$load nproc=$(nproc 2>/dev/null || echo ?)"

failures=0
for ((cycle=0; cycle<CYCLES; cycle++)); do
    ORDER=()
    for ((i=0; i<${#LABELS[@]}; i++)); do ORDER+=("$i"); done
    # --alternate inverse l'ordre aux tours impairs (A B / B A) : le tournoi
    # strict A B A B laisse un biais de position (B toujours apres A).
    if [ "$ALTERNATE" -eq 1 ] && [ $((cycle % 2)) -eq 1 ]; then
        REV=()
        for ((i=${#ORDER[@]}-1; i>=0; i--)); do REV+=("${ORDER[$i]}"); done
        ORDER=("${REV[@]}")
    fi
    for i in "${ORDER[@]}"; do
        label=${LABELS[$i]}; bin=${PATHS[$i]}
        csv="$RUNS/${label}.c${cycle}.csv"
        log="$RUNS/${label}.c${cycle}.log"
        sclk="$RUNS/${label}.c${cycle}.sclk"
        rm -f "$csv" "$log" "$sclk"
        : > "$sclk"
        if [ -n "$SCLK" ]; then
            ( while :; do printf '%s %s\n' "$(date +%s)" "$(clock_mhz)" >> "$sclk"; sleep 0.4; done ) &
            SPID=$!
        else
            SPID=""
        fi
        load=$(cut -d' ' -f1 /proc/loadavg 2>/dev/null || echo na)
        t0=$(date +%s)
        echo "-- [$(date -u +%H:%M:%S)] cycle $((cycle+1))/$CYCLES  $label  load1=$load"
        (
            cd "$WORKDIR" || exit 97
            env "${EXTRA_ENV[@]}" \
                PS3BASE_DRAW_REPLAY="$CAPTURE" \
                PS3BASE_DRAW_REPLAY_REPS="$REPS" \
                PS3BASE_DRAW_REPLAY_CSV="$csv" \
                timeout "$TIMEOUT" "$bin"
        ) >"$log" 2>&1
        rc=$?
        t1=$(date +%s)
        if [ -n "${SPID:-}" ]; then kill "$SPID" 2>/dev/null; wait "$SPID" 2>/dev/null; fi
        if [ "$rc" -ne 0 ] || [ ! -s "$csv" ]; then
            failures=$((failures + 1))
            echo "!! $label cycle $cycle : rc=$rc csv=$([ -s "$csv" ] && echo ok || echo missing) (log $log)" >&2
        fi
        printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
            "$label" "$cycle" "$bin" "$csv" "$log" "$rc" "$t0" "$t1" "$load" "$sclk" >> "$MANIFEST"
    done
done

echo "== fin $(date -u '+%Y-%m-%dT%H:%M:%SZ') load1=$(cut -d' ' -f1 /proc/loadavg 2>/dev/null || echo na) echecs=$failures"

[ -f "$HERE/perf_draws_ab.py" ] || die "parseur absent: $HERE/perf_draws_ab.py"
"$PY" "$HERE/perf_draws_ab.py" --out "$OUT"
prc=$?
[ "$prc" -eq 0 ] || die "agregation en echec (rc=$prc)"
[ "$failures" -eq 0 ] || exit 1
exit 0
