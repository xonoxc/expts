# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.1.0] - 2026-12-01

### Added

- Bounded, blocking FIFO queue for C11 with POSIX threads.
- Opaque `Queue` handle with `queue_create` / `queue_destroy` ownership.
- Blocking `enqueue` and `dequeue` with mutex and condition-variable
  synchronization.
- Graceful `queue_shutdown`: producers are rejected, consumers drain the
  remaining backlog before receiving `QUEUE_SHUTDOWN`.
- Lifecycle validation: `queue_destroy` requires a prior shutdown and no
  active operations or waiting threads.
- Error codes with consistent return semantics (`QUEUE_INVALID`,
  `QUEUE_SYSTEM_ERROR`, `QUEUE_SHUTDOWN`, `QUEUE_INVALID_OPERATION`).
- 16-case Criterion unit and concurrency suite.
- AddressSanitizer and ThreadSanitizer build targets.
- Throughput benchmark, benchmark matrix runner, and stress runner.
- API documentation, installation instructions, and an external client
  example (`examples/basic.c`).
- Semantic version macros in `include/queue.h`.
- MIT license.
