# OLSRT Architecture

OLSRT is built as runtime infrastructure: low-level pieces provide execution and coordination, higher-level pieces compose those primitives into actors, streams, reactive flows, and dataflow graphs. The architecture is meant to stay inspectable. When a subsystem depends on another one, that relationship should be visible in the code and documented in its contract—not hidden behind a broad “runtime magic” label.

This file describes the repository’s current organization and the intended way to reason about it. It does **not** certify every subsystem as thread-safe, production-ready, or ABI-stable. For guarantees that still need proof, use [`docs/CORE_CONTRACTS.md`](docs/CORE_CONTRACTS.md).

## 1. Source tree: where to look

| Area | Headers | Implementation | Role |
|---|---|---|---|
| Runtime metadata | `includes/runtime/` | corresponding runtime source, if present | Version declarations and shared runtime-wide definitions |
| Streams and concurrency | `includes/code/streams/` | `src/code/streams/` | Execution primitives and higher-level runtime components |
| Networking | `includes/code/network/` | `src/code/network/` | Transport and network-related components |
| Tests | — | `tests/` | Regression checks and current test inventory |
| Examples | — | `demos/` | Small usage paths and combined runtime flows |
| CI | — | `ci/` | Build, quality, security, docs, and validation scripts |
| Future sketches | `future/` | `future/` | Ideas and placeholders that are not part of the shipped build |

A header is the best starting point for the public shape of an API. The implementation tells you what it actually does today. Tests show which behavior is currently exercised. These three can disagree while the project is evolving; when they do, capture the discrepancy and resolve it instead of assuming the most optimistic interpretation.

## 2. Runtime layers

The runtime can be understood in layers. This is a working map rather than a rigid dependency law; the actual dependency graph is defined by source includes and link relationships.

### 2.1 Execution and scheduling

Green threads, coroutines, the parallel pool, and the scheduler-related code represent the execution layer. They answer questions such as: where does work run, how is it resumed, and what state does an execution unit carry?

Context switching and lifecycle behavior are particularly sensitive. An implementation that compiles is not enough: entry arguments, stack lifetime, scheduler ownership, cancellation, and completion transitions need explicit contracts and regression tests.

### 2.2 Coordination primitives

Channels, promises/futures, semaphores, and synchronization-related primitives provide ways for execution units to coordinate and exchange results. Their API shape may look familiar, but semantics matter more than names:

- Does an operation block, return immediately, or suspend a cooperative task?
- What happens when a channel closes while work is pending?
- Which thread may access a value or object?
- Is timeout behavior monotonic and unambiguous?
- What does cancellation mean for an operation already in progress?

Do not infer those guarantees from a type name. Check the declaration, implementation, and tests.

### 2.3 Event loop and poller

The event loop coordinates event-driven callbacks and timers. The poller provides the lower-level readiness mechanism selected by the platform backend. These pieces should remain separable: the event loop owns orchestration; the backend owns platform-specific polling details.

Platform names in code or build flags do not automatically mean that backend is complete. Backend parity must be verified through implementation and platform testing.

### 2.4 Actors and supervision

Actors package message-oriented behavior and lifecycle state. Supervisors add monitoring and restart policy. Actor-associated arenas and mailboxes are part of the lifecycle story: ownership and teardown need to be considered together.

The critical design questions are not just “can an actor receive a message?” They include who owns the actor, what happens during stop or restart, how queued messages are handled, whether the mailbox is safe for concurrent access, and what prevents a supervisor from observing partially destroyed state.

### 2.5 Reactive, streams, and dataflow

Reactive components and streams provide higher-level composition for event/value processing. Dataflow represents connected nodes and edges. They can be useful as expressive layers, but correctness depends on details such as ordering, backpressure, graph mutation, edge inbox delivery, and shutdown.

A demo that shows a source feeding a sink is a starting point. Multi-hop propagation, concurrent producers, error paths, and resource cleanup need dedicated tests before the behavior is treated as a stable contract.

