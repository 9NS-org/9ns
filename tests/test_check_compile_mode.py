#!/usr/bin/env python3
"""Regression tests for compile_commands.json path handling."""

import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


CHECKER = Path(__file__).with_name("check_compile_mode.py").resolve()
ROOT = CHECKER.parents[1]


def windows_style(path):
    text = path.as_posix()
    match = re.match(r"^/([A-Za-z])/(.*)$", text)
    if match:
        return match.group(1).upper() + ":/" + match.group(2)
    return text


ROOT_WINDOWS = windows_style(ROOT)


class CompileModeCheckerTest(unittest.TestCase):
    def test_windows_paths_in_compilation_database(self):
        sources = (
            "src/main.cpp",
            "tests/core/test_config.cpp",
            "src/core/net/ProxyProtocol.cpp",
            "src/core/wire/DnsMessage.cpp",
            "src/core/config/Config.cpp",
            "src/core/config/Stamp.cpp",
        )
        entries = [
            {
                "directory": ROOT_WINDOWS + "/build",
                "command": f"c++ -std=c++26 -c {ROOT_WINDOWS}/{source}",
                "file": f"{ROOT_WINDOWS}/{source}",
            }
            for source in sources
        ]
        with tempfile.TemporaryDirectory() as directory:
            database = Path(directory) / "compile_commands.json"
            database.write_text(json.dumps(entries), encoding="utf-8")
            result = subprocess.run(
                [sys.executable, str(CHECKER), str(database)],
                capture_output=True,
                text=True,
            )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
