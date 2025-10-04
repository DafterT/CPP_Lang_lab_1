#!/usr/bin/env python3
"""Build visual summaries from ``scripts/run_perf_stats.sh`` outputs."""
from __future__ import annotations

import argparse
import csv
import math
import re
from collections import deque
from pathlib import Path
from typing import Deque, Dict, Iterable, List, Optional

import matplotlib.pyplot as plt
from dataclasses import dataclass
from collections import defaultdict


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "summary_csv",
        type=Path,
        help="CSV file created by run_perf_stats.sh (e.g. out_perf/perf_summary.csv)",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=Path("out_perf/plots"),
        help="Directory to store generated PNG charts",
    )
    return parser.parse_args()


NUM_PATTERN = re.compile(
    r"(?:^[+-]?\d+(?:[.,]\d+)?(?:e[+-]?\d+)?(?:[eE])?$)|(?:^NA$)",
    re.IGNORECASE,
)


def _normalise_number(token: str) -> str:
    token = token.strip()
    if token == "":
        return token
    if token.upper() == "NA":
        return "NA"
    # Accept stray trailing exponent markers ("0,381898e") by trimming the suffix.
    if token.lower().endswith("e") and token.lower() != "ne":
        token = token[:-1]
    return token


def _parse_float(token: str) -> Optional[float]:
    if not token or token == "NA":
        return None
    normalised = token.replace(",", ".")
    try:
        return float(normalised)
    except ValueError:
        if normalised.endswith(("e", "E")):
            try:
                return float(normalised[:-1])
            except ValueError:
                pass
        raise


def _derive_scenario(test_name: str) -> str:
    family = test_name.split("/")[0]
    if family.startswith("BM_"):
        family = family[3:]
    return family.replace("_", " ")


def _derive_size(test_name: str) -> Optional[int]:
    if "/" not in test_name:
        return None
    candidate = test_name.split("/")[-1]
    try:
        return int(candidate)
    except ValueError:
        return None


INTEGER_FIELDS = {"cycles", "instructions", "branches"}


def _reconstruct_numeric_fields(tokens: Iterable[str], fields: List[str]) -> List[str]:
    numbers: List[str] = []
    queue: Deque[str] = deque(t.strip() for t in tokens if t.strip() != "")
    for field in fields:
        if not queue:
            raise ValueError("Ran out of tokens while reconstructing numeric columns")
        if field in INTEGER_FIELDS:
            numbers.append(_normalise_number(queue.popleft()))
            continue

        buffer = [queue.popleft()]
        while True:
            candidate = ",".join(buffer)
            if NUM_PATTERN.fullmatch(candidate):
                if queue:
                    extended = f"{candidate},{queue[0]}"
                    if NUM_PATTERN.fullmatch(extended):
                        buffer.append(queue.popleft())
                        continue
                numbers.append(_normalise_number(candidate))
                break
            if not queue:
                raise ValueError(f"Failed to parse numeric field '{field}': {buffer}")
            buffer.append(queue.popleft())

    if queue:
        raise ValueError(f"Unparsed tokens remaining: {list(queue)}")
    return numbers


def load_summary(path: Path) -> List[Dict[str, Optional[float]]]:
    rows: List[Dict[str, Optional[float]]] = []
    with path.open("r", encoding="utf-8", newline="") as fh:
        reader = csv.reader(fh)
        header = next(reader, None)
        if header is None:
            raise ValueError(f"Summary file {path} is empty")
        for raw_row in reader:
            if not raw_row:
                continue
            row = [cell.strip() for cell in raw_row]
            if len(row) < 3:
                continue
            test = row[0]
            scenario = row[1] if len(row) > 1 else ""
            n_raw = row[2] if len(row) > 2 else ""
            numeric_tokens = row[3:]
            if not numeric_tokens:
                continue
            try:
                numbers = _reconstruct_numeric_fields(
                    numeric_tokens,
                    [
                        "cycles",
                        "instructions",
                        "IPC",
                        "branches",
                        "branch_miss_rate",
                        "l1d_miss_rate",
                        "llc_miss_rate",
                    ],
                )
            except ValueError as exc:
                raise ValueError(f"Malformed perf row: {','.join(raw_row)}") from exc
            row: Dict[str, Optional[float]] = {
                "test": test,
                "scenario": scenario if scenario != "NA" else _derive_scenario(test),
                "N": _parse_float(n_raw),
                "cycles": _parse_float(numbers[0]),
                "instructions": _parse_float(numbers[1]),
                "IPC": _parse_float(numbers[2]),
                "branches": _parse_float(numbers[3]),
                "branch_miss_rate": _parse_float(numbers[4]),
                "l1d_miss_rate": _parse_float(numbers[5]),
                "llc_miss_rate": _parse_float(numbers[6]),
            }
            if row["N"] is None:
                size = _derive_size(test)
                row["N"] = float(size) if size is not None else None
            rows.append(row)
    if not rows:
        raise ValueError(f"No data in {path}")
    return rows


def _safe_dir_name(value: str) -> str:
    safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", value.strip())
    return safe or "benchmark"


