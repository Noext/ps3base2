#!/bin/bash
# Balayage des politiques de chunked-submit, A/B dans la meme minute.
# Usage : tools/perf_chunks_sweep.sh [--points="75 150 300 400 600 800"] [--runs=3]
#        [--mode=gpu|cpu] [--fence=0|1] [--draws=2224] [--frames=30]
#        [--bytes=0] [--us=0] [--outdir=DIR] [--label=draws]
# Chaque run est un processus neuf : la politique (PS3BASE_WGPU_CHUNK_*) est lue
# une fois au premier draw (statique paresseuse), donc une valeur par processus.
# Par defaut seul le budget DRAWS varie ; --bytes / --us isolent les autres.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${BIN:-$ROOT/build-bench/perf_chunks_bench}"
POINTS="75 150 300 400 600 800"
RUNS=3; MODE=gpu; FENCE=0; DRAWS=2224; FRAMES=30; OUTDIR="${OUTDIR:-$ROOT/build-bench}"
BYTES=0; US=0; LABEL=draws
for a in "$@"; do
  case "$a" in
    --points=*) POINTS="${a#--points=}" ;;
    --runs=*) RUNS="${a#--runs=}" ;;
    --mode=*) MODE="${a#--mode=}" ;;
    --fence=*) FENCE="${a#--fence=}" ;;
    --draws=*) DRAWS="${a#--draws=}" ;;
    --frames=*) FRAMES="${a#--frames=}" ;;
    --bytes=*) BYTES="${a#--bytes=}" ;;
    --us=*) US="${a#--us=}" ;;
    --outdir=*) OUTDIR="${a#--outdir=}" ;;
    --label=*) LABEL="${a#--label=}" ;;
  esac
done
export PS3BASE_WGPU=1 PS3BASE_CALL_COUNTERS=1  # pas de LEDGER_PROBE : mesure de production
export PS3BASE_WGPU_BACKEND=vulkan
export DISPLAY="${DISPLAY:-:0}"
export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-harbor}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/harbor-display}"
if [ "$MODE" = cpu ]; then
  export LIBGL_ALWAYS_SOFTWARE=1
  export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
else
  export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.json
fi
mkdir -p "$OUTDIR"
ALL="$OUTDIR/chunks_${LABEL}_${MODE}_fence${FENCE}.csv"
: > "$ALL"
HEADER_WRITTEN=0
echo "loadavg $(cut -d' ' -f1-3 /proc/loadavg) bytes=$BYTES us=$US"
for r in $(seq 1 "$RUNS"); do
  for point in $POINTS; do
    out="$OUTDIR/chunk_${LABEL}_${MODE}_f${FENCE}_${point}_r${r}.csv"
    echo "=== run $r point $point ==="
    PS3BASE_WGPU_CHUNK_DRAWS="$point" PS3BASE_WGPU_CHUNK_BYTES="$BYTES" PS3BASE_WGPU_CHUNK_US="$US" \
      "$BIN" --mode="$MODE" --draws="$DRAWS" --frames="$FRAMES" --reps=1 --fence="$FENCE" --out="$out" | tail -2
    if [ "$HEADER_WRITTEN" = 0 ]; then head -1 "$out" > "$ALL"; HEADER_WRITTEN=1; fi
    tail -n +2 "$out" >> "$ALL"
  done
done
echo "=== $ALL ==="
cat "$ALL"
