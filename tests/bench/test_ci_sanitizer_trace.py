#!/usr/bin/env python3
"""Verify sanitizer traces become safe Actions annotations."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "ci_sanitizer_trace.py"


class SanitizerTraceTests(unittest.TestCase):
    def test_emits_escaped_trace(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "LastTest.log"
            log.write_text("prefix\nWARNING: ThreadSanitizer: data race\n"
                           "  frame 100%\nPrevious write:\n  other frame\n", encoding="utf-8")
            result = subprocess.run([sys.executable, str(SCRIPT), str(log)], capture_output=True,
                                    text=True, check=True)
        self.assertIn("::error title=Sanitizer trace::WARNING: ThreadSanitizer:", result.stdout)
        self.assertIn("%0A  frame 100%25%0APrevious write:", result.stdout)
        self.assertEqual(result.stderr, "")

    def test_missing_log_does_not_mask_ctest_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            result = subprocess.run([sys.executable, str(SCRIPT), str(Path(directory) / "missing")],
                                    capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0)
        self.assertIn("Could not read sanitizer log", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_log_without_sanitizer_report(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "LastTest.log"
            log.write_text("test failed without sanitizer output\n", encoding="utf-8")
            result = subprocess.run([sys.executable, str(SCRIPT), str(log)], capture_output=True,
                                    text=True, check=True)
        self.assertEqual(result.stdout, "")


if __name__ == "__main__":
    unittest.main()