def plot_metric(
    rows: List[Dict[str, Optional[float]]],
    metric: str,
    ylabel: str,
    out_root: Path,
) -> None:
    grouped: Dict[str, List[Dict[str, Optional[float]]]] = defaultdict(list)
    for row in rows:
        value = row.get(metric)
        if value is None:
            continue
        scenario = row.get("scenario") or _derive_scenario(row["test"])
        grouped[scenario].append(row)

    for scenario, items in sorted(grouped.items()):
        sorted_items = sorted(
            items,
            key=lambda r: r.get("N") if r.get("N") is not None else math.inf,
        )
        labels = []
        values = []
        for row in sorted_items:
            size = row.get("N")
            if size is None:
                labels.append("N/A")
            else:
                labels.append(f"N={int(size)}")
            values.append(row[metric])

        width = max(6, 0.6 * len(labels))
        fig, ax = plt.subplots(figsize=(width, 4))
        bars = ax.bar(range(len(labels)), values, color="#1f77b4")
        ax.set_xticks(range(len(labels)), labels, rotation=45, ha="right")
        ax.set_ylabel(ylabel)
        ax.set_xlabel("Problem size N")
        ax.set_title(scenario)
        ax.grid(True, axis="y", linestyle=":", linewidth=0.5)

        for bar, value in zip(bars, values):
            ax.text(
                bar.get_x() + bar.get_width() / 2,
                bar.get_height(),
                f"{value:.3g}",
                ha="center",
                va="bottom",
                fontsize=8,
            )

        fig.tight_layout()
        out_dir = out_root / metric / _safe_dir_name(scenario)
        out_dir.mkdir(parents=True, exist_ok=True)
        out_path = out_dir / "plot.png"
        fig.savefig(out_path)
        plt.close(fig)
        print(f"[ok] {metric} -> {out_path}")


@dataclass
class CacheSummary:
    total_l1: float = 0.0
    total_llc: float = 0.0
    total_mem: float = 0.0
    samples: int = 0

    def ingest(self, l1: float, llc: float, mem: float) -> None:
        self.total_l1 += l1
        self.total_llc += llc
        self.total_mem += mem
        self.samples += 1

    @property
    def avg_l1(self) -> float:
        return self.total_l1 / self.samples if self.samples else math.nan

    @property
    def avg_llc(self) -> float:
        return self.total_llc / self.samples if self.samples else math.nan

    @property
    def avg_mem(self) -> float:
        return self.total_mem / self.samples if self.samples else math.nan


def plot_cache_memory(rows: List[Dict[str, Optional[float]]], out_dir: Path) -> None:
    grouped: Dict[str, Dict[int, CacheSummary]] = defaultdict(dict)
    for row in rows:
        scenario = row.get("scenario") or _derive_scenario(row["test"])
        size = row.get("N")
        instructions = row.get("instructions")
        l1_rate = row.get("l1d_miss_rate")
        llc_rate = row.get("llc_miss_rate")
        if size is None or instructions is None or l1_rate is None or llc_rate is None:
            continue
        size_int = int(size)
        l1_misses = instructions * l1_rate
        llc_misses = instructions * llc_rate
        summary = grouped.setdefault(scenario, {}).get(size_int)
        if summary is None:
            summary = CacheSummary()
            grouped[scenario][size_int] = summary
        summary.ingest(l1_misses, llc_misses, instructions)

    base_dir = out_dir / "cache_memory"
    base_dir.mkdir(parents=True, exist_ok=True)
    for scenario, by_size in sorted(grouped.items()):
        items = sorted(by_size.items())
        if not items:
            continue
        sizes = [size for size, _ in items]
        l1_vals = [stat.avg_l1 for _, stat in items]
        llc_vals = [stat.avg_llc for _, stat in items]
        mem_vals = [stat.avg_mem for _, stat in items]

        fig, ax1 = plt.subplots(figsize=(8, 5))
        ax1.plot(sizes, l1_vals, marker="o", label="L1D misses")
        ax1.plot(sizes, llc_vals, marker="o", label="LLC misses")
        ax1.set_xlabel("Problem size N")
        ax1.set_ylabel("Estimated misses (count)")
        ax1.set_xscale("log", base=2)
        ax1.grid(True, linestyle=":", linewidth=0.5)

        ax2 = ax1.twinx()
        ax2.plot(sizes, mem_vals, color="#ff7f0e", marker="s", label="Instructions (proxy for memory accesses)")
        ax2.set_ylabel("Instructions")

        lines, labels = ax1.get_legend_handles_labels()
        lines2, labels2 = ax2.get_legend_handles_labels()
        ax1.legend(lines + lines2, labels + labels2, loc="best")

        ax1.set_title(scenario)
        fig.tight_layout()
        scenario_dir = base_dir / _safe_dir_name(scenario)
        scenario_dir.mkdir(parents=True, exist_ok=True)
        out_path = scenario_dir / "plot.png"
        fig.savefig(out_path)
        plt.close(fig)
        print(f"[ok] cache/memory plot -> {out_path}")


def main() -> None:
    args = parse_args()
    rows = load_summary(args.summary_csv)

    plots = {
        "cycles": ("cycles", "CPU cycles"),
        "instructions": ("instructions", "Instructions"),
        "IPC": ("IPC", "Instructions per cycle"),
        "branch_miss_rate": ("branch_miss_rate", "Branch miss rate"),
        "l1d_miss_rate": ("l1d_miss_rate", "L1D miss rate"),
        "llc_miss_rate": ("llc_miss_rate", "LLC miss rate"),
    }
    for metric, (key, ylabel) in plots.items():
        plot_metric(rows, key, ylabel, args.out_dir)

    plot_cache_memory(rows, args.out_dir)


if __name__ == "__main__":
    main()