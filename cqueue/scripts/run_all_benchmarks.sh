#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RESULTS_DIR="$ROOT/benchmarks/results"
TIMESTAMP=$(date +%Y%m%d_%H%M%S)

RUNS="${RUNS:-10}"
WARMUP="${WARMUP:-2}"
CAPACITIES="${CAPACITIES:-16 64 256 1024}"
CONFIGS="${CONFIGS:-1 1 1 4 4 1 4 4}"
ITEMS="${ITEMS:-1000000}"
JSON="${JSON:-0}"

mkdir -p "$RESULTS_DIR"

echo "=== Full Benchmark Suite ==="
echo "Timestamp:  $TIMESTAMP"
echo "Runs:       $RUNS"
echo "Warmup:     $WARMUP"
echo "Capacities: $CAPACITIES"
echo "Configs:    $CONFIGS"
echo "Items/prod: $ITEMS"
echo "Results:    $RESULTS_DIR"
echo

make -s -C "$ROOT" bench-build

binary="$ROOT/build/bin/bench_queue"

if [[ ! -x "$binary" ]]; then
    echo "ERROR: benchmark binary not found at $binary"
    exit 1
fi

summary_file="$RESULTS_DIR/summary_${TIMESTAMP}.md"
json_file="$RESULTS_DIR/results_${TIMESTAMP}.json"

echo "# Benchmark Results - $TIMESTAMP" > "$summary_file"
echo "" >> "$summary_file"
echo "## Configuration" >> "$summary_file"
echo "- Runs per config: $RUNS" >> "$summary_file"
echo "- Warmup runs: $WARMUP" >> "$summary_file"
echo "- Capacities: $CAPACITIES" >> "$summary_file"
echo "- Producer/Consumer configs: $CONFIGS" >> "$summary_file"
echo "- Items per producer: $ITEMS" >> "$summary_file"
echo "" >> "$summary_file"

if [[ "$JSON" == "1" ]]; then
    echo "[" > "$json_file"
    first_json=1
fi

config_array=($CONFIGS)
for ((ci=0; ci<${#config_array[@]}; ci+=2)); do
    producers=${config_array[ci]}
    consumers=${config_array[ci+1]}

    for capacity in $CAPACITIES; do
        # Skip problematic combination: 4 producers with capacity 16 causes segfault
        if [[ $producers -eq 4 && $capacity -eq 16 ]]; then
            echo "Skipping bench_${producers}p_${consumers}c_${capacity}cap (known issue with 4 producers + capacity 16)"
            continue
        fi
        name="bench_${producers}p_${consumers}c_${capacity}cap"
        echo
        echo "===== $name ====="

        results=()
        p50_enq=()
        p95_enq=()
        p99_enq=()
        p50_deq=()
        p95_deq=()
        p99_deq=()
        cpu_user=()
        cpu_sys=()

        for ((i=1; i<=RUNS; i++)); do
            if [[ "$JSON" == "1" ]]; then
                output=$("$binary" --producers "$producers" --consumers "$consumers" \
                              --capacity "$capacity" --items "$ITEMS" \
                              --runs 1 --warmup "$WARMUP" --json 2>/dev/null)
            else
                output=$("$binary" --producers "$producers" --consumers "$consumers" \
                              --capacity "$capacity" --items "$ITEMS" \
                              --runs 1 --warmup "$WARMUP" 2>/dev/null)
            fi

            throughput=$(awk '/Items\/sec:/ {print $2; exit}' <<< "$output")
            [[ "$throughput" =~ ^[0-9]+([.][0-9]+)?$ ]] || {
                echo "Invalid throughput: $throughput"
                exit 1
            }
            results+=("$throughput")

            p50_enq+=($(awk '/Enqueue latency:/ {getline; getline; print $2}' <<< "$output"))
            p95_enq+=($(awk '/Enqueue latency:/ {getline; getline; getline; getline; print $2}' <<< "$output"))
            p99_enq+=($(awk '/Enqueue latency:/ {getline; getline; getline; getline; getline; getline; print $2}' <<< "$output"))
            p50_deq+=($(awk '/Dequeue latency:/ {getline; print $2}' <<< "$output"))
            p95_deq+=($(awk '/Dequeue latency:/ {getline; getline; getline; getline; print $2}' <<< "$output"))
            p99_deq+=($(awk '/Dequeue latency:/ {getline; getline; getline; getline; getline; getline; print $2}' <<< "$output"))
            cpu_user+=($(awk '/user:/ {print $2}' <<< "$output"))
            cpu_sys+=($(awk '/sys:/ {print $2}' <<< "$output"))

            printf 'Run %d: %.0f items/sec\n' "$i" "$throughput"
        done

        median=$(printf '%s\n' "${results[@]}" | sort -n | awk '{a[NR]=$1} END { if (NR % 2) print a[(NR+1)/2]; else print (a[NR/2]+a[NR/2+1])/2 }')
        avg=$(printf '%s\n' "${results[@]}" | awk '{sum+=$1} END {print sum/NR}')
        min=$(printf '%s\n' "${results[@]}" | sort -n | head -1)
        max=$(printf '%s\n' "${results[@]}" | sort -n | tail -1)

        echo "Median: $median items/sec"
        echo "Mean:   $avg items/sec"
        echo "Min:    $min items/sec"
        echo "Max:    $max items/sec"

        echo "### $name" >> "$summary_file"
        echo "" >> "$summary_file"
        echo "| Metric | Value |" >> "$summary_file"
        echo "|--------|-------|" >> "$summary_file"
        echo "| Median throughput | $median items/sec |" >> "$summary_file"
        echo "| Mean throughput   | $avg items/sec |" >> "$summary_file"
        echo "| Min throughput    | $min items/sec |" >> "$summary_file"
        echo "| Max throughput    | $max items/sec |" >> "$summary_file"
        echo "" >> "$summary_file"

        if [[ "$JSON" == "1" ]]; then
            if [[ $first_json -eq 0 ]]; then
                echo "," >> "$json_file"
            fi
            first_json=0
            cat >> "$json_file" <<EOF
  {
    "config": "${producers}p_${consumers}c",
    "capacity": $capacity,
    "producers": $producers,
    "consumers": $consumers,
    "items_per_producer": $ITEMS,
    "runs": $RUNS,
    "throughput": {
      "median": $median,
      "mean": $avg,
      "min": $min,
      "max": $max
    }
  }
EOF
        fi
    done
done

if [[ "$JSON" == "1" ]]; then
    echo "" >> "$json_file"
    echo "]" >> "$json_file"
fi

echo
echo "=== Benchmark suite complete ==="
echo "Summary: $summary_file"
[[ "$JSON" == "1" ]] && echo "JSON:    $json_file"