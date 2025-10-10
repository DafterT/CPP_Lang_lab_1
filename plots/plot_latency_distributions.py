#!/usr/bin/env python3
"""Visualise latency distributions dumped by benchmark executables.

The benchmarks produced by ``scripts/run_lat.sh`` store per-operation latency
samples as CSV files in a directory (``lat_out/lat`` by default). Each CSV file
contains a single column of integer timestamp deltas measured either in TSC
in nanoseconds on non-x86 platforms. The file name encodes the
benchmark case (e.g. ``BM_Insert_Worst_65536__worst_N65536.csv``).

This helper script scans the directory, parses the samples and renders one PNG
with a histogram and an empirical cumulative distribution function for every
CSV file. The plots can then be used to satisfy the task requirement of
presenting latency distributions for best/average/worst inputs.
"""
from __future__ import annotations

import argparse
import csv
import math
from dataclasses import dataclass, field  # NEW: field
from pathlib import Path
import re
from typing import Dict, Iterable, Tuple

import matplotlib.pyplot as plt
import numpy as np


def _parse_bins(value: str):
    if value.lower() == "auto":
        return "auto"
    bins = int(value)
    if bins <= 0:
        raise argparse.ArgumentTypeError("--bins must be positive or 'auto'")
    return bins


@dataclass
class RunningSummary:
    total: float = 0.0
    count: int = 0
    min_val: float = math.inf
    max_val: float = -math.inf
    median_vals: list[float] = field(default_factory=list) 

    def ingest(self, samples: np.ndarray) -> None:
        if samples.size == 0:
            return
        self.total += float(samples.sum())
        self.count += int(samples.size)
        sample_min = float(samples.min())
        sample_max = float(samples.max())
        if sample_min < self.min_val:
            self.min_val = sample_min
        if sample_max > self.max_val:
            self.max_val = sample_max
        self.median_vals.append(float(np.median(samples)))

    @property
    def mean(self) -> float:
        if self.count == 0:
            return math.nan
        return self.total / self.count

    @property
    def median(self) -> float: 
        if not self.median_vals:
            return math.nan
        return float(np.median(self.median_vals))


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "lat_dir",
        type=Path,
        help="Directory with latency CSV dumps (e.g. lat_out/lat)",
    )
    parser.add_argument(
        "--out",
        dest="out_dir",
        type=Path,
        default=Path("lat_out/plots"),
        help="Directory where PNG plots will be written (default: lat_out/plots)",
    )
    parser.add_argument(
        "--bins",
        type=_parse_bins,
        default="auto",
        help="Histogram bin count or 'auto' for adaptive binning (default: auto)",
    )
    parser.add_argument(
        "--log",
        action="store_true",
        help="Use logarithmic scale for the X axis (helps when tails are long)",
    )
    parser.add_argument(
        "--summary-dir",
        type=Path,
        default=Path("lat_out/plots/scenario_summaries"),
        help=(
            "Directory where per-scenario min/mean/max charts will be saved "
            "(default: lat_out/plots/scenario_summaries)"
        ),
    )
    return parser.parse_args()


def iter_csv_files(lat_dir: Path) -> Iterable[Path]:
    if not lat_dir.exists():
        raise SystemExit(f"Latency directory '{lat_dir}' does not exist")
    yield from sorted(f for f in lat_dir.iterdir() if f.suffix == ".csv")


def read_samples(path: Path) -> Tuple[np.ndarray, str]:
    def _values() -> Iterable[int]:
        with path.open("r", newline="") as fh:
            reader = csv.reader(fh)
            for row in reader:
                if not row:
                    continue
                try:
                    yield int(row[0])
                except ValueError as exc:  # pragma: no cover - defensive
                    raise ValueError(f"Failed to parse line {row!r} in {path}") from exc

    data = np.fromiter(_values(), dtype=np.int64)
    if data.size == 0:
        raise ValueError(f"No samples found in {path}")
    title = path.stem.replace("__", " — ")
    return data, title


