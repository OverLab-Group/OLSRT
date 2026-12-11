# OLSRT — OverLab Streams Runtime

<p align="center">
  <img src="assets/olsrt.png" alt="OLSRT logo" width="220">
</p>

<p align="center">
  <strong>A C runtime foundation for concurrency, streams, and the systems built around them.</strong>
</p>

OLSRT ( **OverLab Streams Runtime** ) is a runtime project from OverLab Group. It is built in C and focuses on the lower-level machinery that higher-level runtimes need: execution, coordination, event-driven work, stream processing, actors, and related runtime primitives.

The idea is straightforward: give developers a runtime layer they can inspect, reason about, and build on. OLSRT is not trying to be a language, a framework, or a magical abstraction that hides every implementation detail. It is meant to be infrastructure.

> **Project status:** OLSRT is actively developed. Some subsystems have tests and demos; others still need stronger contracts, broader platform coverage, or more complete validation. Treat the source, tests, and current CI results as the authority—not a roadmap item or a demo label.

## What OLSRT is aiming to be

OLSRT is intended to serve as a reusable runtime layer for projects beyond OverLab Group. Its scope is closer to the runtime infrastructure represented by projects such as libuv, libev, or Tokio than to a complete application platform. Those projects are useful points of comparison, not a claim that OLSRT already matches their maturity or feature coverage.

The long-term direction includes a stable C-facing surface that other languages and systems can bind to. That direction does not mean every binding or every planned subsystem is available today.

## What’s in the tree today

The repository contains several families of runtime components. Their exact maturity varies; check the relevant headers, implementation, tests, and demos before depending on a behavior.

| Area | What it is for | Where to look |
|---|---|---|
| Channels | Passing values between execution contexts | `includes/code/streams/`, `src/code/streams/` |
| Promises / futures | Representing completion and asynchronous results | `includes/code/streams/`, `src/code/streams/` |
| Event loop and poller | Driving event-based work and I/O readiness | `includes/code/streams/`, `src/code/streams/` |
| Green threads and coroutines | Cooperative execution primitives | `includes/code/streams/`, `src/code/streams/` |
| Actors and supervisors | Message-oriented units and lifecycle coordination | `includes/code/streams/`, `src/code/streams/` |
| Parallel pool | Dispatching work across workers | `includes/code/streams/`, `src/code/streams/` |
| Reactive and streams | Composable processing of events and values | `includes/code/streams/`, `src/code/streams/` |
| Dataflow | Connecting nodes into a processing graph | `includes/code/streams/`, `src/code/streams/` |
| TCP / UDP | Network transport components | `includes/code/network/`, `src/code/network/` |
| Actor arena and hashmap | Supporting storage and actor-associated state | `includes/code/streams/`, `src/code/streams/` |

This table is an orientation map, not a guarantee that every item is production-ready. `docs/CORE_CONTRACTS.md` records the runtime contracts that still require evidence. The demos show usage paths, but a demo alone is not a complete correctness proof.

## Build OLSRT

You can use either the root Makefile or CMake. The two build paths serve different workflows; neither should be read as proof that every listed target platform is currently tested.

### Requirements

For a typical Linux build, you’ll need:

- a C compiler with GNU C11 support;
- GNU Make or CMake, depending on the build path;
- pthreads and the platform libraries used by the runtime;
- Python 3 for the CI scripts (Python standard library only for the scripts themselves).

Optional quality tools are detected by the corresponding CI checks. Missing optional analyzers may result in a visible skip rather than a hard failure.

### Make

```bash
make TARGET=linux ARCH=x86_64
```

The root Makefile builds the source files in `src/code/streams/` and places objects and the shared library under target-specific `build/` and `bin/` paths. Check `make help` for the supported target names and convenience commands.

The Makefile’s `TARGET` and `ARCH` variables select build labels and platform flags. They do **not** automatically configure a cross-compiler or supply a toolchain. For cross-compilation, make sure the compiler and sysroot match the target.

### CMake

```bash
cmake -S . -B build
cmake --build build
```

Useful options currently defined in `CMakeLists.txt`:

