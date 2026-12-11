# OLSRT Core Contracts

**Status: UNVERIFIED BASELINE**

This document is the runtime’s contract checklist. It tracks the behavior that must be backed by source-level analysis and tests before OLSRT can present itself as mature runtime infrastructure.

The label **UNVERIFIED** is not a claim that the implementation is broken. It means the available evidence does not yet justify a stronger statement. We keep that distinction explicit because concurrency contracts are easy to accidentally overpromise.

A name like “scheduler,” “future,” “actor,” or “channel” does not settle its semantics. The contract must answer how the thing behaves at its boundaries: under contention, during cancellation, on shutdown, and when ownership changes.

## 1. Scheduler and executor

**Status: UNVERIFIED**

Questions to close:

- Is there one shared scheduler or more than one execution mechanism?
- Which subsystems submit work to it, and which bypass it?
- What happens when work is submitted before startup or during shutdown?
- Are scheduling order and fairness guaranteed, best-effort, or unspecified?
- Is execution cooperative, preemptive, or a mix?
- Are priorities supported, and if so, what do they mean?
- What state transitions distinguish queued, running, suspended, completed, and cancelled tasks?

Evidence required:

- Scheduler implementation and the call paths that use it.
- Public API declarations and comments.
- Lifecycle tests covering submission, execution, completion, and shutdown.
- Tests for scheduling edge cases and concurrent submissions.

## 2. Threading model

**Status: UNVERIFIED**

Questions to close:

- How many OS threads can execute runtime work?
- Are actors, green threads, and coroutines thread-affine?
- Can execution migrate between workers?
- Which APIs are thread-safe, internally synchronized, or caller-synchronized?
- Does a callback run on the submitting thread, an event-loop thread, or a worker?
- What happens if an API is called from an unexpected thread?

Evidence required:

- Thread creation and management source.
- Explicit ownership and affinity documentation.
- Concurrent-access and stress tests.
- Tests that exercise the documented thread-safety boundary.

## 3. Memory model and ownership

**Status: UNVERIFIED**

Questions to close:

- Who owns messages, promise values, callback arguments, and returned buffers?
- Which resources require explicit destruction?
- Can a callback or task outlive the object that created it?
- How are shared structures protected?
- Is ownership transferred, borrowed, shared, or copied at each API boundary?
- What happens to queued values when an object closes or is destroyed?

Evidence required:

- Allocation, transfer, and deallocation paths.
- Public ownership contracts.
- Reference counting or synchronization mechanisms where applicable.
- Tests for lifetime, destruction order, and cleanup paths.

## 4. Cancellation

**Status: UNVERIFIED**

Questions to close:

- Does cancellation exist at task level, and what does it guarantee?
- Can it propagate through promise chains, actors, or supervisors?
- What happens to pending I/O and queued callbacks?
- How are cancellation/completion races resolved?
- Is cancellation idempotent?
- Does cancellation mean “stop now,” “request stop,” or “prevent future execution”?

Evidence required:

- Cancellation implementation and state-transition definitions.
- API documentation distinguishing request from completion.
- Cancellation tests and race tests.
- Tests that verify cleanup and ownership after cancellation.

## 5. Synchronization

**Status: UNVERIFIED**

Questions to close:

- Which primitives are provided and what are their exact guarantees?
- Are mutexes recursive, robust, or error-checking?
- What semaphore ordering or wakeup guarantees exist?
- Which channel producer/consumer patterns are supported?
- Are deadlocks detected, or is prevention left to callers?
- Are lock-order rules documented?

Evidence required:

- Synchronization source and public API contracts.
- Concurrent tests for the supported access patterns.
- Deadlock, timeout, and stress tests where relevant.

## 6. Event loop and poller

**Status: UNVERIFIED**

Questions to close:

- Which backends are actually implemented and tested on each OS?
- How are timers represented and scheduled?
- How does event-loop shutdown handle pending events?
- Can multiple event loops coexist?
- Who owns file descriptors and when are they closed?
- How are readiness events, errors, and callback failures propagated?

Evidence required:

- Event-loop and poller implementations.
- Backend-selection logic.
- I/O lifecycle and timer tests.
- Platform-specific tests on the platforms being claimed.

## 7. Shutdown and resource cleanup

**Status: UNVERIFIED**

Questions to close:

- What is the shutdown sequence for the runtime and each subsystem?
- Are pending tasks drained, cancelled, or abandoned?
- Can callbacks access objects after destruction begins?
- Are worker/driver threads joined?
- Are sockets, descriptors, arenas, and synchronization objects released deterministically?
- Can shutdown be called more than once?

Evidence required:

- Shutdown implementation and resource ownership map.
- Cleanup tests for normal and failure paths.
- Sanitizer and leak-check results.
- Repeated shutdown and concurrent shutdown tests where supported.

## 8. Verification rules

A contract can be marked **VERIFIED** only when all applicable points are met:

1. The implementation has been reviewed.
2. The responsible source files and call paths are identified.
3. The public declarations match the implementation.
4. The behavior is documented in plain terms.
5. Positive tests exist.
6. Relevant failure and boundary cases are tested.
7. Concurrency-sensitive behavior has appropriate stress/race coverage.
8. Validation results are recorded for the supported platform/configuration.

If the evidence is incomplete, leave the status as **UNVERIFIED** and say what is missing. Do not promote the status based on a successful build, a demo, or an analyzer report alone.

## 9. Status summary

| Contract | Status |
|---|---|
| Scheduler / Executor | UNVERIFIED |
| Threading Model | UNVERIFIED |
| Memory Model / Ownership | UNVERIFIED |
| Cancellation | UNVERIFIED |
| Synchronization | UNVERIFIED |
| Event Loop / Poller | UNVERIFIED |
| Shutdown / Cleanup | UNVERIFIED |

## 10. Work phases

| Phase | Responsibility | Exit evidence |
|---|---|---|
| Phase 1 | Establish contract baseline and documentation | Source map and unresolved questions recorded |
| Phase 2 | Scheduler and execution model | Defined state model, lifecycle tests |
| Phase 3 | Thread safety and synchronization | Documented API boundaries, stress tests |
| Phase 4 | Cancellation semantics | Defined propagation and race tests |
| Phase 5 | Memory ownership and lifecycle | Ownership map and destruction tests |
| Phase 6 | Race and stress testing | Repeatable concurrency test results |
| Phase 7 | Performance verification | Controlled benchmark methodology and results |
| Phase 8 | Portability and API/ABI stability | Platform evidence and compatibility policy |

The roadmap sequences this work, but this file defines the evidence bar. Close a contract by updating the implementation, tests, and this document together.
