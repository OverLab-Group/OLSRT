# OLSRT CI — the project’s validation toolbox

The scripts in `ci/` are small, focused checks for the codebase. The point is to make validation repeatable and easy to inspect—not to build a black box that prints “green” while hiding what it actually ran.

Most scripts can be invoked directly from the repository root:

```bash
python3 ci/run_all.py
python3 ci/run_all.py --keep-going
python3 ci/run_all.py --only build_check.py,warnings_check.py
python3 ci/run_all.py --list
```

`--keep-going` is especially useful while cleaning up several findings. It lets the runner continue and report more failures in one pass. Use the focused mode when iterating on one subsystem, then run the full suite before calling the work complete.

## Operating rules

The CI tools are designed around a few practical rules:

1. **Keep dependencies light.** The scripts are intended to use the Python standard library. If a check relies on an external compiler or analyzer, it detects the executable at runtime.
2. **Make skips visible.** An optional tool missing from the host should be reported as skipped, not quietly presented as passed.
3. **Keep output readable.** Reports use plain text and a clear pass/fail/skip summary so they can be inspected in a terminal or CI log.
4. **Use meaningful exit codes.** Success is `0`; a validation failure is `1`; usage errors are `2` where the individual script follows that convention.
5. **Avoid source side effects.** The checks should not leave source files modified. If a future tool needs to write files, its cleanup behavior must be explicit.
6. **Don’t over-read a green result.** A check only proves the criteria it actually tests. For example, a build pass does not prove thread safety or API lifecycle correctness.

## Tool inventory

This is the repository’s documented CI inventory. Optional integrations and availability may vary by host; inspect the script and its report for the exact behavior.

### Core build and project integrity

| Script | What it checks |
|---|---|
| `verify.py` | Sanitizer-oriented build and test execution |
| `doxygen_check.py` | Public API documentation structure and coverage |
| `build_check.py` | Shared-library build |
| `warnings_check.py` | `-Wall -Wextra` warning count against `.warnings-budget` |
| `version_check.py` | Version declarations agree where the checker expects them |
| `run_all.py` | Orchestrates the applicable checks |

### Code quality and analysis

| Script | External tools / focus |
|---|---|
| `format_check.py` | `clang-format`, `uncrustify`, `astyle` |
| `lint_check.py` | `clang-tidy`, `cppcheck`, `sparse`, `smatch`, `splint` |
| `static_analysis.py` | `clang --analyze`, Infer, Semgrep, CodeQL, PVS-Studio |
| `include_check.py` | Header self-containment and include-what-you-use |
| `spelling_check.py` | codespell, typos |
| `license_check.py` | REUSE, ScanCode, licensecheck |
| `complexity_check.py` | lizard, pmccabe |

### Security checks

| Script | External tools / focus |
|---|---|
| `security_scan.py` | Semgrep, Snyk, Trivy, Grype |
| `secrets_check.py` | Gitleaks, TruffleHog |

Security tools are only as useful as their configuration and database freshness. Review findings; don’t auto-dismiss them just because a tool is optional or noisy.

### Testing, dynamic analysis, and coverage

| Script | What it checks |
|---|---|
| `sanitizer_matrix.py` | Per-sanitizer build/run configurations (ASan, UBSan, MSan, TSan, LSan) |
| `valgrind_check.py` | Memcheck, Helgrind, DRD, Massif when Valgrind is available |
| `coverage_check.py` | gcov, lcov, llvm-cov integration |
| `fuzz_check.py` | libFuzzer, AFL++, honggfuzz integration |
| `flaky_check.py` | Repeated runs to surface nondeterministic outcomes |

### Build matrix, headers, and packaging

| Script | What it checks |
|---|---|
| `build_matrix.py` | Available compiler × C standard × optimization combinations |
| `cmake_check.py` | CMake configure/build/install round trip |
| `install_check.py` | Install prefix, DESTDIR, pkg-config/CMake package paths where available |
| `header_check.py` | Header self-containment and include guards |
| `symbol_check.py` | Exported symbols and visibility |
| `reproducible_check.py` | Byte comparison of builds under controlled `SOURCE_DATE_EPOCH` |
| `docs_build.py` | Doxygen and Sphinx build paths |
| `changelock_check.py` | Keep a Changelog structure |

### Release and project workflow

| Script | What it checks or supports |
|---|---|
| `commit_check.py` | Conventional Commit shape for the configured recent commit range |
| `olsrt_commiter.py` | Interactive commit helper |
| `benchmark_check.py` | Benchmark harness integration when present |

## Reading a report

When a run fails, capture the actual failing script and its command before changing code. A useful debugging loop looks like this:

```bash
python3 ci/build_check.py -v
python3 ci/warnings_check.py -v
python3 ci/run_all.py --keep-going
```

Don’t “fix” a report by increasing a budget, disabling a check, or hiding a warning unless the change is deliberate, justified, and documented. The goal is to reduce real uncertainty in the codebase.

## Adding a CI tool

1. Add a focused script under `ci/`; keep its purpose narrow.
2. Include a short module docstring describing what it checks.
3. Use the shared helpers from `_common.py` where appropriate.
4. Make its working-directory assumptions explicit.
5. Report passed, failed, and skipped checks clearly.
6. Add it to the orchestrator and this inventory when applicable.
7. Test both the “tool available” and “tool missing” paths if it uses an optional binary.

Look at neighboring scripts for the established patterns. Keep the new tool boring, predictable, and easy to debug.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
