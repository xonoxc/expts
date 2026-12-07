# Release process

This document defines how versions are assigned and how a release is produced.

## Versioning policy

The project follows [Semantic Versioning](https://semver.org/):

| Component | When to increment |
| --- | --- |
| `MAJOR` | Incompatible public API or behavioral changes |
| `MINOR` | Backwards-compatible features |
| `PATCH` | Backwards-compatible bug fixes |

The project is currently **pre-1.0**. Until `1.0.0`, a `MINOR` bump may include
breaking changes; those changes must still be called out in the changelog.

The single source of truth for the current version is `include/queue.h`:

```c
#define QUEUE_VERSION_MAJOR 0
#define QUEUE_VERSION_MINOR 1
#define QUEUE_VERSION_PATCH 0
#define QUEUE_VERSION_STRING "0.1.0"
```

Keep the numeric macros and `QUEUE_VERSION_STRING` in sync.

## Tag naming

Releases are tagged as annotated tags:

```
vMAJOR.MINOR.PATCH
```

Examples: `v0.1.0`, `v0.2.0`, `v1.0.0`. Do not prefix tags with the project
name.

## Changelog

Every user-visible change is recorded in `CHANGELOG.md` under `[Unreleased]`
using the [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) categories
(`Added`, `Changed`, `Deprecated`, `Removed`, `Fixed`, `Security`).

At release time, the `[Unreleased]` entries are moved into a new version
section with the release date.

## Release checklist

1. Confirm the working tree is clean and up to date.
2. Run the full verification suite:

   ```sh
   make clean
   make test
   make asan
   make tsan
   make example
   ```

   `make stress` is recommended for concurrency-related releases.
3. Move the `[Unreleased]` changelog entries into a new version section and add
   the release date.
4. Bump `QUEUE_VERSION_MAJOR`, `QUEUE_VERSION_MINOR`, `QUEUE_VERSION_PATCH`, and
   `QUEUE_VERSION_STRING` in `include/queue.h`.
5. Commit the version bump and changelog:

   ```sh
   git add CHANGELOG.md include/queue.h
   git commit -m "chore(release): vX.Y.Z"
   ```

6. Create an annotated tag:

   ```sh
   git tag -a vX.Y.Z -m "circular_queue vX.Y.Z"
   ```

7. Push the commit and tag:

   ```sh
   git push
   git push --tags
   ```

8. Publish the release notes using the changelog section for `vX.Y.Z`.

## Hotfixes

A hotfix releases from the latest stable tag. Apply the smallest possible
change, add a `Fixed` entry to the changelog, increment `PATCH`, and follow the
same checklist.

## Automation

There is no release automation yet; the checklist is performed manually.
