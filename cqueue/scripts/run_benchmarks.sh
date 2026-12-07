#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RUNS="${RUNS:-5}"
WARMUP="${WARMUP:-1}"
CAPACITY="${CAPACITY:-64}"
ITEMS="${ITEMS:-1000000}"

CONFIGS=("1 1" "1 4" "4 1" "4 4")

echo "=== Benchmark Configuration ==="
echo "Runs:       $RUNS"
echo "Warmup:     $WARMUP"
echo "Capacity:   $CAPACITY"
echo "Items/prod: $ITEMS"
echo "Configs:    ${CONFIGS[*]}"
echo

for config in "${CONFIGS[@]}"; do
    read -r producers consumers <<< "$config"

    name="bench_${producers}_${consumers}"

    echo
    echo "===== $name ====="

    make -s -C "$ROOT" bench-build

    binary="$ROOT/build/bin/bench_queue"
    results=()

    for ((i=1; i<=RUNS; i++)); do
        output=$("$binary" --producers "$producers" --consumers "$consumers" \
                      --capacity "$CAPACITY" --items "$ITEMS" \
                      --runs 1 --warmup "$WARMUP" 2>/dev/null)
        throughput=$(awk '/Items\/sec:/ {print $2; exit}' <<< "$output")

        [[ "$throughput" =~ ^[0-9]+([.][0-9]+)?$ ]] || {
            echo "Invalid throughput: $throughput"
            exit 1
        }

        results+=("$throughput")
        printf 'Run %d: %s items/sec\n' "$i" "$throughput"
    done

    median=$(printf '%s\n' "${results[@]}" |
        sort -n |
        awk '{a[NR]=$1} END {
            if (NR % 2) print a[(NR+1)/2]
            else print (a[NR/2]+a[NR/2+1])/2
        }')

    echo "Median: $median items/sec"
done

echo
echo "=== All configs complete ==="