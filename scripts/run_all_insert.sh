#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

: "${BENCH_BIN:=./build/bench_insert}"   # можно переопределить BENCH_BIN снаружи

echo "[wrap_insert] BENCH=${BENCH_BIN}"
BENCH="${BENCH_BIN}" "${SCRIPT_DIR}/run_flamegraph.sh" "$@"
BENCH="${BENCH_BIN}" "${SCRIPT_DIR}/run_lat.sh"        "$@"
BENCH="${BENCH_BIN}" "${SCRIPT_DIR}/run_perf_stats.sh" "$@"

echo "[wrap_insert] done."
