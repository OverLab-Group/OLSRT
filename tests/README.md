# OLSRT tests

Each `test_*.c` file is a standalone C program. It links against
`libolsrt.so` and exits 0 on success, non-zero on failure.

## Current coverage

| Test file | Targets |
|---|---|
| `test_channel_advanced.c` | channels — backpressure, close, timeouts |
| `test_dataflow.c` | dataflow graph evaluation |
| `test_event_loop_timers.c` | event loop + timer wheel |
| `test_memwatch.c` | memwatch allocator tracking |
| `test_oroutines.c` | oroutines |
| `test_promise.c` | promises, then/await chains |
| `test_v133_fixes.c` | regression tests for v1.3.3 fixes |
| `test_wave1.c` | smoke test across the wave-1 API surface |
| `test_arena_p2.c` | arena input validation, alignment, ownership, reset, expansion, and sub-arena lifecycle |

## Gaps

The following modules under `src/code/streams/` do **not** yet have a
dedicated test file. Add one per module when touching the module; a
single-file test that exercises the public API is enough:

- `ol_actor*.c` (hashmap, process, serialize, actor; arena has a dedicated test in `test_arena_p2.c`)
- `ol_async.c`, `ol_await.c`
- `ol_coroutines.c`, `ol_green_threads.c`
- `ol_deadlines.c`, `ol_event_loop.c`, `ol_poller.c`
- `ol_lock_mutex.c`, `ol_parallel.c`, `ol_semaphores.c`
- `ol_reactive.c`, `ol_streams.c`, `ol_supervisor.c`

## Running a single test

From the repository root, with `libolsrt.so` already built into
`build/`:

```

cc -std=gnu11 
-Iincludes -Iincludes/code -Iincludes/code/streams 
-Iincludes/code/network -Iincludes/runtime 
tests/test_promise.c 
-Lbuild -lolsrt -Wl,-rpath,$PWD/build 
-lpthread -lrt -ldl 
-o /tmp/test_promise && /tmp/test_promise

```

If your host ships `<numa.h>`, append `-lnuma` to the link line.
`ci/coverage_check.py` handles this automatically via
`ci/_common.py:LINK_LIBS`.

Or run the suite under gcov with:

```

python3 ci/coverage_check.py --min 0

```

