# Milestone 3: continuous vs static batching, same traffic and slot count.
ENGINES="static continuous"
RATES="1 2 3 4 5 6 7 8 10 12 14 16"
LOADGEN_ARGS="--n 1000 --batch 8 --prompt 64:512 --output 16:256 --seed 0"
