#!/usr/bin/env python3
"""Plot Google Benchmark timing results for the AVL dictionary.

The helper consumes one or more JSON files produced by Google Benchmark (for
example, ``lat_out/json/bench_BM_Insert_Best_4096.json`` created by
``scripts/run_lat.sh``) and generates line charts that show how the mean
``real_time`` changes with the problem size ``N`` for each benchmark family.
"""
from __future__ import annotations

import argparse
import json
from collections import defaultdict
from pathlib import Path
from typing import Dict, List, Tuple

import matplotlib.pyplot as plt


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "json",
        nargs="+",
        type=Path,
        help="Google Benchmark JSON files (e.g. lat_out/json/*.json)",
    )
    parser.add_argument(
        "--out",
        dest="out_path",
        type=Path,
        default=Path("lat_out/plots/gbench_times.png"),
        help="Where to save the combined plot (default: lat_out/plots/gbench_times.png)",
    )
    parser.add_argument(
        "--linear",
        action="store_true",
        help="Render the plot on linear axes instead of the default logarithmic scales",
    )
    return parser.parse_args()


def extract_points(json_path: Path) -> Dict[str, List[Tuple[int, float]]]:
    data = json.loads(json_path.read_text())
    points: Dict[str, List[Tuple[int, float]]] = defaultdict(list)
    for entry in data.get("benchmarks", []):
        name = entry.get("name", "")
        if not name:
            continue
        # Expect names like "BM_Insert_Average/4096"
        parts = name.split("/")
        if len(parts) < 2:
            continue
        family = parts[0]
        try:
            size = int(parts[1])
        except ValueError:
            continue
        real_time = float(entry.get("real_time", 0.0))
        points[family].append((size, real_time))
    for values in points.values():
        values.sort(key=lambda item: item[0])
    return points


def merge_points(json_files: List[Path]) -> Dict[str, List[Tuple[int, float]]]:
    merged: Dict[str, List[Tuple[int, float]]] = defaultdict(list)
    for json_path in json_files:
        per_file = extract_points(json_path)
        for family, values in per_file.items():
            merged[family].extend(values)
    for family in list(merged.keys()):
        merged[family].sort(key=lambda item: item[0])
    return merged


def plot_lines(
    points: Dict[str, List[Tuple[int, float]]], out_path: Path, linear_scale: bool
) -> None:
    if not points:
        raise SystemExit("No benchmark points found. Are the JSON files correct?")

    fig, ax = plt.subplots(figsize=(8, 5))
    for family, values in sorted(points.items()):
        sizes = [size for size, _ in values]
        times = [time for _, time in values]
        ax.plot(sizes, times, marker="o", label=family)

    ax.set_xlabel("Problem size N")
    ax.set_ylabel("Mean time per benchmark iteration (ns)")
    if linear_scale:
        ax.set_xscale("linear")
        ax.set_yscale("linear")
    else:
        ax.set_xscale("log", base=2)
        ax.set_yscale("log")
    ax.grid(True, which="both", linestyle=":", linewidth=0.5)
    ax.legend()
    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path)
    plt.close(fig)


def main() -> None:
    args = parse_args()
    points = merge_points(args.json)
    plot_lines(points, args.out_path, args.linear)
    print(f"[ok] Saved plot to {args.out_path}")


if __name__ == "__main__":
    main()