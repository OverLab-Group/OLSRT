# OLSRT — One Language, Simple Runtime

A C runtime for concurrent applications. Actors, channels, promises,
coroutines, and a shared scheduler behind a plain C API.

**Version:** 1.3.5 · **License:** see [LICENSE](LICENSE) · **Status:** working runtime, not yet production-ready

---

## Read this first

Two facts about the current state:

1. **The concurrency core is undocumented.** OLSRT exposes 16
   concurrency models (actors, channels, promises, async/await,
   coroutines, green threads, reactive, streams, dataflow,
   semaphores, locks, parallel, event loop, poller, deadlines,
   supervisor). Whether they share a single scheduler — and what its
   interface is — is currently a `TODO` in
   [ARCHITECTURE.md](ARCHITECTURE.md). Until that section is filled
   in, treat the headers as the API and the `.c` files as the
   semantics.

2. **`future/` is aspirational.** It contains sketches of a
   multi-language compiler and ~70 network protocols. None of it is
   built or shipped. See [future/README.md](future/README.md).

If you need something stable today, use `src/code/streams/` and
`src/code/network/` — that is the real runtime.

---

## Quick start

```sh
# Build the shared library
cmake -S . -B build
cmake --build build -j

# Run the first demo
cc -std=gnu11 \
   -Iincludes -Iincludes/code -Iincludes/code/streams \
   -Iincludes/code/network -Iincludes/runtime \
   demos/01_hello_actor.c \
   -Lbuild -lolsrt -Wl,-rpath,$PWD/build \
   -lpthread -lrt -ldl \
   -o /tmp/hello_actor && /tmp/hello_actor
```

On a host that ships `<numa.h>`, append `-lnuma` to the link line.
The CI tools detect this automatically via
`ci/_common.py:LINK_LIBS`.

Or run every build check:

```
python3 ci/build_check.py -v
```

---

## What's in the box

