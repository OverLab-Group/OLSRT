# `gold_ws` crash investigation — historical v1.3.2 notes

> **Historical engineering note.** This document records a crash investigation from the v1.3.2 development period. The described patch paths and assumptions may no longer match the current source. Don’t run an old patch script against a newer checkout without reviewing its diff and confirming that the affected code is still present.

## Symptom observed

A load run similar to:

```bash
ab -n 1000 -c 20 http://localhost:8080/style.css
```

produced a nondeterministic segmentation fault after a varying number of requests. The client sometimes reported a connection reset. The inconsistent request count was a clue that the failure was likely a race or lifetime issue rather than a deterministic parser error.

## Root-cause analysis recorded at the time

The investigation traced the request lifecycle:

1. A request created an actor.
2. The actor created a process.
3. The process started a driver thread.
4. The driver registered its scheduler in a global singly linked list.
5. On shutdown, the driver removed the scheduler from that list.

The removal path was not safe when two driver threads shut down concurrently. One thread could free a scheduler node while another thread still used the node as its `prev` pointer during list mutation. The resulting write could target freed memory.

The list was primarily used by `ol_gt_work_steal()`. The v1.3.2 driver loop did not call that function, so the investigation concluded that leaving the list unused was acceptable for that driver architecture. That conclusion was specific to the architecture and call graph inspected at the time.

A second shared-state issue was identified in `router.c`: a process-wide static file buffer was used by concurrent worker requests. Replacing it with per-call allocation removed that shared buffer race in the recorded patch.

## Fixes described in the historical patch

1. The patch script disabled scheduler-list insertion and removal in `src/code/streams/ol_green_threads.c`.
2. `router.c` replaced the shared static file buffer with per-call allocation.

These are the changes described by the original investigation. They should not be copied blindly: current work-stealing or scheduler behavior may have changed, and disabling a list could remove functionality if its consumers have since become active.

## Historical verification procedure

The original notes used a load run such as:

```bash
ab -n 5000 -c 50 http://localhost:8080/style.css
```

They also recommended capturing a debugger backtrace when the crash remained:

```bash
gdb -batch -ex run -ex "thread apply all bt full" ./gold_ws \
  2>&1 | tee /tmp/gdb.log
```

For a sanitizer build, use the project’s supported sanitizer configuration rather than blindly embedding flags in `CC`. Compiler flags, linking flags, and library rebuilds need to agree.

## Follow-up items recorded for the old branch

- Replace the workaround with a scheduler-list design that has a defined synchronization and lifetime strategy, if work stealing is still required.
- Review the green-thread context-switch path and argument passing.
- Make shared statistics counters atomic where concurrent access requires it.
- Keep the request-level file buffer ownership explicit.

Treat this page as an incident record. For a current bug, reproduce it on the current branch, inspect the current code, and add a regression test that captures the actual failure mode.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
