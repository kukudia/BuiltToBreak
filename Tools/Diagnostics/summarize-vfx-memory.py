"""Summarize a completed PIE VFX soak; preserve raw samples and separate warmup/drain from steady load."""

import argparse
import csv
import json
from pathlib import Path
import statistics


def slope_per_minute(rows, field):
    xs = [row["timeSeconds"] for row in rows]
    ys = [row[field] for row in rows]
    mean_x, mean_y = statistics.mean(xs), statistics.mean(ys)
    denominator = sum((x - mean_x) ** 2 for x in xs)
    return (
        60 * sum((x - mean_x) * (y - mean_y) for x, y in zip(xs, ys)) / denominator
        if denominator
        else 0
    )


def summarize(rows, field):
    first = [
        row[field] for row in rows if row["timeSeconds"] <= rows[0]["timeSeconds"] + 30
    ]
    last = [
        row[field] for row in rows if row["timeSeconds"] >= rows[-1]["timeSeconds"] - 30
    ]
    start, end = statistics.median(first), statistics.median(last)
    return {
        "startMedian": round(start, 3),
        "endMedian": round(end, 3),
        "medianGrowth": round(end - start, 3),
        "peak": max(row[field] for row in rows),
        "slopePerMinute": round(slope_per_minute(rows, field), 3),
        "startMinimum": min(first),
        "endMinimum": min(last),
    }


def plot_samples(rows, warmup, steady_end, output):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    figure, axes = plt.subplots(
        4, 1, figsize=(10, 9), sharex=True, layout="constrained"
    )
    for axis, field, label in zip(
        axes,
        ("physicalUsedMB", "virtualUsedMB", "vramMB", "objectCount"),
        (
            "Process physical (MB)",
            "Process committed (MB)",
            "DXGI local usage (MB)",
            "Allocated UObject slots",
        ),
    ):
        axis.plot(
            [row["timeSeconds"] / 60 for row in rows],
            [row[field] for row in rows],
            linewidth=1,
        )
        axis.axvspan(0, warmup / 60, color="gray", alpha=0.12)
        axis.axvspan(
            steady_end / 60, rows[-1]["timeSeconds"] / 60, color="green", alpha=0.1
        )
        axis.set_ylabel(label)
        axis.grid(alpha=0.2)
    axes[-1].set_xlabel("Wall time (minutes); gray = warmup, green = drain")
    figure.suptitle(
        "BuiltToBreak UE 5.9 / DX12 PIE: laser, debris, forced GC and refit"
    )
    figure.savefig(output, dpi=160)
    plt.close(figure)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--log", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--seconds", type=float, default=900)
    parser.add_argument("--warmup", type=float, default=60)
    parser.add_argument("--drain", type=float, default=15)
    parser.add_argument("--plot", type=Path)
    args = parser.parse_args()
    with args.csv.open(encoding="utf-8-sig", newline="") as stream:
        rows = [
            {key: float(value) for key, value in row.items()}
            for row in csv.DictReader(stream)
        ]
    if len(rows) < 10 or any(
        b["timeSeconds"] <= a["timeSeconds"] for a, b in zip(rows, rows[1:])
    ):
        parser.error("Need at least ten chronological memory samples")
    steady_end = args.seconds - args.drain
    steady = [row for row in rows if args.warmup <= row["timeSeconds"] < steady_end]
    if len(steady) < 10:
        parser.error("Insufficient samples after excluding warmup and drain")
    log = args.log.read_text(encoding="utf-8", errors="replace")
    completed = (
        "Result={Success} Name={PieGcSoak}" in log
        and rows[-1]["timeSeconds"] >= args.seconds * 0.95
    )
    report = {
        "schemaVersion": 1,
        "engine": "UE 5.9.0 CL 60738873",
        "test": "BTB.VFX.PieGcSoak",
        "completed": completed,
        "scheduledSeconds": args.seconds,
        "sampledSeconds": rows[-1]["timeSeconds"],
        "samples": len(rows),
        "steadyWindow": [args.warmup, steady_end],
        "steadySamples": len(steady),
        "physicalMB": summarize(steady, "physicalUsedMB"),
        "virtualMB": summarize(steady, "virtualUsedMB"),
        "vramMB": summarize(steady, "vramMB"),
        "allocatedUObjectSlots": summarize(steady, "objectCount"),
        "finalSample": rows[-1],
        "interpretation": "Trend evidence for this workload only. Allocator/editor caches and pending GC are not proof of leaks.",
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if args.plot:
        args.plot.parent.mkdir(parents=True, exist_ok=True)
        plot_samples(rows, args.warmup, steady_end, args.plot)
    print(json.dumps(report, indent=2))
    return 0 if completed else 1


if __name__ == "__main__":
    raise SystemExit(main())
