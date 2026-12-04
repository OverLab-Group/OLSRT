# OLSRT Core Contracts

Status: **UNVERIFIED BASELINE**

This document defines the architectural contracts that must be
verified before OLSRT can be considered a mature infrastructure
runtime.

This is not a claim that the implementation is defective.
It is a list of properties requiring implementation-level evidence.

A contract must not be marked VERIFIED unless its behavior is
supported by implementation analysis and tests.

## 1. Scheduler and Executor

Status: UNVERIFIED

Questions:

- Is there a shared scheduler or executor?
- Which subsystems use it?
- How are tasks submitted?
- What are the scheduling guarantees?
- Is execution cooperative, preemptive, or mixed?
- How are tasks prioritized?
- What happens when the scheduler shuts down?

Required evidence:

- Scheduler implementation source.
- Public API definitions.
- Scheduler lifecycle tests.
- Task scheduling and completion tests.

## 2. Threading Model

Status: UNVERIFIED

Questions:

- How many OS threads can execute runtime tasks?
- Are actors pinned to threads?
- Are coroutines thread-affine?
- Can tasks migrate between worker threads?
- Which APIs are thread-safe?
- Which APIs require external synchronization?

Required evidence:

- Thread creation and management source.
- Thread ownership documentation.
- Thread safety tests.
- Stress tests involving concurrent access.

## 3. Memory Model and Ownership

Status: UNVERIFIED

Questions:

- Who owns actor messages?
- Who owns Promise/Future values?
- How are shared objects protected?
- Which resources require explicit destruction?
- Can callbacks outlive their originating objects?
- What are the lifetime guarantees?

Required evidence:

- Allocation and deallocation paths.
- Public ownership contracts.
- Reference counting or synchronization mechanisms.
- Lifetime and cleanup tests.

## 4. Cancellation

Status: UNVERIFIED

Questions:

- Does cancellation exist at the task level?
- Can cancellation propagate through Promise chains?
- Can actors be cancelled?
- What happens to pending I/O?
- How are cancellation races handled?
- Is cancellation idempotent?

Required evidence:

- Cancellation implementation.
- State transition definitions.
- Cancellation tests.
- Race-condition tests.

## 5. Synchronization

Status: UNVERIFIED

Questions:

- Which synchronization primitives are available?
- Are mutexes recursive?
- What are the semaphore guarantees?
- Are channels safe for concurrent producers and consumers?
- Can deadlocks be detected?
- Are lock ordering constraints documented?

Required evidence:

- Synchronization source.
- Public API contracts.
- Concurrent access tests.
- Deadlock and stress tests.

## 6. Event Loop and Poller

Status: UNVERIFIED

Questions:

- Which I/O backends are supported?
- How are timers integrated?
- How is event-loop shutdown handled?
- Can multiple event loops coexist?
- How are file descriptor lifetimes managed?
- How are errors propagated?

Required evidence:

- Event loop implementation.
- Poller backend implementation.
- I/O lifecycle tests.
- Platform-specific tests.

## 7. Shutdown and Resource Cleanup

Status: UNVERIFIED

Questions:

- What is the runtime shutdown sequence?
- Are pending tasks drained or cancelled?
- Are callbacks prevented from accessing destroyed objects?
- Are worker threads joined?
- Are sockets and descriptors closed deterministically?

Required evidence:

- Shutdown implementation.
- Resource ownership documentation.
- Cleanup tests.
- Sanitizer and leak-check results.

## 8. Contract Verification Rules

A contract may be marked VERIFIED only when:

1. The implementation source has been reviewed.
2. The responsible files are identified.
3. The behavior is documented.
4. Positive tests exist.
5. Relevant failure cases are tested.
6. Concurrency-sensitive cases have been tested where applicable.
7. The contract is consistent with the public headers.

A contract must remain UNVERIFIED when evidence is incomplete.

## 9. Contract Status Summary

| Contract | Status |
|---|---|
| Scheduler / Executor | UNVERIFIED |
| Threading Model | UNVERIFIED |
| Memory Model / Ownership | UNVERIFIED |
| Cancellation | UNVERIFIED |
| Synchronization | UNVERIFIED |
| Event Loop / Poller | UNVERIFIED |
| Shutdown / Cleanup | UNVERIFIED |

## 10. Future Phase Mapping

| Phase | Responsibility |
|---|---|
| Phase 1 | Contract baseline and documentation |
| Phase 2 | Scheduler and execution model |
| Phase 3 | Thread safety and synchronization |
| Phase 4 | Cancellation semantics |
| Phase 5 | Memory ownership and lifecycle |
| Phase 6 | Race and stress testing |
| Phase 7 | Performance verification |
| Phase 8 | Portability and API/ABI stability |
