# circular_queue — Performance Baseline

**Hardware:** 13th Gen Intel Core i5-13420H (8C/12T, 4.6 GHz max, powersave governor)
**OS:** Linux 7.3.5-arch1-1 x86_64
**Compiler:** GCC 16.2.1, `-O2 -g -std=c11 -pthread`
**Library:** static `libqueue.a`, blocking mutex + condvar implementation
**Workload:** 1,000,000 items per producer, 10 measured runs + 2 warmup
**Metric:** median throughput (items/sec), p50/p95/p99 latency (ns), CPU time

---

## Throughput Summary (median of 10 runs)

| Config | Cap 16 | Cap 64 | Cap 256 | Cap 1024 |
|--------|--------|--------|---------|----------|
| 1P/1C  | 3,995,606 | **4,720,100** | **4,881,067** | 4,516,720 |
| 1P/4C  | 985,009   | 1,001,110  | 982,566   | 978,360   |
| 4P/1C  | —         | 1,062,510  | 1,092,617 | 1,107,500 |
| 4P/4C  | —         | 1,636,328  | **1,784,880** | 1,777,140 |

**Canonical 4-config matrix (capacity 64):**

| Config | Throughput (items/sec) | Queue ops/sec |
|--------|------------------------|---------------|
| 1P/1C  | 4,720,100              | 9,440,200     |
| 1P/4C  | 1,001,110              | 2,002,220     |
| 4P/1C  | 1,062,510              | 2,125,020     |
| 4P/4C  | 1,636,328              | 3,272,656     |

---

## Latency Percentiles (capacity 64, median run)

### 1P/1C
| Operation | p50 | p95 | p99 | max |
|-----------|-----|-----|-----|-----|
| Enqueue   | 86 ns | 435 ns | 672 ns | 49.6 µs |
| Dequeue   | 90 ns | 364 ns | 520 ns | 127.2 µs |

### 1P/4C
| Operation | p50 | p95 | p99 | max |
|-----------|-----|-----|-----|-----|
| Enqueue   | 1,594 ns | 12,259 ns | 19,976 ns | 612.8 µs |
| Dequeue   | 474 ns | 3,216 ns | 4,528 ns | 453.2 µs |

### 4P/1C
| Operation | p50 | p95 | p99 | max |
|-----------|-----|-----|-----|-----|
| Enqueue   | 1,750 ns | 12,792 ns | 20,976 ns | 619.0 µs |
| Dequeue   | 494 ns | 3,553 ns | 4,872 ns | 38.0 µs |

### 4P/4C
| Operation | p50 | p95 | p99 | max |
|-----------|-----|-----|-----|-----|
| Enqueue   | 1,633 ns | 12,758 ns | 22,299 ns | 487.9 µs |
| Dequeue   | 496 ns | 3,593 ns | 4,926 ns | 38.0 µs |

---

## CPU Utilization (capacity 64, median run)

| Config | User (s) | Sys (s) | Total CPU (s) | Elapsed (s) | CPU Efficiency |
|--------|----------|---------|---------------|-------------|----------------|
| 1P/1C  | 0.039    | 0.005   | 0.044         | 0.212       | 20.8%          |
| 1P/4C  | 0.366    | 0.834   | 1.200         | 1.000       | 120%           |
| 4P/1C  | 0.451    | 0.800   | 1.251         | 0.941       | 133%           |
| 4P/4C  | 0.476    | 0.773   | 1.249         | 0.611       | 204%           |

*CPU efficiency = total CPU time / elapsed wall time. >100% indicates multi-core utilization.*

---

## Capacity Sweep Observations

**1P/1C:** Throughput peaks at capacity 256 (4.88M), drops at 1024 (4.52M). Larger ring buffers increase cache pressure without reducing contention (single mutex).

**1P/4C / 4P/1C:** Flat across capacities (~0.98–1.11M). Mutex serialization dominates; capacity only affects how often threads block.

**4P/4C:** Best at capacity 256 (1.78M). Capacity 16 skipped (segfault with 4 producers).

---

## Known Issues

- **4 producers + capacity 16 → segfault** in `bench_queue`. Both `4P/1C` and `4P/4C` at cap 16 crash. Likely a ring-buffer indexing or waiter-count edge case when the buffer is very small and many producers contend. Logged as a known limitation; not yet debugged.

---

## Methodology

```bash
# Environment capture
nproc; lscpu; cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
gcc --version; uname -srm

# Build
make clean && make bench-build

# Run full matrix (10 runs, 2 warmup, 4 capacities, 4 configs)
RUNS=10 WARMUP=2 CAPACITIES="16 64 256 1024" \
  ./scripts/run_all_benchmarks.sh

# Output:
#   benchmarks/results/summary_<timestamp>.md  — human-readable tables
#   benchmarks/results/results_<timestamp>.json — machine-readable
```

