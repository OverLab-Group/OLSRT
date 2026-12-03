# `demos/` — runnable examples

Each `NN_name.c` file is a standalone program that links against
`libolsrt.so`. They exist to show the API in use, not to be a test
suite. `tests/` is the test suite.

## The demos

| File | Shows |
|---|---|
| `01_hello_actor.c` | spawning an actor and sending it a message |
| `02_channel.c` | two coroutines communicating over a channel |
| `03_parallel.c` | fan-out / fan-in with `ol_parallel` |
| `04_timers.c` | timers on the event loop |
| `05_promise.c` | promise resolution and `.then` chains |
| `06_dataflow.c` | dataflow graph evaluation |
| `07_http_server.c` | a minimal HTTP server |
| `08_coroutines.c` | coroutine scheduling |
| `09_supervisor.c` | a supervisor restarting a failing actor |
| `10_reactive.c` | reactive streams |
| `11_streams.c` | stream operators |
| `12_semaphores.c` | semaphore coordination |
| `13_actor_supervisor.c` | supervisor trees |
| `14_actor_channel.c` | actor <-> channel interop |
| `15_reactive_loop.c` | reactive loop |
| `16_full_stack.c` | actor + channel + promise together |
| `17_oroutines.c` | oroutines |

## Building

```sh
make -C demos
```

The Makefile:

1. builds `libolsrt.so` from `../src/code/streams/*.c` and
`../src/code/network/*.c` into `../build/demos/`
2. builds every `demos/*.c` against it
3. links with `rpath=$PWD/../build/demos` so you can run the
binaries from anywhere

Override the compiler with `make -C demos CC=clang`. Skip the numa
link flag with `make -C demos NO_NUMA=1`.

### libuv variants

```
make -C demos libuv
```

Builds `demos/libuv/*.c` against a system libuv (via
`pkg-config --cflags --libs libuv`). Skipped cleanly when libuv is
not installed.

### gold_ws

```
make -C demos gold_ws
```

Delegates to `demos/gold_ws/Makefile` if it exists. `gold_ws` is an
unrelated PHP/HTTP sample that uses OLSRT as a library; it is not
part of the main demo set.

## Benchmarks

`demos/bench/` contains micro-benchmarks:

- `demos/bench/olsrt/*.c` — OLSRT benchmarks
- `demos/bench/libuv/*.c` — matching libuv benchmarks

See `demos/bench/BENCHMARK.md` for methodology and results.

## Cleaning

```
make -C demos clean
