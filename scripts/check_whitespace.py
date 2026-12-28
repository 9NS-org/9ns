#!/usr/bin/env python3
"""Reject trailing horizontal whitespace in source and documentation files."""
from pathlib import Path
import sys

SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".cmake", ".md", ".py", ".txt", ".yml", ".yaml"}
SPECIAL_NAMES = {"CMakeLists.txt"}
IGNORED_DIRS = {".git", "build", "dist", "out", "target", "node_modules", "__pycache__"}


def main():
    failures = []
    for path in Path(".").rglob("*"):
        if not path.is_file() or any(part in IGNORED_DIRS for part in path.parts):
            continue
        if path.name not in SPECIAL_NAMES and path.suffix not in SUFFIXES:
            continue
        try:
            data = path.read_bytes()
        except OSError as exc:
            failures.append(f"{path}: {exc}")
            continue
        if b"\0" in data:
            continue
        for line_number, line in enumerate(data.splitlines(), 1):
            if line.endswith((b" ", b"\t")):
                failures.append(f"{path}:{line_number}: trailing whitespace")
    if failures:
        print("\n".join(failures), file=sys.stderr)
        return 1
    print("No trailing whitespace in source/documentation files")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
