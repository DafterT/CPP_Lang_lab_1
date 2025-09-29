#!/usr/bin/env bash
set -euo pipefail

BENCH=${BENCH:-./build/bench_find}
BENCH_FILTER=${BENCH_FILTER:-BM_.*}   # что запускать
CPU=${CPU:-2}                                # пин на ядро (или оставь пустым, чтобы не пиновать)

OUT_DIR=${OUT_DIR:-lat_out}                  # корневая папка вывода
LAT_DIR=${LAT_DIR:-$OUT_DIR/lat}             # куда класть CSV с латентностями
JSON_DIR=${JSON_DIR:-$OUT_DIR/json}          # куда класть JSON от GB

SAMPLE_EVERY=${BENCH_SAMPLE_EVERY:-1}        # 1=каждую вставку (увеличь до 4/8 если тяжко)
MIN_TIME=${BENCH_MIN_TIME:-1s}               # например 300ms..1s
REPS=${BENCH_REPS:-1}                        # повторы
SLEEP_BETWEEN=${SLEEP_BETWEEN:-0.1}          # пауза между кейсами

mkdir -p "$LAT_DIR" "$JSON_DIR"

# Получаем список кейсов от Google Benchmark
mapfile -t TESTS < <("$BENCH" --benchmark_filter="$BENCH_FILTER" --benchmark_list_tests | tr -d '\r')
if [[ ${#TESTS[@]} -eq 0 ]]; then
  echo "Нет тестов по фильтру: $BENCH_FILTER"
  exit 1
fi

# Опционально пин на CPU
pin=()
[[ -n "${CPU}" ]] && pin=(taskset -c "$CPU")

# Мягкие приоритеты для CPU и диска
io_prio=(ionice -c3)
cpu_prio=(nice -n 15)

for T in "${TESTS[@]}"; do
  echo "[run] $T"
  safe_name="${T//\//_}"  # 'BM_Insert_Best/4096' -> 'BM_Insert_Best_4096'

  # --- запоминаем уже существующие CSV, чтобы понять, какие появились ---
  declare -A before=()
  shopt -s nullglob
  for f in "$LAT_DIR"/*.csv; do
    base=$(basename "$f")
    before["$base"]=1
  done
  shopt -u nullglob

  "${io_prio[@]}" "${cpu_prio[@]}" \
  setarch "$(uname -m)" -R \
  "${pin[@]}" \
  env MALLOC_ARENA_MAX=1 BENCH_LAT_DIR="$LAT_DIR" BENCH_SAMPLE_EVERY="$SAMPLE_EVERY" \
    "$BENCH" \
      --benchmark_filter="^${T}$" \
      --benchmark_min_time="$MIN_TIME" \
      --benchmark_repetitions="$REPS" \
      --benchmark_report_aggregates_only=true \
      --benchmark_out="$JSON_DIR/bench_${safe_name}.json" \
      --benchmark_out_format=json || true

  # --- переименовываем только НОВЫЕ CSV, добавляя префикс с именем бенча ---
  shopt -s nullglob
  for f in "$LAT_DIR"/*.csv; do
    base=$(basename "$f")
    if [[ -z "${before[$base]+x}" ]]; then
      new="${LAT_DIR}/${safe_name}__${base}"
      mv -f -- "$f" "$new"
      echo "  csv: $(basename "$new")"
    fi
  done
  shopt -u nullglob

  sleep "$SLEEP_BETWEEN"
done

echo "Готово. CSV в '$LAT_DIR/', JSON в '$JSON_DIR/' (корневая папка: '$OUT_DIR')."
