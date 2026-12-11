# OLSRT benchmark suite

This directory contains a side-by-side workload suite for OLSRT and [libuv](https://libuv.org/). The goal is to measure useful work and make the comparison inspectable—not to manufacture a headline.

OLSRT and libuv do not expose the same abstraction set. libuv is centered around an event loop, I/O, and a worker pool; OLSRT also has actors, channels, promises, supervisors, dataflow, and reactive/stream components. For the features libuv has natively, we can make a direct comparison. For the rest, the libuv version is an emulation built from libuv plus pthread primitives. The results must keep that distinction visible.

## Layout

```text
demos/bench/
├── README.md                 # How to build, run, and interpret the suite
├── BENCHMARK.md              # Recorded run, machine details, results, caveats
├── README-snippet.md         # Optional excerpt for the root README
└── libuv/
    ├── README.md             # Pair-by-pair equivalence notes
    ├── Makefile
    ├── bench_util.h          # Timing, RSS, and CPU measurement helpers
    ├── bench_channel.h       # FIFO helper for emulated channel workloads
    └── 01_*.c ... 16_*.c     # libuv-side benchmark programs
```

OLSRT benchmark sources reuse the corresponding demos under `demos/`; the benchmark versions are intended to avoid educational delays and measure the workload itself.

## Dependencies

- A built OLSRT library and demo programs.
- libuv development files for the comparison side (`libuv1-dev` on Debian/Ubuntu, or the equivalent package for your platform).
- `pkg-config` for discovering libuv.
- `hyperfine` is recommended for repeated measurements; `/usr/bin/time -v` is useful for process-level time and peak RSS.

Check that libuv is visible:

```bash
pkg-config --modversion libuv
```

## Build

```bash
# From the repository root
make -C demos

# Build the libuv mirrors
make -C demos/bench/libuv
```

If a target does not build, record the compiler, command, and error. Don’t silently drop the row from the results table.

## Run a pair

```bash
./demos/01_hello_actor
./demos/bench/libuv/01_hello_actor
```

Each program reports its own internal metrics, typically elapsed wall time, user CPU, system CPU, and resident memory. These internal measurements have a narrower scope than process-level tools: they may exclude startup and dynamic linking.

For process-level timing and peak RSS:

```bash
/usr/bin/time -v ./demos/01_hello_actor
```

## Running the whole suite

The benchmark harness and each program’s own command-line behavior determine how a row should be run. Simple finite demos can be invoked directly. Server demos (`07_http_server` and `16_full_stack`) require a separate client workload, such as `ab`, `wrk`, or `hey`.

Example server workflow:

```bash
# Terminal 1
./demos/07_http_server

# Terminal 2
ab -n 10000 -c 50 http://127.0.0.1:8080/
```

Use matching request counts and concurrency when comparing the OLSRT and libuv versions. Include the server startup and client configuration in the result notes.

## Methodology: keep the comparison honest

- **Match the work.** Confirm that operation counts match in the raw output.
- **Label the implementation.** Mark a row `direct` when both sides use a native equivalent; mark it `emulated` when one side is built from other primitives.
- **Repeat measurements.** A single run is a datapoint, not a performance conclusion. Use repeated runs and report median plus spread where possible.
- **Control the machine.** Avoid running builds or other heavy jobs during measurement. Record CPU, memory, OS/kernel, compiler, libuv version, and OLSRT revision.
- **Keep every result.** Do not remove rows because OLSRT loses. A benchmark that only reports wins is not useful engineering evidence.
- **Report startup costs.** Runtime initialization, arenas, worker/driver threads, and dynamic linking are real costs. Decide whether they’re inside or outside the measurement and say so.
- **Don’t generalize from a demo.** One workload says something about that workload, not about OLSRT overall.

## Results and interpretation

`BENCHMARK.md` contains the recorded run, machine information, tables, analysis, and known caveats. Its results are historical and should be reproduced before being quoted as current or generalized. Keep the raw command and environment alongside any updated table.

The suite is a tool for finding where the runtime pays overhead and where its abstractions may help. It is not a claim that OLSRT is universally faster than libuv.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