| Option | Default | Purpose |
|---|---:|---|
| `BUILD_STATIC` | `OFF` | Also build a static library target |
| `BUILD_TESTS` | `OFF` | Ask CMake to configure tests when a usable `tests/CMakeLists.txt` is present |
| `ENABLE_CROSS_COMPILE` | `OFF` | Informational switch; a toolchain file is still required for real cross-compilation |
| `GENERATE_PKGCONFIG` | `OFF` | Enable the guarded CMake package-config generation path when its template exists (the option name is historical; it does not generate a `.pc` file) |

The install rules place library artifacts under `lib` and public headers under `include/olsrt`. Review the current package-generation rules before assuming that a complete CMake package export or pkg-config integration is available.

## Run the CI toolsuite

Start with the project’s own validation runner:

```bash
python3 ci/run_all.py --keep-going
```

`--keep-going` lets the runner report more than the first failure. That is useful when you’re auditing a branch or cleaning up a batch of issues. For a focused check, run an individual script:

```bash
python3 ci/build_check.py
python3 ci/warnings_check.py
python3 ci/format_check.py
python3 ci/doxygen_check.py
```

The CI directory includes checks for builds, formatting, warnings, headers, documentation, sanitizers, static analysis, security tooling, coverage, and other maintenance tasks. Some checks rely on optional external programs; their output should tell you whether a check passed, failed, or skipped. Read `ci/README.md` for the actual inventory and invocation patterns.

A green check only means the check ran and met its defined criteria. It does not automatically establish every concurrency contract, every supported-platform claim, or production suitability.

## Build and run demos

The demos are intended to make the runtime easier to approach: they show small working paths through individual components and combinations of components.

```bash
make -C demos
```

Some demo targets depend on optional libraries or separate Makefiles. Read `demos/README.md` first, and check the individual demo source when you need to understand exactly what it exercises. `demos/gold_ws/` is an example with a more complete server shape; it is still a demo and should not be treated as a blanket production certification.

## Project map

```text
.
├── includes/                 Public and internal headers
│   ├── code/streams/         Stream/runtime subsystem APIs
│   ├── code/network/         Networking APIs
│   └── runtime/              Shared runtime metadata, including version info
├── src/                      Implementations
│   └── code/
│       ├── streams/
│       └── network/
├── tests/                    Current test sources and test notes
├── future/                   Aspirational sketches; not shipped runtime code
├── demos/                    Runnable examples and combined flows
├── ci/                       Python validation tools
├── docs/                     Changelog, contracts, release notes
├── ROADMAP.md                Planned work and long-range direction
├── ARCHITECTURE.md           Current architecture map and open questions
├── Makefile                  Root Make build
└── CMakeLists.txt             CMake build configuration
```

## Contributing

OLSRT is a systems project. A small patch that makes a contract explicit or fixes a real lifecycle bug is often more valuable than a large feature with unclear ownership or incomplete tests.

Before changing a subsystem:

1. Read its public header and implementation.
2. Check `docs/CORE_CONTRACTS.md` for unresolved guarantees.
3. Find the tests and demos that exercise it.
4. Keep the patch focused; avoid unrelated formatting or API churn.
5. Run the narrowest relevant check first, then the broader CI runner.
6. Update documentation when behavior, contracts, or build expectations change.

Use explicit staging when preparing commits. Don’t sweep unrelated files into a change just because they happen to be in the working tree.

## Documentation

- [`ARCHITECTURE.md`](ARCHITECTURE.md) — how the source tree is organized and how the runtime layers fit together.
- [`ROADMAP.md`](ROADMAP.md) — version plan, technical debt, future direction, and maintainer handoff notes.
- [`docs/CORE_CONTRACTS.md`](docs/CORE_CONTRACTS.md) — contract checklist and evidence requirements.
- [`docs/CHANGELOG.md`](docs/CHANGELOG.md) — changes recorded by release.
- [`ci/README.md`](ci/README.md) — CI scripts and how to work with them.
- [`tests/README.md`](tests/README.md) — test inventory and known gaps.
- [`demos/README.md`](demos/README.md) — examples and build entry points.
- [`future/README.md`](future/README.md) — what is only a sketch for now.

## License

See [`LICENSE`](LICENSE) for the project’s license.

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
