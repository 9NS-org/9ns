#!/usr/bin/env python3
"""Run a CMake build and surface useful compiler diagnostics in Actions."""
import re
import subprocess
import sys
import tempfile


def main():
    if len(sys.argv) < 2:
        raise SystemExit("usage: ci_build.py <build-preset> [cmake build options...]")
    command = ["cmake", "--build", "--preset", sys.argv[1], *sys.argv[2:]]
    with tempfile.TemporaryFile(mode="w+t", encoding="utf-8") as output:
        result = subprocess.run(command, stdout=output, stderr=subprocess.STDOUT)
        output.seek(0)
        lines = output.readlines()
    if result.returncode == 0:
        sys.stdout.writelines(lines[-80:])
        return 0

    sys.stdout.writelines(lines[-160:])
    diagnostics = [line.strip() for line in lines if re.search(
        r"(^|\s)(fatal error:|error:|undefined reference|Error [0-9]+|"
        r"Killed signal|internal compiler error:)", line, re.IGNORECASE)]
    for diagnostic in diagnostics[-20:]:
        safe = diagnostic.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
        print(f"::error title=Build diagnostic::{safe[:900]}")
    return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