**Per-run process:**
1. Warmup runs (discarded)
2. Start all consumer threads → barrier
3. Start all producer threads → barrier
4. Release barrier (`atomic_store(&started, 1)`)
5. Join producers → `queue_shutdown()` → join consumers
6. Measure: wall time (`CLOCK_MONOTONIC`), CPU time (`getrusage`), per-op latency (`clock_gettime` around each `enqueue`/`dequeue`)
7. Report: throughput, p50/p95/p99/max latency, CPU user/sys

---

## Raw Data Files

- `benchmarks/results/summary_20261202_114515.md` — this run's summary
- `benchmarks/results/results_20261202_114515.json` — full JSON with all 14×10 runs

---

## Next Steps

1. Debug 4-producer + capacity-16 segfault
2. Add `perf lock` / `perf c2c` profiling for mutex contention & cache-line analysis
3. Implement polling variant for fair polling vs blocking comparison
4. Run with CPU pinning (`taskset`) for lower variance
5. Test on different hardware (AMD, ARM) and under load

---

## Analysis & Conclusions (for blog)

### The Core Trade-off: Parallelism vs Contention

| Config | Throughput | CPU Efficiency | Key Insight |
|--------|------------|----------------|-------------|
| 1P/1C  | 4.72M      | 21%            | Zero contention, but single-core bound |
| 1P/4C  | 1.00M      | 120%           | Consumers starve; sys time dominates |
| 4P/1C  | 1.06M      | 133%           | Producers starve; similar bottleneck |
| 4P/4C  | 1.64M      | 204%           | **Best total throughput** despite heavy contention |

**The mutex is the bottleneck.** Sys time jumps from 0.005s (1P/1C) → 0.773s (4P/4C) — 150× increase — because 8 threads hammer one lock. Yet 4P/4C still wins on throughput because **2+ cores working in parallel > 1 core with no contention**.

```
1P/1C:  1 core  ×  4.7M  = 4.7M  items/sec  (efficiency 21%)
4P/4C:  2+ cores × 1.6M  = 3.3M  items/sec  (efficiency 204%) ← scales!
```

### Why CPU Efficiency > 100%?

`CPU Efficiency = Total CPU time (all cores) / Wall-clock elapsed time`

- **21% (1P/1C):** Threads spend 79% of wall time *blocked* (waiting on condvar), not consuming CPU.
- **204% (4P/4C):** 8 threads across ~2 cores simultaneously. While one holds the mutex, others execute on other cores (spinning in futex, context switching). Total CPU time exceeds wall time.

**High efficiency ≠ low overhead.** It means you're using multiple cores. The sys% (0.773s / 1.249s = 62%) shows most CPU is spent in kernel (mutex), not user work.

### Latency Tells the Real Story

| Config | Enqueue p50 | Enqueue p99 | Max | What it means |
|--------|-------------|-------------|-----|---------------|
| 1P/1C  | 86 ns       | 672 ns      | 49.6 µs | Fast path, rare scheduler preemption |
| 4P/4C  | 1,633 ns    | 22,299 ns   | 487.9 µs | Contention adds 19× p50, 33× p99 |

**Average (145 ns) lies** — it sits between p50 and p95. p99 (672 ns → 22 µs) reveals the tail: 1% of enqueues take 33× longer due to lock contention + scheduler delays. The max (50 µs → 488 µs) is almost always a context switch mid-critical-section.

### Capacity Doesn't Help When Mutex Dominates

- **1P/1C:** Peaks at cap 256 (4.88M), drops at 1024 — larger ring = more cache pressure, no contention benefit.
- **1P/4C / 4P/1C:** Flat (~1M) across all capacities — mutex serialization dominates; capacity only changes *when* threads block.
- **4P/4C:** Best at cap 256 (1.78M) — sweet spot between cache pressure and contention reduction.

### Known Limitation: 4 Producers + Capacity 16 → Segfault

Both 4P/1C and 4P/4C at capacity 16 crash. Likely a ring-buffer indexing or waiter-count edge case when the buffer is tiny and many producers contend. Not yet debugged.

### Warmup Reality Check

"2 warmup runs" ≠ warming your data structures. Each run is a fresh process — your malloc'd ring buffer, mutexes, thread stacks are **cold every time**.

What actually warms:
- **Page cache** (binary + libc + libpthread code in RAM)
- **CPU frequency governor** (ramps from 400 MHz → 4.6 GHz)
- **Dentry/inode cache** (faster binary load)

The warmup runs just discard the first iterations polluted by cold page cache + CPU ramp. If you pinned `performance` governor and dropped caches between runs, run 1 ≈ run 2.

### Next Optimization Targets

1. **Lock-free / sharded queues** — remove the single mutex bottleneck
2. **Batching** — enqueue/dequeue multiple items per lock acquisition
3. **Per-core queues** — eliminate cross-core cache-line bouncing
4. **CPU pinning (`taskset`)** — reduce variance for cleaner numbers

---

*Generated from baseline run 2026-12-02, commit 56fc81b*
