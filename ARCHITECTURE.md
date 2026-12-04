# OLSRT Architecture

Status: **draft** — sections marked `TODO` need to be filled in by a
maintainer. Everything below is derived from the repository layout
and the public headers; it does not claim to describe the
implementation of the concurrency core, which lives in the source
files themselves.

## Layers

```

includes/olsrt.h            umbrella header (public API entry point)
includes/ol_platform.h      platform detection (Linux/macOS/BSD/Windows)
includes/ol_compat.h        portability shims
includes/code/network/      public networking headers (TCP, UDP)
includes/code/streams/      public concurrency headers (28 modules)
includes/runtime/           version macros (ol_globals.h)
src/code/network/           networking implementation
src/code/streams/           concurrency implementation
demos/                      runnable examples, one per feature
tests/                      C test programs
ci/                         Python CI tools (see ci/README.md)
docs/                       user documentation and changelog
future/                     aspirational designs, NOT shipped

```

## Concurrency model

OLSRT exposes several ways to express concurrency:

- **Actors** (`ol_actor*.{h,c}`) — mailbox-based, supervised.
- **Channels** (`ol_channel.{h,c}`) — typed, bounded/unbounded queues.
- **Promises / async / await** (`ol_promise`, `ol_async`, `ol_await`).
- **Coroutines / green threads** (`ol_coroutines`, `ol_green_threads`).
- **Reactive / streams / dataflow** (`ol_reactive`, `ol_streams`,
  `ol_dataflow`).
- **Semaphores / locks / parallel** (`ol_semaphores`,
  `ol_lock_mutex`, `ol_parallel`).
- **Event loop / poller / deadlines** (`ol_event_loop`, `ol_poller`,
  `ol_deadlines`).
- **Supervision** (`ol_supervisor`).

The shared core is a critical architectural area that must
be documented and verified against the implementation.

The authoritative contract inventory is maintained in:

- `docs/CORE_CONTRACTS.md`

The current documentation does not yet establish a verified,
unified contract for the following areas:

1. Scheduler / executor ownership and integration.
2. Actor, Promise, Coroutine and Event Loop execution semantics.
3. Threading model and synchronization guarantees.
4. Memory ownership and lifetime rules.
5. Cancellation propagation.
6. Resource cleanup and shutdown behavior.

These properties MUST be derived from the implementation and
tests. They MUST NOT be assumed from public API names alone.

Each contract must eventually identify:

- The responsible implementation files.
- The public API involved.
- The observable behavior.
- The applicable invariants.
- The tests that verify the behavior.
- Known limitations.

Until these contracts are verified, OLSRT must not claim a
single shared scheduler, universal thread safety, or unified
cancellation semantics merely because related APIs exist.

Until this section is filled in, treat the 28 header files under
`includes/code/streams/` as the authoritative API surface and read
the corresponding `.c` files for semantics.

## Versioning

The single source of truth is `includes/runtime/ol_globals.h`. Bump
`OL_VERSION_PATCH` for bug fixes, `OL_VERSION_MINOR` for new
features, `OL_VERSION_MAJOR` for breaking changes. `OL_VERSION_TWEAK`
is reserved for hotfix rebuilds of the same release and is normally 0.

`ci/_common.py:read_version()` parses these macros, so keep the
format exact.

## CI contract

Every script under `ci/` is an independent, self-contained checker
that:

- calls `chdir_to_root()` from `ci/_common.py` so it can be run from
  anywhere;
- returns exit code 0 on success and non-zero on failure;
- accepts `-v/--verbose` and (usually) `--list`;
- uses `Reporter` for consistent pass/fail/skip output.

Tools that depend on optional external binaries (`cmake`, `lizard`,
`gcov`, `doxygen`, `sphinx-build`, ...) skip cleanly when the tool
is not installed rather than failing the pipeline.

Shared constants (`LINK_LIBS`, `DEFAULT_INCLUDES`) live in
`ci/_common.py` so a new library or include directory is a one-line
change instead of a sweep across every script.

## `future/`

Everything under `future/` is an aspirational sketch, not shipped
code. See `future/README.md` for the rules on graduating a sketch
into the real tree.
