# circular_queue

A bounded, blocking FIFO queue for C11 with POSIX threads. It is an
opaque-handle library, designed for producer/consumer pipelines that need
backpressure and a clean, coordinated shutdown.

**Status:** pre-1.0 · **Language:** C11 · **Concurrency:** pthreads · **Artifact:** static library

---

## Table of contents

- [Features](#features)
- [Requirements](#requirements)
- [Building](#building)
- [Quick start](#quick-start)
- [API reference](#api-reference)
  - [Error codes](#error-codes)
  - [Lifecycle](#lifecycle)
  - [Functions](#functions)
  - [Introspection helpers](#introspection-helpers)
- [Concurrency model](#concurrency-model)
- [Testing](#testing)
- [Benchmarks](#benchmarks)
- [Installation](#installation)
- [Project layout](#project-layout)
- [Versioning](#versioning)
- [Limitations and roadmap](#limitations-and-roadmap)
- [License](#license)

---

## Features

- **Bounded capacity** — memory is allocated once at creation; no per-operation
  allocation.
- **Blocking backpressure** — `enqueue` waits while the queue is full and
  `dequeue` waits while it is empty, instead of failing with an error when the
  queue is full or empty.
- **Graceful shutdown** — a single call wakes every blocked thread. Producers
  are rejected, while consumers drain remaining items before seeing
  `QUEUE_SHUTDOWN`.
- **Opaque handle** — the `Queue` struct is private to the implementation;
  clients compile against `include/queue.h` only.
- **Validated destruction** — `queue_destroy` refuses to run before shutdown or
  while operations/threads are still active.
- **O(1) operations** — enqueue and dequeue are constant time regardless of
  occupancy.
- **Sanitizer-clean test suite** — AddressSanitizer and ThreadSanitizer targets
  are part of the build.

## Requirements

| Dependency | Purpose |
| --- | --- |
| C11 compiler (GCC or Clang) | Building the library |
| POSIX threads (`-pthread`) | Synchronization primitives |
| GNU Make | Build orchestration |
| `ar` | Static archive creation |
| [Criterion](https://github.com/Snaipe/Criterion) 2.x + `pkg-config` | Unit tests only |

Criterion is only needed for `make test`/`make asan`. Install it with your
package manager (for example `libcriterion-dev` on Debian/Ubuntu or `criterion`
on Arch) and confirm `pkg-config --libs criterion` succeeds.

## Building

```sh
make build
```

This produces:

```
build/lib/libqueue.a
```

The public header stays in `include/queue.h`. Override the toolchain on the
command line if needed:

```sh
make CC=clang AR=llvm-ar build
```

Other targets:

| Target | Description |
| --- | --- |
| `make` / `make build` | Build the static library |
| `make test` | Build and run the Criterion test suite |
| `make asan` | Run the suite under AddressSanitizer |
| `make tsan` | Run the concurrency driver under ThreadSanitizer |
| `make bench-build` | Build the benchmark only |
| `make bench` | Build and run one benchmark configuration |
| `make run-benchmarks` | Run the full benchmark matrix |
| `make stress` | Repeat the concurrency test 1000 times |
| `make example` | Build and run the external client example |
| `make clean` | Remove `build/` |

## Quick start

```c
#include <stdio.h>
#include "queue.h"

int main(void)
{
    Queue *q = queue_create(8);
    if (q == NULL)
        return 1;

    for (int i = 1; i <= 3; i++) {
        if (enqueue(q, i * 10) != QUEUE_OK) {
            queue_shutdown(q);
            queue_destroy(q);
            return 1;
        }
    }

    /* Stop accepting work and release any blocked threads. */
    queue_shutdown(q);

    /* Remaining items are still delivered before QUEUE_SHUTDOWN. */
    int value;
    while (dequeue(q, &value) == QUEUE_OK)
        printf("%d\n", value);

    return queue_destroy(q) == QUEUE_OK ? 0 : 1;
}
```

Build it against the library:

```sh
make build
gcc -std=c11 -Iinclude basic.c build/lib/libqueue.a -pthread -o basic
./basic
```

Output:

```
10
20
30
```

A larger example with a dedicated producer thread, consumer thread, and
coordinated shutdown lives in `examples/basic.c`:

```sh
make example
```

## API reference

### Error codes

All fallible functions return a `QueueError`:

| Code | Meaning |
| --- | --- |
| `QUEUE_OK` | Operation completed successfully. |
| `QUEUE_INVALID` | Invalid argument: `NULL` handle or `NULL` output pointer. `queue_create` reports invalid capacity and allocation failures as `NULL`. |
| `QUEUE_SYSTEM_ERROR` | A pthread primitive (mutex or condition variable) failed. |
| `QUEUE_SHUTDOWN` | The queue has been shut down, or has been shut down and fully drained. |
| `QUEUE_INVALID_OPERATION` | The requested operation violates the lifecycle contract; currently returned by `queue_destroy`. |

### Lifecycle

```
queue_create()
     │
     ├── enqueue() / dequeue()   (concurrent, any number of threads)
     │
queue_shutdown()                  (required; wakes all waiters)
     │
     ├── join all producer/consumer threads
     │
queue_destroy()                   (frees the handle)
```

Rules:

1. `queue_shutdown` **must** be called before `queue_destroy`. Destroying an
   active queue returns `QUEUE_INVALID_OPERATION` and leaves it intact.
2. `queue_destroy` must not race with any other call. Join producer/consumer
   threads first; destruction then validates that no operations or waiters
   remain.
3. After shutdown, `enqueue` fails with `QUEUE_SHUTDOWN`; `dequeue` continues
   to return queued items (`QUEUE_OK`) and only then returns `QUEUE_SHUTDOWN`.

### Functions

#### `Queue *queue_create(size_t capacity)`

Allocates and initializes a queue that can hold up to `capacity` `int`
elements.

- **Returns:** a new handle, or `NULL` if `capacity` is zero, `capacity`
  overflows `SIZE_MAX / sizeof(int)`, allocation fails, or a pthread primitive
  cannot be initialized.
- **Thread safety:** safe to call from multiple threads; each call returns an
  independent queue.

#### `QueueError enqueue(Queue *q, int element)`

Appends `element` at the tail.

- **Blocks** while the queue is full until space is available or the queue is
  shut down.
- **Returns:** `QUEUE_OK` on success; `QUEUE_INVALID` if `q` is `NULL`;
  `QUEUE_SHUTDOWN` after shutdown (even if space is available);
  `QUEUE_SYSTEM_ERROR` on a pthread failure.

#### `QueueError dequeue(Queue *q, int *out)`

Removes the element at the head and stores it in `*out`.

- **Blocks** while the queue is empty until an item arrives or the queue is
  shut down.
- **Returns:** `QUEUE_OK` on success; `QUEUE_INVALID` if `q` or `out` is
  `NULL`; `QUEUE_SHUTDOWN` once the queue is shut down **and** empty;
  `QUEUE_SYSTEM_ERROR` on a pthread failure.
- After shutdown, already-queued items are still returned. A drain loop of the
  form `while (dequeue(q, &v) == QUEUE_OK)` is valid.

#### `QueueError queue_shutdown(Queue *q)`

Transitions the queue into the shutdown state and broadcasts to all blocked
producers and consumers.

- Idempotent: calling it again returns `QUEUE_OK` without changing state.
- **Returns:** `QUEUE_OK`; `QUEUE_INVALID` if `q` is `NULL`;
  `QUEUE_SYSTEM_ERROR` on a pthread failure.

#### `QueueError queue_destroy(Queue *q)`

Releases the queue's resources and frees the handle.

- Requires a prior `queue_shutdown` and no active operations or waiting
  threads; otherwise returns `QUEUE_INVALID_OPERATION` and does not free
  anything.
- **Returns:** `QUEUE_OK` on success; `QUEUE_INVALID` if `q` is `NULL`;
  `QUEUE_SYSTEM_ERROR` if a pthread primitive cannot be destroyed.
- On success the handle is freed. Do not call `queue_destroy` twice, and do not
  use the pointer afterwards.

### Introspection helpers

Tests and debugging tools can include `include/queue_test.h`, which declares
read-only accessors:

```c
size_t queue_test_size(Queue *q);
size_t queue_test_capacity(Queue *q);
size_t queue_test_head(Queue *q);
size_t queue_test_tail(Queue *q);
bool   queue_test_shutdown(Queue *q);
size_t queue_test_waiting_consumers(Queue *q);
size_t queue_test_waiting_producers(Queue *q);
```

Each accessor takes the internal mutex, so it is safe to call while other
threads use the queue. This header is **not** part of the installed public API
and is not covered by the stability guarantees of `queue.h`.

## Concurrency model

The implementation uses a ring buffer guarded by a single mutex:

```
head ──► [ ][ ][ ][ ][ ][ ][ ][ ]
                    ▲        ▲
                  tail     capacity
```

- `head` points at the next element to dequeue, `tail` at the next free slot;
  both wrap modulo `capacity`.
- `size` distinguishes full from empty, allowing all `capacity` slots to be
  used (no sentinel slot).
- Two condition variables provide directional wakeups:
  `not_empty` for consumers, `not_full` for producers.
- `enqueue` blocks on `not_full` while `size == capacity`; `dequeue` blocks on
  `not_empty` while `size == 0`.
- `queue_shutdown` sets an internal flag and broadcasts on both condition
  variables. Producers then fail fast; consumers finish the backlog and exit.
- Ordering is FIFO with respect to the mutex: elements are dequeued in the order
  they were enqueued. No fairness guarantee is made between competing waiters
  (`pthread_cond_signal` wakes one waiter).
- The mutex establishes the necessary memory visibility between producer and
  consumer threads.

Complexity: `O(1)` time per operation, `O(capacity)` memory, no allocation on
the hot path.

## Testing

```sh
make test
```

The Criterion suite covers 16 cases across:

- FIFO ordering and wraparound, including repeated wraparound;
- empty/full blocking behavior for consumers and producers;
- shutdown wakeups, drain-before-shutdown, idempotent shutdown, and rejection
  of post-shutdown enqueues;
- lifecycle ordering (shutdown before destroy);
- concurrent producers/consumers with uniqueness and completeness checks;
- internal invariants through the introspection helpers.

Sanitizer runs:

```sh
make asan   # AddressSanitizer, full Criterion suite
make tsan   # ThreadSanitizer, 4 producers × 4 consumers × 10,000 items
```

Stress run:

```sh
make stress                 # 1000 iterations
make stress RUNS=100        # custom iteration count
```

## Benchmarks

```sh
make bench PRODUCERS=4 CONSUMERS=4
make run-benchmarks         # 1×1, 1×4, 4×1, 4×4; median of 5 runs
```

`run-benchmarks` accepts `RUNS` to change the sample count:

```sh
make run-benchmarks RUNS=10
```

The benchmark reports items produced/consumed, elapsed time, items/sec, queue
operations/sec, and errors. Plain `make bench` uses the Makefile defaults of
1 producer and 1 consumer, with 1,000,000 items per producer and capacity 64;
the fallback defaults in `benchmarks/bench_queue.c` are 4 producers and
4 consumers when the macros are not supplied.

Because the queue blocks under backpressure, throughput reflects the cost of
mutex contention and context switching rather than spin-loop polling.

## Installation

There is currently no `install` target; the library is small enough to install
manually.

System-wide (may require `sudo`):

```sh
make build
install -Dm644 include/queue.h /usr/local/include/queue.h
install -Dm644 build/lib/libqueue.a /usr/local/lib/libqueue.a
```

Per-user prefix:

```sh
make build
PREFIX="$HOME/.local"
install -Dm644 include/queue.h "$PREFIX/include/queue.h"
install -Dm644 build/lib/libqueue.a "$PREFIX/lib/libqueue.a"
```

Compile a client against the installed copy (use `/usr/local` instead of
`$PREFIX` for a system-wide install):

```sh
PREFIX="$HOME/.local"
gcc -std=c11 -I"$PREFIX/include" client.c \
    -L"$PREFIX/lib" -lqueue -pthread -o client
```

No internal headers are required; `queue.h` is the complete public interface.
`include/queue_test.h` is test-only and intentionally not installed.

## Project layout

```
circular_queue/
├── include/
│   ├── queue.h              public API (opaque handle)
│   └── queue_test.h         test-only introspection helpers
├── src/
│   └── queue.c              implementation
├── tests/
│   ├── test_queue.c         Criterion unit/concurrency suite
│   └── test_queue_sanitize.c ThreadSanitizer driver
├── benchmarks/
│   └── bench_queue.c        throughput benchmark
├── examples/
│   └── basic.c              external client example
├── scripts/
│   ├── run_benchmarks.sh    benchmark matrix runner
│   └── run_test_thousand_times.sh
├── CHANGELOG.md
├── RELEASING.md
├── README.md
├── LICENSE
└── Makefile
```

## Versioning

The current version is **0.1.0**, defined by the `QUEUE_VERSION_*` macros in
`include/queue.h`:

```c
#define QUEUE_VERSION_MAJOR 0
#define QUEUE_VERSION_MINOR 1
#define QUEUE_VERSION_PATCH 0
#define QUEUE_VERSION_STRING "0.1.0"
```

The library is **pre-1.0** and the public API may change between minor
releases.

Releases follow [Semantic Versioning](https://semver.org/): `MAJOR.MINOR.PATCH`,
tagged as `vX.Y.Z`.

- `MAJOR` — incompatible API or behavioral changes;
- `MINOR` — backwards-compatible functionality;
- `PATCH` — backwards-compatible fixes.

See [RELEASING.md](RELEASING.md) for the full release checklist. No release
tags exist yet.

## Limitations and roadmap

- Payload type is fixed to `int`; generic element support would require a
  separate API or macro-based implementation.
- Only blocking operations are provided; there are no non-blocking (`try_*`) or
  timed (`*_timed`) variants.
- Test introspection helpers live in `include/queue_test.h`, which is not
  installed with the library.
- No install target, `pkg-config` file, or shared-library build yet.
- No CI pipeline or release automation yet.

## License

Released under the [MIT License](LICENSE).

Copyright (c) 2026 circular_queue contributors.
