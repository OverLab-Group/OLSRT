# libuv mirrors — equivalence notes for the OLSRT demo set

These programs model the workloads in the OLSRT demo suite using libuv and, where libuv does not expose a matching primitive, pthread-based helpers.

The comparison is intentionally not dressed up as perfect one-to-one parity. libuv has no built-in actor, channel, promise, supervisor, dataflow, or reactive-stream abstraction. For those rows, the mirror is a workload emulation. The question is: **what code and runtime machinery does this workload require in each model, and what does the measurement show on this machine?**

## Pair-by-pair mapping

| # | OLSRT demo | libuv-side model | Comparison |
|---|---|---|---|
| 01 | `hello_actor` | `uv_queue_work` per request; collect result on loop thread | Partial — no native actor abstraction |
| 02 | `channel` | pthread mutex + condition variable + linked list | Partial — no native channel |
| 03 | `parallel` | `uv_queue_work` with default UV thread pool | Direct |
| 04 | `timers` | `uv_timer_t` | Direct |
| 05 | `promise` | custom state structure + pthread condition variable | Partial — no native promise |
| 06 | `dataflow` | two `bench_channel_t` queues and a worker thread | Partial — no native dataflow graph |
| 07 | `http_server` | `uv_tcp_t` accept loop | Direct workload comparison |
| 08 | `coroutines` | two pthreads with condition-variable ping-pong | Partial — no native coroutine |
| 09 | `supervisor` | `uv_spawn` plus custom restart logic | Partial — no native supervisor |
| 10 | `reactive` | `uv_timer_t` plus user callback | Partial |
| 11 | `streams` | `uv_timer_t` plus demand counter | Partial |
| 12 | `semaphores` | `uv_sem_t` | Direct |
| 13 | `actor_supervisor` | pthreads plus restart loop | Partial |
| 14 | `actor_channel` | `bench_channel_t` plus worker thread | Partial |
| 15 | `reactive_loop` | `uv_timer_t` | Partial |
| 16 | `full_stack` | `uv_tcp_t` plus worker thread and queue | Partial |

## Build

```bash
make
make clean
```

The build requires libuv development headers and library files. On Debian/Ubuntu, install `libuv1-dev`. If pkg-config is available, check the detected version:

```bash
pkg-config --modversion libuv
```

You can select a compiler for the Makefile:

```bash
make CC=clang
```

## Thread-pool configuration

libuv’s default thread pool size is controlled by `UV_THREADPOOL_SIZE` and defaults to four workers. Demo 03 uses it directly; demos 01 and 06 also use the pool as part of their workload.

To change the size for an experiment:

```bash
UV_THREADPOOL_SIZE=8 ./03_parallel
```

Match the OLSRT worker configuration when that is relevant to the comparison, and record the setting in the results.

## Metrics

The programs print a `--- metrics ---` section. The usual fields are:

- `wall_time_ms` — elapsed time measured inside the demo;
- `cpu_user_ms` — user-mode CPU consumed by the process;
- `cpu_sys_ms` — kernel-mode CPU consumed by the process;
- `rss_kb` — current resident set size, typically read from `/proc/self/status`.

`/usr/bin/time -v` reports process-level elapsed time and peak resident memory. Use both when needed: internal measurements may exclude startup and dynamic linking, while process-level timing includes them.

## Notes before interpreting results

- **Startup cost:** OLSRT may pay for loading its shared library, actor-associated arenas, and driver threads. libuv’s setup path is different. That difference is real, but say exactly which interval you measured.
- **Memory:** an actor-associated arena is not directly comparable to a libuv handle. Avoid “per actor versus per handle” claims unless the resource model is defined.
- **Native rows:** 03, 04, 07, and 12 are the closest direct comparisons in this suite. A result still depends on workload details and the machine.
- **Emulated rows:** these compare a way to express a workload, not the same primitive. They should not be summarized as a direct runtime-overhead contest.
- **Keep the losing rows:** performance work needs the full picture. If OLSRT loses a workload, that is a signal to inspect—not a reason to delete the result.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
