#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

echo "[run_all] === bench_insert ==="
"${SCRIPT_DIR}/run_all_insert.sh" "$@"

echo "[run_all] === bench_remove ==="
"${SCRIPT_DIR}/run_all_remove.sh" "$@"

echo "[run_all] === bench_find ==="
"${SCRIPT_DIR}/run_all_find.sh" "$@"

echo "[run_all] all benchmarks finished."
