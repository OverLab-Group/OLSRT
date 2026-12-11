<!-- This file is an optional excerpt for the root README. Keep it synchronized with BENCHMARK.md. -->

## Benchmarks

OLSRT includes a comparison suite under [`demos/bench/`](demos/bench/) for workloads mirrored with [libuv](https://libuv.org/). Some rows compare native equivalents; others use a pthread-based emulation because libuv does not provide the same abstraction. That distinction is part of the result, not a footnote.

The recorded table is historical and includes a single-run caveat. It is useful as a baseline for finding overhead and designing the next experiment, but it should not be quoted as a current overall performance ranking.

See [`demos/bench/BENCHMARK.md`](demos/bench/BENCHMARK.md) for the machine details, raw table, interpretation, and caveats. Use [`demos/bench/README.md`](demos/bench/README.md) to reproduce the workload.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
