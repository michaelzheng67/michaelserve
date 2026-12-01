"""Plot a loadgen rate sweep: latency percentiles and throughput vs offered load.

usage: plot_sweep.py <raw_dir> <out_dir>
  raw_dir/<engine>/rate_*.csv (+ raw_dir/meta.txt), one subdir per engine.
Writes sweep.png and summary.csv (the same numbers as a table).
  - one engine:   p50 / p90 / p99 as one hue, light -> dark
  - many engines: color = engine, line style = percentile (p50 solid, p99 dashed)
"""
import shutil
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

# Reference palette (light).
SURFACE, INK, INK_2, MUTED = "#fcfcfb", "#0b0b0b", "#52514e", "#898781"
GRID, AXIS = "#e1e0d9", "#c3c2b7"
PCTL_COLORS = {"p50": "#86b6ef", "p90": "#2a78d6", "p99": "#104281"}  # one hue, ordered
CATEGORICAL = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#e87ba4", "#008300"]
ENGINE_COLORS = {"static": CATEGORICAL[0], "continuous": CATEGORICAL[1]}  # color follows engine
PCTL_STYLES = {"p50": "-", "p99": "--"}
METRICS = [("ttft_ms", "Time to first token"), ("tpot_ms", "Time per output token"),
           ("e2e_ms", "End-to-end latency")]


def pct(values, q):
    """Nearest-rank percentile, matching report.cpp."""
    return float(np.percentile(values, q, method="inverted_cdf")) if len(values) else np.nan


def summarize(path: Path) -> dict:
    df = pd.read_csv(path)
    makespan_s = (df.finish_ms.max() - df.arrival_ms.min()) / 1000.0
    row = {"rate_rps": float(path.stem.split("_", 1)[1]),
           "tok_per_s": df.output_len.sum() / makespan_s, "req_per_s": len(df) / makespan_s}
    for metric, _ in METRICS:
        vals = df[metric].dropna().to_numpy()
        for q in (50, 90, 99):
            row[f"{metric}_p{q}"] = pct(vals, q)
    return row


def load(raw: Path) -> pd.DataFrame:
    rows = []
    for engine_dir in sorted(p for p in raw.iterdir() if p.is_dir()):
        for f in engine_dir.glob("rate_*.csv"):
            rows.append({"engine": engine_dir.name, **summarize(f)})
    if not rows:
        sys.exit(f"no <engine>/rate_*.csv under {raw}")
    return pd.DataFrame(rows).sort_values(["engine", "rate_rps"]).reset_index(drop=True)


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


def line(ax, x, y, color, ls="-", label=None):
    ax.plot(x, y, color=color, linestyle=ls, linewidth=2, marker="o", markersize=5,
            markeredgecolor=SURFACE, markeredgewidth=1.5, label=label)


def direct_labels(ax, ends):
    """Label line ends (identity isn't color-only), nudged apart so they don't collide."""
    lo, hi = ax.get_ylim()
    min_gap = 0.06 * (hi - lo)
    ends = sorted(ends, key=lambda e: e[1])
    for i in range(1, len(ends)):
        ends[i][1] = max(ends[i][1], ends[i - 1][1] + min_gap)
    for x, y, text in ends:
        ax.annotate(text, (x, y), xytext=(6, 0), textcoords="offset points", va="center",
                    color=INK_2, fontsize=8, annotation_clip=False)


def engine_color(name, i):
    return ENGINE_COLORS.get(name, CATEGORICAL[i % len(CATEGORICAL)])


def plot(s: pd.DataFrame, title: str, out: Path):
    engines = list(dict.fromkeys(s.engine))
    multi = len(engines) > 1
    fig, axes = plt.subplots(2, 2, figsize=(11, 7.5), facecolor=SURFACE)

    for ax, (metric, mtitle) in zip(axes.flat[:3], METRICS):
        ends = []
        for i, eng in enumerate(engines):
            e = s[s.engine == eng]
            if multi:
                for p, ls in PCTL_STYLES.items():
                    line(ax, e.rate_rps, e[f"{metric}_{p}"], engine_color(eng, i), ls,
                         f"{eng} {p}")
            else:
                for p, color in PCTL_COLORS.items():
                    line(ax, e.rate_rps, e[f"{metric}_{p}"], color, label=p)
                    ends.append([e.rate_rps.iloc[-1], float(e[f"{metric}_{p}"].iloc[-1]), p])
        style(ax, mtitle, "ms")
        if ends:
            direct_labels(ax, ends)

    ax = axes[1, 1]
    ends = []
    for i, eng in enumerate(engines):
        e = s[s.engine == eng]
        line(ax, e.rate_rps, e.tok_per_s, engine_color(eng, i), label=eng)
        if multi:
            ends.append([e.rate_rps.iloc[-1], float(e.tok_per_s.iloc[-1]), eng])
    style(ax, "Throughput", "output tokens/s")
    if ends:
        direct_labels(ax, ends)

    fig.suptitle(title, x=0.01, y=0.995, ha="left", color=INK_2, fontsize=9)
    handles, labels = axes[0, 0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper left", bbox_to_anchor=(0.005, 0.965),
               ncol=len(labels), frameon=False, fontsize=9, labelcolor=INK_2)
    fig.tight_layout(rect=(0, 0, 0.97, 0.92))
    fig.savefig(out / "sweep.png", dpi=150, facecolor=SURFACE)


def main():
    raw, out = Path(sys.argv[1]), Path(sys.argv[2])
    s = load(raw)
    out.mkdir(parents=True, exist_ok=True)
    s.to_csv(out / "summary.csv", index=False, float_format="%.3f")
    meta = raw / "meta.txt"
    args = ""
    if meta.exists():
        shutil.copy(meta, out / "meta.txt")
        lines = meta.read_text().splitlines()
        args = next((l.split(":", 1)[1].strip() for l in lines if l.startswith("args:")), "")
    plot(s, f"{raw.name}   ·   {args}", out)
    print(f"wrote {out / 'sweep.png'} and {out / 'summary.csv'}")


if __name__ == "__main__":
    main()