## 3. Networking

The current networking source tree includes TCP and UDP components. The wider set of protocol headers and sketches described in `future/` is not a promise that those protocols are implemented.

Keep the boundary clear:

- `includes/code/network/` and `src/code/network/` are the actual runtime networking tree.
- `future/network/` is design material and placeholder work.
- Protocol support should be considered available only when implementation, build integration, tests, and documentation are all present.

## 4. Build model

OLSRT has two root build entry points:

- `Makefile` — a direct make-based build with `TARGET` and `ARCH` selectors.
- `CMakeLists.txt` — a CMake shared-library build, with an optional static target.

The root Makefile and CMake configuration currently focus on the stream runtime source set; check each build file before assuming all network sources, demos, tests, or future sketches are included in a particular artifact.

CMake uses GNU C extensions because parts of the implementation rely on POSIX/GNU facilities. A C standard setting is not the same as a portability guarantee. Cross-compiling also requires a matching toolchain file/compiler/sysroot; setting an architecture label by itself is not sufficient.

## 5. Public API, ABI, and versioning

Public headers define the API surface, but API stability and binary ABI stability are separate concerns.

- **API compatibility** concerns source-level declarations and behavior.
- **ABI compatibility** concerns exported symbols, calling conventions, layouts, and binary consumers.
- `SOVERSION` is a packaging signal; it does not by itself establish a complete symbol-versioning policy.

Before changing a public declaration, check whether it affects callers, object layout, ownership, or expected state transitions. The roadmap contains planned ABI work, but a planned milestone should not be mistaken for a feature already shipped.

## 6. Concurrency contract is evidence-driven

Concurrency behavior is easy to overstate. OLSRT tracks core contract areas in [`docs/CORE_CONTRACTS.md`](docs/CORE_CONTRACTS.md), including scheduler behavior, threading, ownership, cancellation, synchronization, event-loop lifecycle, and cleanup.

The status rules are deliberately strict:

- **VERIFIED** means implementation, public declarations, documentation, and relevant tests line up.
- **UNVERIFIED** means the contract is not yet backed by enough evidence.
- A passing build, one demo, or a single happy-path test is not sufficient evidence for a broad concurrency guarantee.

This is not paperwork for its own sake. It is how we avoid shipping a runtime whose behavior depends on assumptions that only one contributor knows.

## 7. CI and validation

`ci/` contains standalone Python scripts that exercise different parts of the project. `ci/run_all.py` orchestrates the available checks. Optional tools may skip when they are not installed; read the report rather than treating a skip as a pass.

Validation has layers:

1. Configure/build checks establish that a selected build path works.
2. Unit/regression tests exercise specific behavior.
3. Sanitizers and dynamic tools look for classes of runtime errors.
4. Static analysis and formatting checks inspect source quality.
5. Documentation and header checks protect the project’s public surface.
6. Platform matrices provide evidence only for platforms that actually ran.

No one layer replaces the others.

## 8. How to add or change a subsystem

Use this sequence to keep a feature from becoming a disconnected code island:

1. Define the API and its behavioral contract in the public header.
2. Implement it under the matching `src/code/` subtree.
3. Add focused tests for success paths, boundary conditions, and failure/lifecycle paths.
4. Integrate it into the relevant build and CI checks.
5. Add or update a demo when the feature benefits from a practical usage example.
6. Document dependencies, ownership, threading assumptions, and known limitations.
7. Run the narrow checks first; then run the broader suite.
8. Update the changelog and roadmap only when the project state or plan actually changed.

A feature is not “done” just because the source file exists. It should be buildable, testable, and understandable by someone who did not write it.

## 9. Open architecture work

The open questions are tracked rather than papered over. The contract checklist is the canonical place to see what remains unresolved. The roadmap provides sequencing; it does not replace the evidence required to mark a contract verified.

If you close an architecture gap, update all three sides: implementation, tests, and the contract documentation. Otherwise the next maintainer has to rediscover the result.