| Directory ↕▾ | Contents ↕▾ |
|---|---|
| −`includes/` | public headers — `olsrt.h` is the umbrella; `includes/code/streams/` is the concurrency API; `includes/code/network/` is TCP/UDP |
| −`src/` | implementation — mirrors `includes/` |
| −`demos/` | 17 runnable examples, one per feature (see [demos/README.md](https://demos/README.md)) |
| −`tests/` | C test programs (see [tests/README.md](https://tests/README.md)) |
| −`ci/` | 30+ Python checkers (see [ci/README.md](https://ci/README.md)) |
| −`docs/` | user-facing docs site + CHANGELOG + release notes |
| −`scripts/` | developer scripts (`scripts/dump.sh`) |
| −`future/` | **aspirational designs, not built** (see [future/README.md](https://future/README.md)) |
⚙

---

## Documentation

- ARCHITECTURE.md — layers, versioning, CI contract
- ROADMAP.md — what's shipped, what's next
- [docs/CHANGELOG.md](https://docs/CHANGELOG.md) — release history
- [docs/releases/](https://docs/releases/) — per-release notes
- [ci/README.md](https://ci/README.md) — CI tool catalog
- [tests/README.md](https://tests/README.md) — test coverage and gaps
- [future/README.md](https://future/README.md) — why `future/` exists

---

## Building

### CMake (recommended)

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
cmake --install build --prefix /usr/local   # optional
```

### Manual

```
mkdir -p build
cc -std=gnu11 -fPIC -shared -O2 \
   -Iincludes -Iincludes/code -Iincludes/code/streams \
   -Iincludes/code/network -Iincludes/runtime \
   src/code/streams/*.c src/code/network/*.c \
   -lpthread -lrt -ldl \
   -o build/libolsrt.so
```

### Cross-compilation

Set `CC` and `OLSRT_LINK_LIBS` to override the toolchain and link
libraries:

```
CC=aarch64-linux-gnu-gcc \
OLSRT_LINK_LIBS="-lpthread -lrt -ldl" \
cmake -S . -B build-arm64
```

`OLSRT_NO_NUMA=1` forces the linker to drop `-lnuma` even on hosts
that have `<numa.h>` — useful for static cross-builds where the
target sysroot lacks libnuma.

---

## Testing

```
# Full coverage run (needs gcov)
python3 ci/coverage_check.py --min 0

# Or compile a single test manually
cc -std=gnu11 \
   -Iincludes -Iincludes/code -Iincludes/code/streams \
   -Iincludes/code/network -Iincludes/runtime \
   tests/test_promise.c \
   -Lbuild -lolsrt -Wl,-rpath,$PWD/build \
   -lpthread -lrt -ldl \
   -o /tmp/test_promise && /tmp/test_promise
```

---

## CI tools

30+ self-contained checkers under `ci/`. Every tool:

- works from any directory (`chdir_to_root()`)
- skips cleanly when an optional external binary is missing
- exits 0 on success, non-zero on failure
- accepts `-v/--verbose`

Quick reference:

```
python3 ci/build_check.py          # build libolsrt.so
python3 ci/cmake_check.py          # configure/build/install round trip
python3 ci/coverage_check.py       # gcov line coverage
python3 ci/doxygen_check.py        # public-API doc coverage
python3 ci/commit_check.py         # Conventional Commits
python3 ci/changelock_check.py     # Keep a Changelog format
```

See [ci/README.md](https://ci/README.md) for the full list.

---

## Versioning

The version lives in `includes/runtime/ol_globals.h`. Bump
`OL_VERSION_PATCH` for fixes, `OL_VERSION_MINOR` for features,
`OL_VERSION_MAJOR` for breaking changes. `OL_VERSION_TWEAK` is for
hotfix rebuilds and is normally 0.

`ci/_common.py:read_version()` parses these macros.

---

## Contributing

- Every commit should follow Conventional Commits
(`feat(actor): ...`, `fix(channel): ...`). `ci/commit_check.py`
enforces this.
- Every release should follow Keep a Changelog.
`ci/changelock_check.py` enforces this.
- Stage files explicitly. Never `git add .` or `git add -A` — see
the v1.3.5 incident in [docs/CHANGELOG.md](https://docs/CHANGELOG.md).
- New public functions need a Doxygen block above the prototype in
the header. `ci/doxygen_check.py` enforces this.

---

## License

See LICENSE.

</BDS:create_file>

<BDS:create_file fileName="ci/README.md">
```markdown
# `ci/` — Python CI toolsuite

Every script here is an independent, self-contained checker. There is
no master runner: pick the tools you need and run them. `verify.py`
runs the whole suite if you want one command.

## Contract

All tools share `_common.py`:

| Helper | Purpose |
|---|---|
| `chdir_to_root()` | switch CWD to the repo root regardless of where you invoked from |
| `has_tool(name)` | true if `name` is on PATH |
| `which(name)` | absolute path to `name`, or None |
| `first_available(*names)` | first executable found among `names` |
| `run(cmd, ...)` | subprocess wrapper; returns `(rc, stdout, stderr)`, never raises |
| `read_version()` | parse `MAJOR.MINOR.PATCH` from `includes/runtime/ol_globals.h` |
| `Reporter` | accumulate pass/fail/skip and print a summary |
| `LINK_LIBS` | platform link flags (`-lpthread -lrt -ldl`, plus `-lnuma` when `<numa.h>` is present) |
| `DEFAULT_INCLUDES` | the standard `-I` set every C compile uses |

`LINK_LIBS` is computed at import time:

- `OLSRT_LINK_LIBS="-lpthread -lrt -ldl"` overrides the whole list
- `OLSRT_NO_NUMA=1` forces `-lnuma` off even when `<numa.h>` exists

That means cross-builds and minimal containers no longer fail with
`cannot find -lnuma`.

## Conventions

- Exit code 0 on success, non-zero on failure.
- Every tool accepts `-v/--verbose`.
- Tools that need an optional binary (`cmake`, `gcov`, `lizard`,
  `doxygen`, `sphinx-build`, `valgrind`, ...) **skip cleanly** when
  the binary is missing. A pipeline should never fail just because
  a developer doesn't have a tool installed.
- Tools never write outside `build/`, a tempdir, or the current
  working tree.

## Tools by category

### Build & install

| Tool | What it does |
|---|---|
| `build_check.py` | build `libolsrt.so` (and optionally `.a` + demos) with `$CC` |
| `build_matrix.py` | matrix of compilers × C standards × optimisation levels |
| `cmake_check.py` | `cmake configure → build → install → verify` round trip in a tempdir |
| `install_check.py` | verify a `cmake --install` layout |
| `reproducible_check.py` | build twice, diff the output |
| `warnings_check.py` | build with `-Wall -Wextra -Werror` and count warnings |

### Compilation

| Tool | What it does |
|---|---|
| `include_check.py` | every `#include "..."` resolves |
| `header_check.py` | headers are self-contained (compile standalone) |
| `symbol_check.py` | every public prototype in a header has a definition in `src/` |
| `version_check.py` | `ol_globals.h` and `docs/CHANGELOG.md` agree on the version |

### Testing

| Tool | What it does |
|---|---|
| `coverage_check.py` | gcov line coverage; fails below `--min` |
| `test_ci.py` | run every `tests/test_*.c` |
| `flaky_check.py` | run a test N times to detect flakiness |
| `valgrind_check.py` | run the test suite under valgrind |
| `sanitizer_matrix.py` | ASan / UBSan / TSan builds |

### Static analysis

| Tool | What it does |
|---|---|
| `complexity_check.py` | cyclomatic complexity (lizard or pmccabe) |
| `static_analysis.py` | clang-tidy / cppcheck |
| `security_scan.py` | clang `-fanalyzer` / scan-build |
| `secrets_check.py` | scan tracked files for secrets |

### Documentation

| Tool | What it does |
|---|---|
| `docs_build.py` | doxygen / sphinx build |
| `doxygen_check.py` | every public prototype has a `@brief` + `@param`/`@return` |
| `spelling_check.py` | spell-check docs and source comments |

### Meta

| Tool | What it does |
|---|---|
| `commit_check.py` | last N commits follow Conventional Commits |
| `changelock_check.py` | `CHANGELOG.md` follows Keep a Changelog |
| `license_check.py` | every source file carries the license header |
| `format_check.py` | clang-format / uncrustify |

### Lint / fuzz

| Tool | What it does |
|---|---|
| `lint_check.py` | cpplint / clang-tidy lint pass |
| `fuzz_check.py` | quick fuzz harness on the public API |

### Orchestrator

| Tool | What it does |
|---|---|
| `verify.py` | run the whole suite, print a single summary |

## Running a single tool

```sh
python3 ci/build_check.py -v
python3 ci/coverage_check.py --min 80
python3 ci/commit_check.py -n 20 --strict

Run from anywhere: every tool calls `chdir_to_root()` on entry.

## Adding a new tool

1. Create `ci/my_check.py`.
2. `from _common import Reporter, chdir_to_root, ...`
3. Call `chdir_to_root()` in `main()`.
4. Use `Reporter("my_check")`.
5. Return `r.exit_code()`.
6. Add a row to the table above.
7. Add the tool to `verify.py` if it should run as part of the suite.

</BDS:create_file>

<BDS:create_file fileName="docs/README.md">
```markdown
# `docs/` — documentation index

| Path | Contents |
|---|---|
| `index.html` | the rendered documentation site (open in a browser) |
| `assets/` | JS and CSS for the site |
| `CHANGELOG.md` | release history, Keep a Changelog format |
| `releases/` | per-release notes (`v1.3.3.md`, `v1.3.5.md`, ...) |

## Related

- [../ARCHITECTURE.md](../ARCHITECTURE.md) — layers, versioning, CI contract
- [../ROADMAP.md](../ROADMAP.md) — what's shipped, what's next
- [../README.md](../README.md) — project entry point
- [../ci/README.md](../ci/README.md) — CI tool catalog
- [../tests/README.md](../tests/README.md) — test coverage and gaps
- [../future/README.md](../future/README.md) — why `future/` exists

## Conventions

- Every released version gets a section in `CHANGELOG.md` and a file
  in `releases/`. The two must agree on the version number —
  `ci/version_check.py` cross-checks this.
- Section headings in `CHANGELOG.md` must use one of the standard
  Keep a Changelog names: Added, Changed, Fixed, Removed, Deprecated,
  Security. `ci/changelock_check.py` enforces this.
- Version headers are `## [x.y.z] - YYYY-MM-DD`. `[Unreleased]` is
  allowed for work in progress.

