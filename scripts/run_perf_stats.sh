#!/usr/bin/env bash
set -euo pipefail

BENCH=${BENCH:-./build/bench_insert}
BENCH_FILTER=${BENCH_FILTER:-BM_.*}   # какие тесты запускать
CPU=${CPU:-2}                                 # пин на ядро (оставь пустым, чтобы не пиновать)
MIN_TIME=${BENCH_MIN_TIME:-1s}
REPS=${BENCH_REPS:-1}                         # repetitions для Google Benchmark
PERF_REPS=${PERF_REPS:-1}                     # -r для perf stat (среднее по нескольким прогонам)
SLEEP_BETWEEN=${SLEEP_BETWEEN:-0.1}

OUT_DIR=${OUT_DIR:-out_perf}
JSON_DIR=${JSON_DIR:-$OUT_DIR/json}
PERF_DIR=${PERF_DIR:-$OUT_DIR/perf}
SUM_CSV=${SUM_CSV:-$OUT_DIR/perf_summary.csv}

# тот же набор событий, что у тебя
PERF_EVENTS=${PERF_EVENTS:-cycles,instructions,branches,branch-misses,L1-dcache-loads,L1-dcache-load-misses,LLC-loads,LLC-load-misses}

mkdir -p "$OUT_DIR" "$JSON_DIR" "$PERF_DIR"

# список тестов
mapfile -t TESTS < <("$BENCH" --benchmark_filter="$BENCH_FILTER" --benchmark_list_tests | tr -d '\r')
if [[ ${#TESTS[@]} -eq 0 ]]; then
  echo "Нет тестов по фильтру: $BENCH_FILTER"
  exit 1
fi

# заголовок сводной таблицы
if [[ ! -s "$SUM_CSV" ]]; then
  echo "test,scenario,N,cycles,instructions,IPC,branches,branch_miss_rate,l1d_miss_rate,llc_miss_rate" > "$SUM_CSV"
fi

# опциональный пин
pin=()
[[ -n "${CPU}" ]] && pin=(taskset -c "$CPU")

# мягкие приоритеты
io_prio=(ionice -c3)
cpu_prio=(nice -n 15)

for T in "${TESTS[@]}"; do
  echo "[run] $T"
  safe="${T//\//_}"
  perf_csv="$PERF_DIR/perf_${safe}.csv"
  json_out="$JSON_DIR/bench_${safe}.json"

  # perf stat → CSV (-x,) без разделителей тысяч (--no-big-num); -r = повторы
  "${io_prio[@]}" "${cpu_prio[@]}" \
  setarch "$(uname -m)" -R \
  "${pin[@]}" \
  perf stat --no-big-num -x, -o "$perf_csv" ${PERF_REPS:+-r "$PERF_REPS"} \
    -e "$PERF_EVENTS" -- \
    "$BENCH" \
      --benchmark_filter="^${T}$" \
      --benchmark_min_time="$MIN_TIME" \
      --benchmark_repetitions="$REPS" \
      --benchmark_report_aggregates_only=true \
      --benchmark_out="$json_out" \
      --benchmark_out_format=json || true

  # извлечём scenario и N из имени теста
  scen="NA"; N="NA"
  if [[ "$T" =~ BM_Insert_([A-Za-z]+)/([0-9]+) ]]; then
    scen="${BASH_REMATCH[1]}"; N="${BASH_REMATCH[2]}"
  fi

  # mawk-совместимая агрегация без функций
  row=$(awk -F, '
    {
      ev=$3; gsub(/^[ \t]+|[ \t]+$/, "", ev);
      val=$1; gsub(/^[ \t]+|[ \t]+$/, "", val);
      if (val ~ /^</) val=0;            # "<not counted>" → 0
      v=val+0;
      sum[ev]+=v; cnt[ev]++
    }
    END{
      # средние по повторениям perf (-r)
      cycles=(cnt["cycles"]? sum["cycles"]/cnt["cycles"] : 0);
      instr=(cnt["instructions"]? sum["instructions"]/cnt["instructions"] : 0);
      branches=(cnt["branches"]? sum["branches"]/cnt["branches"] : 0);
      brmiss=(cnt["branch-misses"]? sum["branch-misses"]/cnt["branch-misses"] : 0);
      l1ld=(cnt["L1-dcache-loads"]? sum["L1-dcache-loads"]/cnt["L1-dcache-loads"] : 0);
      l1ldm=(cnt["L1-dcache-load-misses"]? sum["L1-dcache-load-misses"]/cnt["L1-dcache-load-misses"] : 0);
      llcl=(cnt["LLC-loads"]? sum["LLC-loads"]/cnt["LLC-loads"] : 0);
      llclm=(cnt["LLC-load-misses"]? sum["LLC-load-misses"]/cnt["LLC-load-misses"] : 0);

      ipc = (cycles>0 ? instr/cycles : 0);
      br_rate = (branches>0 ? brmiss/branches : 0);
      l1_rate = (l1ld>0 ? l1ldm/l1ld : 0);
      llc_rate = (llcl>0 ? llclm/llcl : 0);

      printf("%.0f,%.0f,%.6f,%.0f,%.6f,%.6f,%.6f\n",
             cycles, instr, ipc, branches, br_rate, l1_rate, llc_rate);
    }' "$perf_csv")

  echo "$T,$scen,$N,$row" >> "$SUM_CSV"

  sleep "$SLEEP_BETWEEN"
done

echo
echo "[ok] Сырые perf CSV:   $PERF_DIR/perf_*.csv"
echo "[ok] JSON GB:         $JSON_DIR/bench_*.json"
echo "[ok] Сводка:          $SUM_CSV"
