#!/usr/bin/env python3
"""
ci/version_check.py — assert that every version string in the tree
agrees with includes/runtime/ol_globals.h.

The canonical version comes from read_version(), which parses
OL_VERSION_MAJOR/MINOR/PATCH/TWEAK. Every other file that repeats the
version must match it.

Sources checked:

  includes/runtime/ol_globals.h             canonical (OL_VERSION_*)
  includes/code/streams/ol_green_threads.h  OL_GT_VERSION_STRING (optional)
  CMakeLists.txt                            project(... VERSION x.y.z)
  Makefile                                  (if it carries a version)
  README.md                                 **Version:** x.y.z
  docs/CHANGELOG.md                         topmost numeric "## [x.y.z]"
  docs/releases/v<x.y.z>.md                 file must exist

Files that do not exist, or that carry no version string, are
reported as skips — never failures. A file that carries a version
string that disagrees with the canonical one is a failure.

Exit code 0 iff every present version string matches.
"""

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _common import Reporter, chdir_to_root, read_version

# ---------------------------------------------------------------------
# Low-level: find a version string in a file.
# ---------------------------------------------------------------------

OK          = "ok"
NO_FILE     = "no-file"
NO_MATCH    = "no-match"

def find_in_file(path, pattern):
    """Search `path` with the compiled regex `pattern`.

    Returns one of:
        (OK,       value)  pattern matched, value is group(1)
        (NO_FILE,  None)   the file does not exist
        (NO_MATCH, None)   the file exists but the pattern missed
    """
    p = Path(path)
    if not p.exists():
        return (NO_FILE, None)
    text = p.read_text(encoding="utf-8")
    m = pattern.search(text)
    if not m:
        return (NO_MATCH, None)
    return (OK, m.group(1))


def check_pattern(reporter, path, pattern, canonical):
    """Compare one file's version against canonical. Records ok / skip
    / fail on the reporter."""
    status, value = find_in_file(path, pattern)
    if status == NO_FILE:
        reporter.skip(path, "file missing")
        return
    if status == NO_MATCH:
        reporter.skip(path, "no version string")
        return
    if value == canonical:
        reporter.ok(path, value)
    else:
        reporter.fail(path, "%s != %s" % (value, canonical))


def check_file_exists(reporter, path, label):
    """For things like docs/releases/v1.3.5.md where existence is the
    check."""
    if Path(path).exists():
        reporter.ok(label, path)
    else:
        reporter.fail(label, "missing: %s" % path)


# ---------------------------------------------------------------------
# Patterns for each source file.
# ---------------------------------------------------------------------

# --- ol_green_threads.h -------------------------------------------------
# The green-thread module may carry its own OL_GT_VERSION_* macros.
# Historically it did; if a future refactor removes them, the check
# turns into a skip, not a failure.
GT_VERSION_RE = re.compile(
    r'#define\s+OL_GT_VERSION_STRING\s+"([^"]+)"')

# --- CMakeLists.txt -----------------------------------------------------
# project(olsrt VERSION 1.3.5 LANGUAGES C)
# project(olsrt VERSION 1.3.5.0 ...)   # 4-component form
CMAKE_VERSION_RE = re.compile(
    r"project\s*\([^)]*?VERSION\s+"
    r"([0-9]+\.[0-9]+\.[0-9]+(?:\.[0-9]+)?)",
    re.DOTALL)

# --- Makefile -----------------------------------------------------------
# A version macro inside the Makefile, if present. Matches both
#   VERSION := 1.3.5
#   VERSION = 1.3.5
MAKE_VERSION_RE = re.compile(
    r"^VERSION\s*[:+]?=\s*([0-9]+\.[0-9]+\.[0-9]+(?:\.[0-9]+)?)\s*$",
    re.MULTILINE)

# --- README.md ----------------------------------------------------------
# The status line near the top:  **Version:** 1.3.5 · **License:** ...
README_VERSION_RE = re.compile(
    r"\*\*Version:\*\*\s*([0-9]+\.[0-9]+\.[0-9]+(?:\.[0-9]+)?)")

# --- docs/CHANGELOG.md --------------------------------------------------
# Topmost numeric version header. The non-numeric "[Unreleased]" header
# is skipped automatically because the regex requires digits.
CHANGELOG_VERSION_RE = re.compile(
    r"^##\s+\[([0-9]+\.[0-9]+\.[0-9]+(?:\.[0-9]+)?)\]",
    re.MULTILINE)


# ---------------------------------------------------------------------
# main
# ---------------------------------------------------------------------

def main(argv=None):
    chdir_to_root()
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--list", action="store_true",
                    help="List the files this tool inspects and exit.")
    args = ap.parse_args(argv)

    if args.list:
        for p in (
            "includes/runtime/ol_globals.h",
            "includes/code/streams/ol_green_threads.h",
            "CMakeLists.txt",
            "Makefile",
            "README.md",
            "docs/CHANGELOG.md",
        ):
            print(p)
        print("docs/releases/v<x.y.z>.md")
        return 0

    r = Reporter("version_check", verbose=args.verbose)

    canonical = read_version()
    if canonical is None:
        r.fail(
            "includes/runtime/ol_globals.h",
            "could not parse OL_VERSION_MAJOR/MINOR/PATCH "
            "(file missing or macros malformed)")
        return r.exit_code()
    r.ok("includes/runtime/ol_globals.h", canonical)
    print()

    # Files that repeat the version string.
    check_pattern(r,
                  "includes/code/streams/ol_green_threads.h",
                  GT_VERSION_RE, canonical)
    check_pattern(r, "CMakeLists.txt",  CMAKE_VERSION_RE,   canonical)
    check_pattern(r, "Makefile",        MAKE_VERSION_RE,    canonical)
    check_pattern(r, "README.md",       README_VERSION_RE,  canonical)
    check_pattern(r, "docs/CHANGELOG.md", CHANGELOG_VERSION_RE, canonical)

    # The per-release notes file must exist for the canonical version.
    check_file_exists(
        r, "docs/releases/v%s.md" % canonical, "release notes")

    return r.exit_code()


if __name__ == "__main__":
    sys.exit(main())
