#!/usr/bin/env python3
"""Compare two Private Bytes CSVs (leak vs control/fixed) and save a chart.

Usage:
    python plot_leak.py --leak evidence/run_leak.csv --control evidence/run_fixed.csv
    python plot_leak.py --leak evidence/run_leak.csv --control evidence/run_fixed.csv \
                        --out evidence/compare.png --title "AcDbMText::text() — before vs after fix"

CSV format expected (from run_with_metering.ps1):
    t_ms, private_mb, working_mb
"""

import argparse
import csv
import pathlib
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def load_csv(path: pathlib.Path):
    ts, mb = [], []
    with open(path, newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            try:
                pb = float(row["private_mb"])
                if pb <= 0:
                    continue
                ts.append(int(row["t_ms"]) / 1000.0)
                mb.append(pb)
            except (KeyError, ValueError):
                continue
    return ts, mb


def main():
    ap = argparse.ArgumentParser(description="Plot leak vs control/fixed memory curves.")
    ap.add_argument("--leak",    required=True, type=pathlib.Path, help="CSV from leaking run")
    ap.add_argument("--control", required=True, type=pathlib.Path, help="CSV from fixed/control run")
    ap.add_argument("--out",     default=None,  type=pathlib.Path, help="Output PNG (default: compare.png beside --leak)")
    ap.add_argument("--title",   default="",    help="Chart title override")
    ap.add_argument("--leak-label",    default="Leak",    dest="leak_label")
    ap.add_argument("--control-label", default="Fixed / Control", dest="control_label")
    args = ap.parse_args()

    leak_t,    leak_mb    = load_csv(args.leak)
    control_t, control_mb = load_csv(args.control)

    if not leak_t:
        print(f"ERROR: no data in {args.leak}", file=sys.stderr); sys.exit(1)

    out_png = args.out or args.leak.parent / "compare.png"

    fig, ax = plt.subplots(figsize=(10, 5.5), dpi=140)
    ax.plot(leak_t,    leak_mb,    color="#d62728", linewidth=1.7, label=args.leak_label)
    ax.plot(control_t, control_mb, color="#2ca02c", linewidth=1.7, label=args.control_label)

    title = args.title or f"Memory: {args.leak.stem} vs {args.control.stem}"
    ax.set_title(title, fontsize=11)
    ax.set_xlabel("Wall time (s)")
    ax.set_ylabel("Process Private Bytes (MB)")
    ax.grid(True, alpha=0.3)
    ax.legend(loc="upper left", framealpha=0.95)
    ax.set_xlim(left=0)
    ax.set_ylim(bottom=0)

    # Annotate peak of leak line
    peak_idx = max(range(len(leak_mb)), key=lambda i: leak_mb[i])
    ax.annotate(
        f"peak ≈ {leak_mb[peak_idx]:.0f} MB",
        xy=(leak_t[peak_idx], leak_mb[peak_idx]),
        xytext=(max(leak_t)*0.3, leak_mb[peak_idx]*0.85),
        fontsize=10, color="#7a0000",
        arrowprops=dict(arrowstyle="->", color="#7a0000"),
    )

    fig.tight_layout()
    fig.savefig(out_png)
    print(f"Saved: {out_png}")
    print(f"  {args.leak_label} peak    = {max(leak_mb):.1f} MB")
    print(f"  {args.control_label} last = {control_mb[-1] if control_mb else 'n/a'} MB")


if __name__ == "__main__":
    main()