def trimmed_range(values: np.ndarray) -> Tuple[float, float]:
    if values.size == 0:
        return 0.0, 1.0
    if values.size < 2:
        v = float(values[0])
        delta = max(1.0, 0.05 * abs(v) if v else 1.0)
        return v - delta, v + delta
    low, high = np.percentile(values, [0.5, 99.5])
    if not np.isfinite(low) or not np.isfinite(high) or low == high:
        low = float(values.min())
        high = float(values.max())
    if low == high:
        delta = max(1.0, 0.05 * abs(low) if low else 1.0)
        low -= delta
        high += delta
    return float(low), float(high)


def parse_metadata(path: Path) -> Tuple[str, str, int] | None:
    stem = path.stem
    prefix = stem.split("__", 1)[0]
    parts = prefix.split("_")
    if len(parts) < 3:
        return None
    try:
        size = int(parts[-1])
    except ValueError:
        return None
    scenario_key = "_".join(parts[1:-1]) or parts[1]
    display_name = scenario_key.replace("_", " ")
    return scenario_key, display_name, size


def plot_distribution(
    samples: np.ndarray,
    title: str,
    bins,
    out_path: Path,
    log_scale: bool,
) -> None:
    samples_sorted = np.sort(samples)
    n = samples_sorted.size
    percent_range = trimmed_range(samples_sorted)
    in_window = (samples_sorted >= percent_range[0]) & (samples_sorted <= percent_range[1])
    focus = samples_sorted[in_window]
    if focus.size == 0:
        focus = samples_sorted
        percent_range = trimmed_range(focus)

    fig, (ax_hist, ax_cdf) = plt.subplots(2, 1, figsize=(8, 6), sharex=True)
    fig.suptitle(title)

    ax_hist.hist(
        focus,
        bins=bins,
        density=True,
        color="#1f77b4",
        alpha=0.75,
        edgecolor="black",
    )
    ax_hist.set_ylabel("Probability density")
    ax_hist.grid(True, linestyle=":", linewidth=0.5)

    ys = np.linspace(1.0 / n, 1.0, n)
    ax_cdf.plot(samples_sorted, ys, color="#d62728")
    ax_cdf.set_ylabel("CDF")
    ax_cdf.set_xlabel("Latency (tick)")
    ax_cdf.set_ylim(0.0, 1.0)
    ax_cdf.grid(True, linestyle=":", linewidth=0.5)

    lower, upper = percent_range
    if log_scale:
        ax_hist.set_xscale("log")
        ax_cdf.set_xscale("log")
        lower = max(lower, np.nextafter(0.0, 1.0))
    if upper <= lower:
        delta = max(1.0, 0.05 * abs(lower) if lower else 1.0)
        upper = lower + delta
    ax_hist.set_xlim((lower, upper))
    ax_cdf.set_xlim((lower, upper))

    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path)
    plt.close(fig)


def _plot_metric_curve(
    sizes: Iterable[int],
    values: Iterable[float],
    label: str,
    title: str,
    out_path: Path,
) -> None:
    sizes_list = list(sizes)
    values_list = list(values)
    if not sizes_list:
        return
    fig, ax = plt.subplots(figsize=(8, 5))
    ax.plot(sizes_list, values_list, marker="o", label=label)
    ax.set_xlabel("Problem size N")
    ax.set_ylabel("Latency per operation (tick)")
    ax.set_xscale("log", base=2)
    ax.grid(True, linestyle=":", linewidth=0.5)
    ax.legend()
    ax.set_title(title)
    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path)
    plt.close(fig)


def _sanitize_folder_name(name: str) -> str:
    safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", name.strip())
    return safe or "scenario"


def _plot_line_chart(
    sizes: Iterable[int],
    series: Dict[str, Iterable[float]],
    title: str,
    out_path: Path,
) -> None:
    size_list = list(sizes)
    if not size_list:
        return
    fig, ax = plt.subplots(figsize=(8, 5))
    for label, values in series.items():
        ax.plot(size_list, list(values), marker="o", label=label)
    ax.set_xlabel("Problem size N")
    ax.set_ylabel("Latency per operation (tick)")
    ax.set_xscale("log", base=2)
    ax.grid(True, linestyle=":", linewidth=0.5)
    ax.legend()
    ax.set_title(title)
    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path)
    plt.close(fig)


