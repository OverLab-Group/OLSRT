# OLSRT demos — see the runtime in motion

The demos are the quickest way to move from “I’ve read the API” to “I’ve seen how this component behaves.” Each example focuses on one runtime feature or a small composition of features.

They’re intentionally practical, but keep the scope in mind: a demo is an executable example, not a full contract specification or a production-readiness stamp. If you need to know ownership, thread-safety, cancellation, or failure semantics, inspect the header, implementation, tests, and `docs/CORE_CONTRACTS.md`.

## Demo lineup

| Demo | Main idea |
|---|---|
| `01_hello_actor` | Actor request/reply flow with promises |
| `02_channel` | Bounded channel and message transfer |
| `03_parallel` | Parallel task dispatch through a worker pool |
| `04_timers` | Event-loop timers, including one-shot and periodic behavior |
| `05_promise` | Promise state and continuation examples |
| `06_dataflow` | Source → processing node → sink graph |
| `07_http_server` | Minimal TCP HTTP server |
| `08_coroutines` | Cooperative producer/consumer |
| `09_supervisor` | Supervision and restart strategies |
| `10_reactive` | Subject and map/filter/take-style operators |
| `11_streams` | Stream operators and backpressure-oriented flow |
| `12_semaphores` | Counting semaphore shared across workers |
| `13_actor_supervisor` | Actors managed by a supervisor |
| `14_actor_channel` | Channel-driven actor pipeline |
| `15_reactive_loop` | Event loop feeding a reactive subject |
| `16_full_stack` | Combined HTTP → actor → promise → channel path |
| `gold_ws/` | Larger HTTP/1.1 server-shaped example with static files and PHP-FPM integration |

The labels describe the demo’s intended focus. For details about what each source actually exercises, open that demo’s `.c` file.

## Build

From the repository root:

```bash
make -C demos
```

The demos Makefile builds the library and demo programs according to its current rules. Optional targets may depend on external packages; the Makefile should report when those are unavailable.

For the larger `gold_ws` example:

```bash
make -C demos gold_ws
```

For libuv comparison programs:

```bash
make -C demos libuv
```

The libuv mirrors and benchmark methodology live under `demos/bench/`. Their equivalence is not always exact: libuv does not provide every OLSRT abstraction natively, so some mirrors combine libuv with pthread primitives. The benchmark docs label those cases rather than pretending the comparison is perfectly symmetric.

## Running examples

Run a built demo from the location expected by its source and Makefile. If it fails to load `libolsrt.so`, check the build output and runtime library path before debugging the demo logic.

Some examples are interactive or server-based and won’t exit by themselves. The HTTP examples, for instance, need requests from another terminal. Read the source comments and the specific demo’s documentation before treating a waiting process as a hang.

## How to use a demo while developing

A productive path:

1. Start with the smallest demo that touches your API change.
2. Add a focused regression test for the behavior you’re changing.
3. Run the demo and test after the patch.
4. If the demo combines several subsystems, isolate the subsystem that actually changed.
5. Update the demo only when the API or expected behavior has changed.

Keep demos readable. They’re often the first place a contributor sees an OLSRT API, so a clean example is part of the project’s developer experience.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
