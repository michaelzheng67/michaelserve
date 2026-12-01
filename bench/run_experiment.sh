#!/usr/bin/env bash
# Run a named experiment: sweep loadgen over request rates (for each engine), then plot.
#   bench/run_experiment.sh static_baseline
# Config: bench/experiments/<name>.sh defines RATES, LOADGEN_ARGS, and optionally ENGINES.
# Raw CSVs -> bench/results/<name>/<engine>/ (gitignored). Graphs -> docs/results/<name>/.
set -euo pipefail

name=${1:?usage: bench/run_experiment.sh <experiment-name>}
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
ENGINES="static"
source "bench/experiments/$name.sh"

cmake --preset release >/dev/null
cmake --build --preset release --target loadgen >/dev/null

raw="bench/results/$name"
rm -rf "$raw" && mkdir -p "$raw"
{
  echo "experiment: $name"
  echo "commit:     $(git rev-parse --short HEAD)$(git diff --quiet || echo '-dirty')"
  echo "date:       $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "engines:    $ENGINES"
  echo "rates:      $RATES"
  echo "args:       $LOADGEN_ARGS"
} > "$raw/meta.txt"

for engine in $ENGINES; do
  mkdir -p "$raw/$engine"
  for rate in $RATES; do
    echo "$engine  rate $rate req/s"
    # shellcheck disable=SC2086  # LOADGEN_ARGS is intentionally word-split
    build/release/loadgen --engine "$engine" --rate "$rate" $LOADGEN_ARGS \
      --out "$raw/$engine/rate_$rate.csv" > "$raw/$engine/rate_$rate.txt"
  done
done

python3 bench/analysis/plot_sweep.py "$raw" "docs/results/$name"
