"""Plot a loadgen rate sweep: latency percentiles and throughput vs offered load.

usage: plot_sweep.py <raw_dir with rate_*.csv + meta.txt> <out_dir>
Writes sweep.png (TTFT / TPOT / E2E / throughput) and summary.csv (the same numbers as a table).
"""
import re
import shutil
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

# Reference palette (light). Percentiles are ordered, so they share one hue, light -> dark.
SURFACE, INK, INK_2, MUTED = "#fcfcfb", "#0b0b0b", "#52514e", "#898781"
GRID, AXIS = "#e1e0d9", "#c3c2b7"
PCTL_COLORS = {"p50": "#86b6ef", "p90": "#2a78d6", "p99": "#104281"}
SINGLE = "#2a78d6"


def pct(values, q):
    """Nearest-rank percentile, matching report.cpp."""
    return float(np.percentile(values, q, method="inverted_cdf")) if len(values) else np.nan


def summarize(path: Path) -> dict:
    df = pd.read_csv(path)
    rate = float(re.match(r"rate_(.+)\.csv", path.name).group(1))
    makespan_s = (df.finish_ms.max() - df.arrival_ms.min()) / 1000.0
    row = {"rate_rps": rate, "tok_per_s": df.output_len.sum() / makespan_s,
           "req_per_s": len(df) / makespan_s}
    for metric in ("ttft_ms", "tpot_ms", "e2e_ms"):
        vals = df[metric].dropna().to_numpy()
        for q in (50, 90, 99):
            row[f"{metric}_p{q}"] = pct(vals, q)
    return row


def style(ax, title, ylabel):
    ax.set_facecolor(SURFACE)
    ax.set_title(title, loc="left", color=INK, fontsize=11, fontweight="semibold")
    ax.set_xlabel("offered load (req/s)", color=INK_2, fontsize=9)
    ax.set_ylabel(ylabel, color=INK_2, fontsize=9)
    ax.grid(True, color=GRID, linewidth=0.6)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(AXIS)
    ax.tick_params(colors=MUTED, labelsize=8)
    ax.set_ylim(bottom=0)


def plot_percentiles(ax, s, metric, title):
    ends = []
    for name, color in PCTL_COLORS.items():
        y = s[f"{metric}_{name}"]
        ax.plot(s.rate_rps, y, color=color, linewidth=2, marker="o", markersize=5,
                markeredgecolor=SURFACE, markeredgewidth=1.5, label=name)
        ends.append([float(y.iloc[-1]), name])
    style(ax, title, "ms")
    # Direct labels at line ends (identity isn't color-only), nudged apart so they don't collide.
    lo, hi = ax.get_ylim()
    min_gap = 0.06 * (hi - lo)
    ends.sort()
    for i in range(1, len(ends)):
        ends[i][0] = max(ends[i][0], ends[i - 1][0] + min_gap)
    for y, name in ends:
        ax.annotate(name, (s.rate_rps.iloc[-1], y), xytext=(6, 0), textcoords="offset points",
                    va="center", color=INK_2, fontsize=8, annotation_clip=False)


def main():
    raw, out = Path(sys.argv[1]), Path(sys.argv[2])
    files = sorted(raw.glob("rate_*.csv"), key=lambda p: float(p.stem.split("_")[1]))
    if not files:
        sys.exit(f"no rate_*.csv in {raw}")
    s = pd.DataFrame([summarize(f) for f in files])

    out.mkdir(parents=True, exist_ok=True)
    s.to_csv(out / "summary.csv", index=False, float_format="%.3f")
    if (raw / "meta.txt").exists():
        shutil.copy(raw / "meta.txt", out / "meta.txt")

    fig, axes = plt.subplots(2, 2, figsize=(11, 7.5), facecolor=SURFACE)
    plot_percentiles(axes[0, 0], s, "ttft_ms", "Time to first token")
    plot_percentiles(axes[0, 1], s, "tpot_ms", "Time per output token")
    plot_percentiles(axes[1, 0], s, "e2e_ms", "End-to-end latency")
    ax = axes[1, 1]
    ax.plot(s.rate_rps, s.tok_per_s, color=SINGLE, linewidth=2, marker="o", markersize=5,
            markeredgecolor=SURFACE, markeredgewidth=1.5)
    style(ax, "Throughput", "output tokens/s")

    meta = (raw / "meta.txt").read_text().splitlines() if (raw / "meta.txt").exists() else []
    args = next((l.split(":", 1)[1].strip() for l in meta if l.startswith("args:")), "")
    fig.suptitle(f"{raw.name}   ·   {args}", x=0.01, ha="left", color=INK_2, fontsize=9)
    handles, labels = axes[0, 0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper right", ncol=3, frameon=False, fontsize=9,
               labelcolor=INK_2)
    fig.tight_layout(rect=(0, 0, 0.97, 0.96))
    fig.savefig(out / "sweep.png", dpi=150, facecolor=SURFACE)
    print(f"wrote {out / 'sweep.png'} and {out / 'summary.csv'}")


if __name__ == "__main__":
    main()
