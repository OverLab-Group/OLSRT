# Future tests — parked work and API-dependent cases

Tests land here when they are not ready to compile against the current public API or when they depend on an API decision that has not been settled yet.

These files are **not part of the active test suite**. The current `ci/verify.py` runner selects tests from the active `tests/` tree, so a source file under `future/tests/` should not be treated as executed coverage.

## Current known item

- `test_race_conditions.c` contains C++ lambda syntax (`[](void *arg) { ... }`) in a `.c` file and refers to `ol_actor_mailbox_len`, which is not present in the current API described by the source snapshot. It needs to be rewritten as plain C and updated to the API that is actually available before it can be moved into the active suite.

## Promotion checklist

Before moving a parked test into `tests/`:

1. Confirm the API exists in the public header.
2. Rewrite the test in the language used by the active test build (C for `.c` files).
3. Make its setup and cleanup paths explicit.
4. Ensure it fails on the regression it is intended to catch.
5. Integrate it into the runner and confirm it actually executes.

A test file that does not compile or is not run is a test idea—not active coverage.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
