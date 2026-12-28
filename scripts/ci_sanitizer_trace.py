#!/usr/bin/env python3
"""Expose the first sanitizer trace in a GitHub Actions annotation."""
from pathlib import Path
import sys

MARKERS = ("WARNING: ThreadSanitizer:", "ERROR: AddressSanitizer:",
           "ERROR: LeakSanitizer:", "runtime error:")


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: ci_sanitizer_trace.py <ctest-log>")
    try:
        lines = Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError as exc:
        print(f"Could not read sanitizer log: {exc}", file=sys.stderr)
        return 0  # Preserve the original CTest failure.
    for index, line in enumerate(lines):
        if any(marker in line for marker in MARKERS):
            # Include both sides of a TSan report and allocation frames for LSan.
            trace = "\n".join(lines[index:index + 100])[:20000]
            escaped = trace.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
            print(f"::error title=Sanitizer trace::{escaped}")
            break
    return 0


if __name__ == "__main__":
    sys.exit(main())
