#!/usr/bin/env bash
set -euo pipefail

BENCH=${BENCH:-./build/bench_remove}
BENCH_FILTER=${BENCH_FILTER:-BM_.*}
CPU=${CPU:-2}
MIN_TIME=${BENCH_MIN_TIME:-1s}
REPS=${BENCH_REPS:-1}
SLEEP_BETWEEN=${SLEEP_BETWEEN:-0.1}

OUT_DIR=${OUT_DIR:-flame_out}
DATA_DIR=${DATA_DIR:-$OUT_DIR/data}
SVG_DIR=${SVG_DIR:-$OUT_DIR/svg}

PERF_FREQ=${PERF_FREQ:-1000}
PERF_EVENT=${PERF_EVENT:-cycles:u}
CALLGRAPH=${CALLGRAPH:-dwarf}
# ---- locate FlameGraph robustly (handles sudo) ----
find_fg_dir() {
  # 1) explicit env
  [[ -n "${FLAMEGRAPH_DIR:-}" && -x "${FLAMEGRAPH_DIR}/stackcollapse-perf.pl" && -x "${FLAMEGRAPH_DIR}/flamegraph.pl" ]] && { echo "$FLAMEGRAPH_DIR"; return; }
  # 2) in PATH
  if sc=$(command -v stackcollapse-perf.pl 2>/dev/null); then
    local d; d=$(dirname "$sc"); [[ -x "$d/flamegraph.pl" ]] && { echo "$d"; return; }
  fi
  # 3) common locations (respect real user under sudo)
  local user_home="$HOME"
  if [[ -n "${SUDO_USER:-}" ]]; then
    user_home=$(getent passwd "$SUDO_USER" | awk -F: '{print $6}')
    [[ -z "$user_home" ]] && user_home="/home/$SUDO_USER"
  fi
  for d in \
    "$user_home/FlameGraph" \
    "$user_home/.local/share/FlameGraph" \
    "/usr/local/share/FlameGraph" \
    "/usr/share/FlameGraph"
  do
    [[ -x "$d/stackcollapse-perf.pl" && -x "$d/flamegraph.pl" ]] && { echo "$d"; return; }
  done
  echo ""
}

FG_DIR=$(find_fg_dir)
if [[ -z "$FG_DIR" ]]; then
  echo "Не найден FlameGraph. Укажи FLAMEGRAPH_DIR=/path/to/FlameGraph или установи его (git clone https://github.com/brendangregg/FlameGraph)." >&2
  exit 1
fi
FG_STACK="$FG_DIR/stackcollapse-perf.pl"
FG_FLAME="$FG_DIR/flamegraph.pl"

mkdir -p "$DATA_DIR" "$SVG_DIR"

# список тестов
mapfile -t TESTS < <("$BENCH" --benchmark_filter="$BENCH_FILTER" --benchmark_list_tests | tr -d '\r')
[[ ${#TESTS[@]} -eq 0 ]] && { echo "Нет тестов по фильтру: $BENCH_FILTER"; exit 1; }

# pin (optional)
pin=()
[[ -n "${CPU}" ]] && pin=(taskset -c "$CPU")

# приоритеты
io_prio=(ionice -c3)
cpu_prio=(nice -n 15)

for T in "${TESTS[@]}"; do
  echo "[flame] $T"
  safe="${T//\//_}"
  datafile="$DATA_DIR/perf_${safe}.data"
  svgfile="$SVG_DIR/flame_${safe}.svg"

  "${io_prio[@]}" "${cpu_prio[@]}" \
  setarch "$(uname -m)" -R \
  "${pin[@]}" \
  perf record -o "$datafile" -F "$PERF_FREQ" -g --call-graph "$CALLGRAPH" \
    -e "$PERF_EVENT" -- \
    "$BENCH" \
      --benchmark_filter="^${T}$" \
      --benchmark_min_time="$MIN_TIME" \
      --benchmark_repetitions="$REPS" \
      --benchmark_report_aggregates_only=true

  perf script -i "$datafile" | "$FG_STACK" | "$FG_FLAME" --title "$T" > "$svgfile"
  echo "  -> $svgfile"
  sleep "$SLEEP_BETWEEN"
done

echo -e "\n[ok] perf.data: $DATA_DIR\n[ok] SVG: $SVG_DIR"
