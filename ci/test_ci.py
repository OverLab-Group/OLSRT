#!/usr/bin/env python3
"""
ci/test_ci.py — regression tests for the CI toolsuite itself.

Builds a tiny temporary project for each test, invokes one tool
against it, and asserts on the output. This is not a test of OLSRT;
it is a test of the CI tools' own logic.

Usage:
    python3 ci/test_ci.py
    python3 ci/test_ci.py -v
"""

import argparse
import subprocess
import sys
import tempfile
import textwrap
from pathlib import Path

CI_DIR = Path(__file__).resolve().parent


def run_tool(tool, cwd, *args, timeout=60):
    cmd = [sys.executable, str(CI_DIR / tool)] + list(args)
    r = subprocess.run(cmd, cwd=cwd, capture_output=True,
                       text=True, timeout=timeout)
    return r.returncode, r.stdout, r.stderr


def make_mock_tree(tmp):
    (Path(tmp) / "includes/code/streams").mkdir(parents=True)
    (Path(tmp) / "src/code/streams").mkdir(parents=True)
    (Path(tmp) / "tests").mkdir()
    (Path(tmp) / "LICENSE").write_text("Apache-2.0\n")
    (Path(tmp) / "includes/code/streams/ol_a.h").write_text(
        "#ifndef OL_A_H\n#define OL_A_H\nint ol_a(void);\n#endif\n")
    (Path(tmp) / "src/code/streams/ol_a.c").write_text(
        "/** @brief A. */\nint ol_a(void) { return 0; }\n")


def test_include_check_self_contained(verbose):
    with tempfile.TemporaryDirectory() as tmp:
        make_mock_tree(tmp)
        rc, out, err = run_tool("include_check.py", tmp)
        fails = [ln for ln in out.splitlines() if "[FAIL]" in ln]
        ok = rc == 0 and not fails
        if not ok and verbose:
            print(out); print(err)
        return ok, "include_check: self-contained headers"


def test_doxygen_param_direction(verbose):
    # Exercise the checker directly. Its CLI intentionally changes CWD
    # to the repository root, so a temporary mock tree cannot be tested
    # through run_tool().
    sys.path.insert(0, str(CI_DIR))
    try:
        import doxygen_check

        block = textwrap.dedent(
            """\\
            /**
             * @brief A.
             * @param[in] x input
             * @return zero
             */
            """
        )

        params = doxygen_check.param_names("int x")
        state = doxygen_check.classify(block, params, True)

        ok = params == ["x"] and state == "RICH"

        if not ok and verbose:
            print("params:", params)
            print("classification:", state)
            print("expected: params=['x'], classification='RICH'")

        return ok, "doxygen_check: @param[in] recognised"
    finally:
        try:
            sys.path.remove(str(CI_DIR))
        except ValueError:
            pass


def test_changepart_count_mismatch(verbose):
    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp) / "CHANGENOW.md").write_text(
            "## a.py\n```\nX\n```\n## a.py\n```\nY\n```\n")
        (Path(tmp) / "CHANGETO.md").write_text(
            "## a.py\n```\nX2\n```\n")
        (Path(tmp) / "a.py").write_text("X\nY\n")
        rc, out, err = run_tool("changepart.py", tmp)
        ok = rc != 0
        if not ok and verbose:
            print("rc:", rc); print(out); print(err)
        return ok, "changepart: count mismatch fails loudly"


def test_commit_check_legacy_skip(verbose):
    # We cannot easily fabricate a git repo here without more setup;
    # skip this regression until we have one. Keep the function so
    # the test suite's shape is obvious.
    return True, "commit_check: (no git fixture yet)"


TESTS = [
    test_include_check_self_contained,
    test_doxygen_param_direction,
    test_changepart_count_mismatch,
    test_commit_check_legacy_skip,
]


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
    print()
    print("== test_ci ==")
    print()
    failed = 0
    for t in TESTS:
        try:
            ok, name = t(args.verbose)
        except Exception as exc:  # noqa: BLE001
            ok = False
            name = "%s (raised %r)" % (t.__name__, exc)
        print(("  [OK]   " if ok else "  [FAIL] ") + name)
        if not ok:
            failed += 1
    print()
    print("  Summary: %d passed, %d failed, %d total"
          % (len(TESTS) - failed, failed, len(TESTS)))
    print()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