def plot_scenario_summaries(
    scenario_stats: Dict[str, Dict[int, RunningSummary]],
    scenario_labels: Dict[str, str],
    out_dir: Path,
) -> None:
    if not scenario_stats:
        return
    out_dir.mkdir(parents=True, exist_ok=True)
    for scenario, by_size in sorted(scenario_stats.items()):
        items = sorted(by_size.items())
        if not items:
            continue
        sizes = [size for size, _ in items]
        mins = [stat.min_val for _, stat in items]
        maxs = [stat.max_val for _, stat in items]
        means = [stat.mean for _, stat in items]
        medians = [stat.median for _, stat in items]  # NEW: collect medians

        label = scenario_labels.get(scenario, scenario.replace("_", " "))
        scenario_folder = out_dir / _sanitize_folder_name(scenario)

        combined_dir = scenario_folder / "min_mean_max"
        _plot_line_chart(
            sizes,
            {
                "min latency": mins,
                "mean latency": means,
                "max latency": maxs,
            },
            label,
            combined_dir / "plot.png",
        )
        combined_path = combined_dir / "plot.png"
        print(f"[ok] scenario summary -> {combined_path}")

        min_mean_dir = scenario_folder / "min_mean"
        _plot_line_chart(
            sizes,
            {
                "min latency": mins,
                "mean latency": means,
            },
            f"{label} — min & mean",
            min_mean_dir / "plot.png",
        )
        print(f"[ok] min/mean chart -> {min_mean_dir / 'plot.png'}")

        metric_dir = scenario_folder / "individual"
        _plot_metric_curve(
            sizes, mins, "min latency", f"{label} — min", metric_dir / "min" / "plot.png"
        )
        _plot_metric_curve(
            sizes,
            means,
            "mean latency",
            f"{label} — mean",
            metric_dir / "mean" / "plot.png",
        )
        _plot_metric_curve(
            sizes, maxs, "max latency", f"{label} — max", metric_dir / "max" / "plot.png"
        )
        _plot_metric_curve(
            sizes,
            medians,
            "median latency",
            f"{label} — median",
            metric_dir / "median" / "plot.png",
        )
        print(f"[ok] individual charts -> {metric_dir}")


def _collect_operation_series(
    scenario_stats: Dict[str, Dict[int, RunningSummary]],
    scenario_labels: Dict[str, str],
    operation: str,
):
    """Собрать по операции (например, 'Insert') серии для метрик по всем вариантам
    (Worst/Best/Average и т.п.), выровняв по объединённому множеству размеров N.
    Возвращает (sizes, series_by_metric) или None, если такой операции нет.
    """
    op_lower = operation.lower()
    keys = [
        k for k in scenario_stats.keys()
        if k.split("_", 1)[0].lower() == op_lower
    ]
    if not keys:
        return None

    # Объединённый и отсортированный набор размеров
    size_set = set()
    for k in keys:
        size_set.update(scenario_stats[k].keys())
    sizes = sorted(size_set)

    def values_for(scen_key: str, metric: str) -> list[float]:
        by_size = scenario_stats[scen_key]
        vals: list[float] = []
        for n in sizes:
            stat = by_size.get(n)
            if stat is None:
                vals.append(math.nan)
            else:
                if metric == "min":
                    vals.append(stat.min_val)
                elif metric == "mean":
                    vals.append(stat.mean)
                elif metric == "max":
                    vals.append(stat.max_val)
                elif metric == "median":
                    vals.append(stat.median)
                else:  # pragma: no cover
                    vals.append(math.nan)
        return vals

    series_by_metric: Dict[str, Dict[str, list[float]]] = {}
    for metric in ("min", "mean", "max", "median"):
        series: Dict[str, list[float]] = {}
        for k in sorted(keys):
            label = scenario_labels.get(k, k.replace("_", " "))
            series[label] = values_for(k, metric)
        series_by_metric[metric] = series

    return sizes, series_by_metric


