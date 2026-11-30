#!/usr/bin/env bash
# Run a named experiment: sweep loadgen over request rates, then plot.
#   bench/run_experiment.sh static_baseline
# Config: bench/experiments/<name>.sh (defines RATES and LOADGEN_ARGS).
# Raw CSVs -> bench/results/<name>/ (gitignored). Graphs -> docs/results/<name>/ (committed).
set -euo pipefail

name=${1:?usage: bench/run_experiment.sh <experiment-name>}
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
source "bench/experiments/$name.sh"

cmake --preset release >/dev/null
cmake --build --preset release --target loadgen >/dev/null

raw="bench/results/$name"
rm -rf "$raw" && mkdir -p "$raw"
{
  echo "experiment: $name"
  echo "commit:     $(git rev-parse --short HEAD)$(git diff --quiet || echo '-dirty')"
  echo "date:       $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "rates:      $RATES"
  echo "args:       $LOADGEN_ARGS"
} > "$raw/meta.txt"

for rate in $RATES; do
  echo "rate $rate req/s"
  # shellcheck disable=SC2086  # LOADGEN_ARGS is intentionally word-split
  build/release/loadgen --rate "$rate" $LOADGEN_ARGS --out "$raw/rate_$rate.csv" > "$raw/rate_$rate.txt"
done

python3 bench/analysis/plot_sweep.py "$raw" "docs/results/$name"
