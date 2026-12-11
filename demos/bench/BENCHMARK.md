# OLSRT vs libuv — recorded benchmark run

**Historical single-run snapshot**

This file records the benchmark run dated **2026-11-09**. It is useful as a baseline for investigation, not as a current performance guarantee. Each demo was run once in the recorded table. Repeat the measurements before quoting them publicly or drawing conclusions about general performance.

Reproduce the run using the harness and methodology described in [`README.md`](README.md). Keep the machine and tool versions with the results.

## Machine

| Field | Value |
|---|---|
| CPU | AMD E2-1800 APU (2 cores, 1.7 GHz, 2012) |
| RAM | 3.4 GiB |
| Kernel | 6.12.113+deb13-amd64 |
| Distro | Debian GNU/Linux 13 (trixie) |
| Compiler | cc (Debian 14.2.0-19) 14.2.0 |
| libuv | 1.50.0 |
| Date | 2026-11-09 |
| OLSRT | v1.3.4 |

## Fairness rules used for this run

1. Both sides use the same workload size; `ops_total` in raw output is the check.
2. Both sides include the shared `bench_util.h` measurement code.
3. `native` means libuv provides the primitive directly. `built` means the libuv side models it with pthread or other primitives.
4. Benchmark versions of demos 06, 09, and 13 do not sleep. The educational versions under `demos/` may use delays so their behavior is easier to observe.
5. This harness ran each demo once. Rows with meaningful variance need repeated runs (the original notes recommend hyperfine with ten runs) before a public performance claim. Timer-bound rows may be more stable, but still need environment context.

## Results — one run per demo

| # | Demo | libuv kind | Wall OLSRT (ms) | Wall libuv (ms) | Ratio O/L | Ops/s OLSRT | Ops/s libuv | RSS OLSRT (KB) | RSS libuv (KB) |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| 01 | hello_actor | built | 39.2 | 60.0 | 0.65 | 25517 | 16660 | 2096 | 1984 |
| 02 | channel | built | 2081 | 1978 | 1.05 | 480541 | 505438 | 1976 | 1828 |
| 03 | parallel | **native** | 1.70 | 2.79 | 0.61 | 58852 | 35827 | 1960 | 2076 |
| 04 | timers | **native** | 400.6 | 400.0 | **1.00** | 17 | 17 | 1840 | 1960 |
| 05 | promise | built | 1.69 | 0.26 | 6.51 | 591063 | 3844601 | 1852 | 1680 |
| 06 | dataflow | built | 7.37 | 2.48 | 2.97 | 135660 | 402569 | 2100 | 1848 |
| 07 | http_server | **native** | 888 req/s | 1607 req/s | libuv 1.81× faster | 888 | 1607 | 1996 | 1940 |
| 08 | coroutines | built | **64.8** | 52.0 | **1.25** | 15428 | 19226 | 1936 | 1896 |
| 09 | supervisor | built | 524 | 32.5 | 16.12 | 2 | 31 | 2416 | 2072 |
| 10 | reactive | built | 1.49 | 0.54 | 2.77 | 670084 | 1858981 | 1856 | 1704 |
| 11 | streams | built | 1.21 | 0.54 | 2.23 | 827148 | 1846828 | 1828 | 1656 |
| 12 | semaphores | **native** | 407.0 | 403.2 | **1.01** | 20 | 20 | 2060 | 2108 |
| 13 | actor_supervisor | built | 322 | 1.44 | 223.5 | 9 | 2085 | 2536 | 1852 |
| 14 | actor_channel | built | 5.04 | 6.01 | **0.84** | 198314 | 166346 | 2248 | 1820 |
| 15 | reactive_loop | built | 500.2 | 501.6 | **1.00** | 20 | 20 | 1896 | 1964 |
| 16 | full_stack | built | NA | NA | — | — | — | — | — |

## What the snapshot suggests

### Direct/native rows

| # | Recorded ratio or result | Read it as |
|---|---|---|
| 03 parallel | 0.61 | OLSRT was faster in this single run; variance needs repeated measurement |
| 04 timers | 1.00 | Essentially wall-clock bound in this run |
| 07 HTTP | libuv 1.81× faster | libuv handled more requests per second in this workload |
| 12 semaphores | 1.01 | Near parity in this run |

The measured set is mixed: a contested win, two near-parity rows, and one loss. That is a useful baseline—not a universal ranking.

### Emulated rows

- OLSRT recorded lower wall time on `01_hello_actor` and `14_actor_channel`.
- `02_channel`, `08_coroutines`, and `15_reactive_loop` were within the rough 1.3× parity band in the original interpretation.
- `06_dataflow`, `10_reactive`, and `11_streams` were about 2–3× slower on the OLSRT side in this run.
- `05_promise` showed a larger gap (6.51×).
- `09_supervisor` and `13_actor_supervisor` are not clean primitive-overhead comparisons: the recorded timing was dominated by a supervisor polling interval. The original notes associated this behavior with a planned event-driven supervision change.

These rows need to be re-run with matching semantics and repeated samples before assigning a durable verdict.

## v1.3.4 scheduler comparison note

The recorded notes compared demo 08 across two versions:

| Version | Wall time | Interpretation in the recorded run |
|---|---:|---|
| v1.3.3 | 114 ms | 1000 sequential function calls; no real yield |
| v1.3.4 | 64.8 ms | 1000 cooperative context switches |

The older number was not measuring the same operation. The notes say that `ol_gt_yield` returned immediately in the earlier direct-call path, while v1.3.4 used actual context save/restore cycles. This is a methodology warning: when the implementation changes, confirm that the benchmark still measures equivalent behavior.

libuv’s pthread ping-pong measured 52 ms in the same recorded run. That gives a useful local comparison, but not a portable performance statement.

## Sanitizer caveat recorded at the time

The original benchmark notes state that the real scheduler was disabled under ASan/TSan for that version because raw stack switching was not integrated with sanitizer fiber-switch hooks. The sanitizer configurations used a direct-call path instead.

Treat this as a version-specific historical note. Before relying on it today, inspect the current scheduler code and sanitizer configuration. A benchmark compiled without sanitizers is not a substitute for sanitizer validation.

## What this benchmark does—and does not—claim

It records a particular machine, compiler, libuv version, OLSRT version, workload, and single-run result. It does **not** establish that OLSRT is faster than libuv overall, and it does not replace a repeated, controlled benchmark study.

Before publishing updated results:

1. Run each pair repeatedly; use a median and include spread.
2. Record current machine and software versions.
3. Verify workload counts and semantic equivalence.
4. Preserve losing rows and caveats.
5. Update the table only with the run data, not with a preferred narrative.
