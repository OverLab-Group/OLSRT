# OLSRT tests — regression coverage and current gaps

Tests are where runtime behavior gets pinned down. A demo can show a component in action; a test should make a specific expectation repeatable and fail when that expectation breaks.

The current test sources are standalone C programs (`test_*.c`). They generally link against `libolsrt.so` and return zero on success, non-zero on failure. The exact test runner and compile flags depend on the CI path, so use `ci/verify.py` and the individual CI scripts rather than assuming every test is compiled identically.

## Test inventory

The table reflects the test files documented in this repository snapshot. Check the source file for its actual assertions and setup before claiming coverage of a broader contract.

| Test file | Focus |
|---|---|
| `test_channel_advanced.c` | Channel behavior including backpressure, close, and timeouts |
| `test_dataflow.c` | Dataflow graph evaluation |
| `test_event_loop_timers.c` | Event loop and timer behavior |
| `test_memwatch.c` | Memory-watch allocator tracking |
| `test_oroutines.c` | ORoutines API |
| `test_promise.c` | Promise state, continuation, and await paths |
| `test_v133_fixes.c` | Regression checks associated with v1.3.3 fixes |
| `test_wave1.c` | Smoke coverage across the Wave 1 API surface |
| `test_arena_p2.c` | Arena validation, alignment, ownership, reset, expansion, and sub-arena lifecycle |

## Known coverage gaps

The modules below were listed as lacking a dedicated test file in this snapshot. Treat this as a starting audit list; a file may have gained tests since this document was written.

- `ol_actor*.c` — actor hashmap, process, serialization, and actor logic (the arena has `test_arena_p2.c`)
- `ol_async.c`, `ol_await.c`
- `ol_coroutines.c`, `ol_green_threads.c`
- `ol_deadlines.c`, `ol_event_loop.c`, `ol_poller.c`
- `ol_lock_mutex.c`, `ol_parallel.c`, `ol_semaphores.c`
- `ol_reactive.c`, `ol_streams.c`, `ol_supervisor.c`

When you touch one of these modules, add a focused test that exercises its public API. Start with one reliable regression case; expand to boundary, failure, and concurrency cases as the contract becomes clearer.

## Run a single test manually

With `libolsrt.so` already built and available under `build/`, a test can be compiled along these lines:

```bash
cc -std=gnu11 \
  -Iincludes -Iincludes/code -Iincludes/code/streams \
  -Iincludes/code/network -Iincludes/runtime \
  tests/test_promise.c \
  -Lbuild -lolsrt -Wl,-rpath,"$PWD/build" \
  -lpthread -lrt -ldl \
  -o /tmp/test_promise

/tmp/test_promise
```

If the host’s dependency setup requires NUMA linkage, include `-lnuma`. The project’s `ci/_common.py` handles this through its `LINK_LIBS` detection and overrides.

For a coverage run:

```bash
python3 ci/coverage_check.py --min 0
```

The `--min 0` threshold is useful for inspecting a coverage report without imposing a floor. It does not mean the project has adequate coverage.

## What makes a good runtime test

For concurrency-sensitive code, a happy path is only the first layer. Depending on the API, test:

- state transitions and completion behavior;
- empty/full/closed/boundary cases;
- timeouts and error propagation;
- ownership and destruction order;
- multiple producers or consumers where supported;
- cancellation and shutdown races where those contracts exist;
- repeatability under sanitizer and stress configurations.

Keep the test deterministic where possible. If it depends on sleeps or scheduler timing, explain why and consider whether a synchronization primitive can make the expectation explicit.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