def plot_operation_aggregates(
    scenario_stats: Dict[str, Dict[int, RunningSummary]],
    scenario_labels: Dict[str, str],
    out_dir: Path,
    operation: str = "Insert",
) -> None:
    """Построить сводные графики по операции (например, Insert) для всех её вариантов."""
    collected = _collect_operation_series(scenario_stats, scenario_labels, operation)
    if collected is None:
        return
    sizes, series_by_metric = collected

    op_folder = out_dir / _sanitize_folder_name(f"{operation}_overall")
    op_folder.mkdir(parents=True, exist_ok=True)

    # 1) Общий график с min/mean/max для всех вариантов (много серий — по 3 на вариант)
    combo_mmm: Dict[str, Iterable[float]] = {}
    for label, vals in series_by_metric["min"].items():
        combo_mmm[f"{label} — min"] = vals
    for label, vals in series_by_metric["mean"].items():
        combo_mmm[f"{label} — mean"] = vals
    for label, vals in series_by_metric["max"].items():
        combo_mmm[f"{label} — max"] = vals

    _plot_line_chart(
        sizes,
        combo_mmm,
        f"{operation} — min/mean/max (all variants)",
        op_folder / "min_mean_max" / "plot.png",
    )
    print(f"[ok] {operation.lower()} overall -> {op_folder / 'min_mean_max' / 'plot.png'}")

    # 2) Общий график min & mean (по 2 серии на вариант)
    combo_mm: Dict[str, Iterable[float]] = {}
    for label, vals in series_by_metric["min"].items():
        combo_mm[f"{label} — min"] = vals
    for label, vals in series_by_metric["mean"].items():
        combo_mm[f"{label} — mean"] = vals

    _plot_line_chart(
        sizes,
        combo_mm,
        f"{operation} — min & mean (all variants)",
        op_folder / "min_mean" / "plot.png",
    )
    print(f"[ok] {operation.lower()} min/mean overall -> {op_folder / 'min_mean' / 'plot.png'}")

    # 3) Индивидуальные графики по каждой метрике, где серии — это варианты (Worst/Best/Average)
    for metric in ("min", "mean", "max", "median"):
        _plot_line_chart(
            sizes,
            series_by_metric[metric],
            f"{operation} — {metric} (all variants)",
            op_folder / "individual" / metric / "plot.png",
        )
    print(f"[ok] {operation.lower()} individual overall -> {op_folder / 'individual'}")


def main() -> None:
    args = parse_args()
    out_dir: Path = args.out_dir
    scenario_dir: Path = args.summary_dir
    scenario_stats: Dict[str, Dict[int, RunningSummary]] = {}
    scenario_labels: Dict[str, str] = {}
    for csv_path in iter_csv_files(args.lat_dir):
        samples, title = read_samples(csv_path)
        safe_name = csv_path.stem
        out_path = out_dir / f"{safe_name}.png"
        plot_distribution(samples, title, args.bins, out_path, args.log)
        print(f"[ok] {csv_path.name} -> {out_path}")
        meta = parse_metadata(csv_path)
        if meta is None:
            continue
        scenario_key, display_name, size = meta
        scenario_labels.setdefault(scenario_key, display_name)
        summary_map = scenario_stats.setdefault(scenario_key, {})
        summary = summary_map.get(size)
        if summary is None:
            summary = RunningSummary()
            summary_map[size] = summary
        summary.ingest(samples)

    plot_scenario_summaries(scenario_stats, scenario_labels, scenario_dir)

    # NEW: сводные графики по операции вставки (Worst/Best/Average вместе)
    plot_operation_aggregates(scenario_stats, scenario_labels, scenario_dir, operation="Insert")



if __name__ == "__main__":
    main()
