#!/usr/bin/env python3
"""
ci/commit_check.py - verify that the last N commits follow
Conventional Commits.

The subject must match:

  <type>(<scope>)?: <description>

Merge commits and commits whose subject begins with "wip:" are exempt,
because wip commits are allowed during a maintenance session and are
squashed before release.

Exit code 0 iff every non-exempt commit in the range matches.
"""

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _common import Reporter, chdir_to_root, run

# Conventional Commits types.
# https://www.conventionalcommits.org/en/v1.0.0/#summary
TYPES = {
    "feat", "fix", "docs", "style", "refactor", "perf", "test",
    "build", "ci", "chore", "revert",
}

# Legacy type names used before standardisation. Reported as skips
# by default, failures under --strict. New work should use a
# standard type plus a scope: "feat(actor): ..." not "actor: ...".
LEGACY_TYPES = {"actor", "network", "leaks", "wave1", "tools"}

SUBJECT_RE = re.compile(
    r"^(?P<type>[a-z]+)"
    r"(?:\((?P<scope>[^)]+)\))?"
    r"(?P<bang>!)?"
    r":\s+(?P<desc>.+)$"
)

def main(argv=None):
    chdir_to_root()
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("-n", "--n", type=int, default=10,
                    help="How many recent commits to inspect.")
    ap.add_argument("--strict", action="store_true",
                    help="Fail on legacy commit types too.")
    args = ap.parse_args(argv)

    r = Reporter("commit_check", verbose=args.verbose)

    # Tarball builds, vendored copies and plain directories are not
    # git repositories. Skip cleanly rather than fail the pipeline.
    rc, out, err = run(
        ["git", "rev-parse", "--is-inside-work-tree"], timeout=10)
    if rc != 0 or out.strip() != "true":
        r.skip("git repo", "not a git repository")
        return r.exit_code()

    rc, out, err = run(
        ["git", "log", "--format=%H%x09%s", "-n", str(args.n)])
    if rc != 0:
        r.fail("git log", err.strip())
        return r.exit_code()

    lines = [ln for ln in out.splitlines() if ln.strip()]
    if not lines:
        r.fail("git log", "empty output")
        return r.exit_code()

    for ln in lines:
        parts = ln.split("\t", 1)
        if len(parts) != 2:
            continue
        sha, subject = parts
        short = sha[:7]

        # Exemptions.
        if subject.startswith("Merge "):
            r.skip("%s (merge)" % short)
            continue
        if subject.startswith("wip:"):
            r.skip("%s (wip)" % short)
            continue
        if subject.startswith("Revert "):
            r.ok("%s (revert)" % short)
            continue

        m = SUBJECT_RE.match(subject)
        if not m:
            r.fail(short, "not Conventional: %r" % subject[:60])
            continue
        t = m.group("type")
        if t in LEGACY_TYPES:
            if args.strict:
                r.fail(short,
                       "legacy type %r; use feat(%s): ..."
                       % (t, t))
            else:
                r.skip("%s (legacy type %r)" % (short, t))
            continue
        if t not in TYPES:
            r.fail(short, "unknown type %r" % t)
            continue
        r.ok("%s %s" % (short, t))

    return r.exit_code()

if __name__ == "__main__":
    sys.exit(main())
