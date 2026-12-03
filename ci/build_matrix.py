#!/usr/bin/env python3
"""
ci/build_matrix.py — build the library across compilers, C standards,
and optimisation levels.

Detected compilers: gcc, clang, tcc (each via the usual name; cc is
always tried).

Standards: gnu99, gnu11, gnu17, gnu23 (the latter only when the
compiler supports it; failures are recorded as skips).

Optimisation levels: -O0, -O2, -Os.

A single source file is used to keep the matrix small; a full build
across every combination would take too long. Pass --full to compile
all of src/code/streams.
"""

import argparse
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _common import (Reporter, chdir_to_root, has_tool, run,
                     DEFAULT_INCLUDES as INCLUDES)

COMPILERS = ["cc", "gcc", "clang", "tcc"]
# The OLSRT codebase uses GNU extensions (nanosleep,
# sem_timedwait, clock_gettime, pthread_rwlock_t, the `asm`
# keyword in the POSIX green-thread backend). Strict ISO C
# standards do not expose these symbols. The Makefile and
# CMake both use gnu11, so the matrix tests the gnu variants.
STANDARDS = ["gnu99", "gnu11", "gnu17", "gnu23"]
OPT_LEVELS = ["-O0", "-O2", "-Os"]

def supports_std(cc, std):
    """True if the compiler accepts -std=<std> on an empty TU."""
    with tempfile.NamedTemporaryFile(
            suffix=".c", mode="w", delete=False) as f:
        f.write("int main(void){return 0;}\n")
        src = f.name
    try:
        rc, _, _ = run([cc, "-std=" + std, "-fsyntax-only", src],
                       timeout=10)
        return rc == 0
    finally:
        try:
            os.unlink(src)
        except OSError:
            pass

def main(argv=None):
    chdir_to_root()
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--full", action="store_true",
                    help="Compile every source file in the matrix.")
    ap.add_argument("--compiler", action="append")
    ap.add_argument("--standard", action="append")
    args = ap.parse_args(argv)

    compilers = args.compiler or [c for c in COMPILERS if has_tool(c)]
    standards = args.standard or STANDARDS

    if args.full:
        sources = sorted(str(p) for p in
                         Path("src/code/streams").glob("*.c"))
    else:
        # One representative file keeps the matrix quick.
        sources = [str(Path("src/code/streams/ol_channel.c"))]

    r = Reporter("build_matrix", verbose=args.verbose)
    r.info("compilers: %s" % ", ".join(compilers))
    r.info("sources: %d" % len(sources))
    print()

    for cc in compilers:
        for std in standards:
            if not supports_std(cc, std):
                r.skip("%s / %s (unsupported)" % (cc, std))
                continue
            for opt in OPT_LEVELS:
                label = "%s / %s / %s" % (cc, std, opt)
                with tempfile.TemporaryDirectory(
                        prefix="olsrt_bm_") as tmp:
                    failed = False
                    last_out = ""
                    for src in sources:
                        obj = os.path.join(tmp, Path(src).stem + ".o")
                        cmd = [cc, "-std=" + std, opt, "-fPIC",
                               "-Wall", "-Wextra",
                               "-Wno-unused-parameter", "-c"]
                        cmd += ["-I" + i for i in INCLUDES]
                        cmd += [src, "-o", obj]
                        rc, out, err = run(cmd, timeout=60)
                        if rc != 0:
                            failed = True
                            last_out = out + err
                            break
                    if failed:
                        r.fail(label)
                        if args.verbose:
                            print(last_out)
                    else:
                        r.ok(label)

    return r.exit_code()

if __name__ == "__main__":
    sys.exit(main())
