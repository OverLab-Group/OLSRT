#!/usr/bin/env python3

"""
OLSRT Core Contract Documentation Checker.

Checks whether the architecture contract inventory exists
and contains its required sections.

This checker validates documentation structure only.
It does not verify implementation-level concurrency behavior.
"""

from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parent.parent
CONTRACT_FILE = ROOT / "docs" / "CORE_CONTRACTS.md"

REQUIRED_SECTIONS = [
    "## 1. Scheduler and Executor",
    "## 2. Threading Model",
    "## 3. Memory Model and Ownership",
    "## 4. Cancellation",
    "## 5. Synchronization",
    "## 6. Event Loop and Poller",
    "## 7. Shutdown and Resource Cleanup",
    "## 8. Contract Verification Rules",
    "## 9. Contract Status Summary",
    "## 10. Future Phase Mapping",
]

REQUIRED_STATUS = "UNVERIFIED"


def fail(message: str) -> None:
    print(f"[FAIL] {message}", file=sys.stderr)
    raise SystemExit(1)


def main() -> int:
    if not CONTRACT_FILE.is_file():
        fail(f"Missing contract file: {CONTRACT_FILE}")

    content = CONTRACT_FILE.read_text(encoding="utf-8")

    missing = [
        section
        for section in REQUIRED_SECTIONS
        if section not in content
    ]

    if missing:
        for section in missing:
            print(f"[FAIL] Missing section: {section}")

        return 1

    if REQUIRED_STATUS not in content:
        fail("Missing UNVERIFIED contract status marker")

    print("[OK] Core contract document exists")
    print("[OK] All required contract sections are present")
    print("[OK] Documentation status markers are present")

    print(
        "[INFO] This checker does not establish "
        "implementation correctness."
    )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
