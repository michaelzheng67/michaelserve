# Static batching baseline: how latency and throughput respond to load.
RATES="1 2 3 4 5 6 7 8"
LOADGEN_ARGS="--n 1000 --batch 8 --prompt 64:512 --output 16:256 --seed 0"
