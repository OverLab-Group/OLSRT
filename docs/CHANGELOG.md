# Changelog

This is the release-by-release record of what changed in OLSRT. Keep entries concrete: APIs added, behavior changed, bugs fixed, tooling altered, and compatibility notes that matter when upgrading. Avoid turning this file into marketing copy.

All notable changes to OLSRT are documented here.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [1.3.5] - 2026-12-03

### Added

- `includes/runtime/ol_globals.h` — the single source of truth for
  the version number. `OL_VERSION_MAJOR/MINOR/PATCH/TWEAK` plus
  `ol_version_string()` and `ol_version_number()`. This fixes the
  `read_version()` helper in `ci/_common.py` and the
  `-Iincludes/runtime` include path used by every build tool.
- `ARCHITECTURE.md` — project layers, versioning rules, CI
  contract, and an explicit `TODO` for the concurrency core.
- `docs/releases/v1.3.5.md` — release notes.
- `docs/README.md` — documentation index.
- `scripts/dump.sh` — replaces `bash.sh`. Walks the tree, skips VCS
  metadata and build artifacts, writes `build/dump.txt`.
- `tests/README.md` — per-file coverage table and list of gaps.
- `future/README.md` — makes clear that `future/` is aspirational,
  not shipped.
- `demos/Makefile` — `make -C demos` now works from a clean tree;
  `make -C demos libuv` builds the libuv variants; `make -C demos
  gold_ws` builds the gold_ws example.
- `Doxyfile` — minimal config so `ci/docs_build.py` and
  `ci/doxygen_check.py` produce HTML under `docu/`.
- `.gitignore` — build artifacts, coverage data, `__pycache__`, the
  dump file, editor cruft.

### Changed

- `ci/_common.py`
  - `LINK_LIBS` is now computed at import time. `-lnuma` is added
    only when `<numa.h>` is present. `OLSRT_NO_NUMA=1` and
    `OLSRT_LINK_LIBS=...` override the detection.
  - `DEFAULT_INCLUDES` centralises the `-I` set
    (`includes`, `includes/code`, `includes/code/network`,
    `includes/code/streams`, `includes/runtime`).
- `ci/build_check.py`, `ci/build_matrix.py`,
  `ci/coverage_check.py` now import `DEFAULT_INCLUDES` from
  `_common.py` instead of re-declaring it.
- `ci/build_check.py` skips the `--demos` target when `make` is not
  installed.
- `bash.sh` is now a one-line compatibility shim that forwards to
  `scripts/dump.sh`. It will be removed in a future release.

### Fixed

- `read_version()` no longer returns `None` on every call. The
  `includes/runtime/` directory it was looking for now exists.
- `-Iincludes/runtime` is no longer a dead path in the build tools.
- `-lnuma` no longer breaks link steps on hosts that ship
  `<numa.h>` but not `libnuma` (or vice versa).
- `bash.sh` no longer dumps into the repository root. Output moved
  to `build/dump.txt`, which is gitignored.
- The Persian comments in `bash.sh` are no longer mojibake — the
  new `scripts/dump.sh` uses UTF-8 throughout.
- `--demos` in `ci/build_check.py` no longer fails with
  "no demos/Makefile".

### Removed

- The old `bash.sh` implementation. The shim remains for
  compatibility but the real script lives in `scripts/dump.sh`.

### Security

- `scripts/dump.sh` skips `.git/`, `build/`, `docu/`,
  `docs/sphinx/`, and `__pycache__/` so dumps never leak build
  artifacts or VCS metadata.

## [1.3.3] - 2025-11-14

See [releases/v1.3.3.md](releases/v1.3.3.md).

## [1.3.2] and earlier

See the git history.
