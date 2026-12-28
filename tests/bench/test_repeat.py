#!/usr/bin/env python3
"""Self-tests for the benchmark runner; no 9ns build is required."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

RUNNER = Path(__file__).with_name("repeat.py")


class RunnerTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.binary = Path(self.directory.name) / "benchmark"

    def make_binary(self, body):
        self.binary.write_text("#!" + sys.executable + "\n" + body, encoding="utf-8")
        self.binary.chmod(0o755)

    def run_runner(self, *options):
        return subprocess.run([sys.executable, str(RUNNER), str(self.binary), *options],
                              text=True, capture_output=True, check=False)

    def test_repeated_results_and_resources(self):
        self.make_binary("print('dns parse  123.4 ns/op  8103728 ops/s  (2000 iters)')\n")
        result = self.run_runner("--runs", "3", "--warmups", "1")
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(result.stdout)
        self.assertEqual(len(data["runs"]), 3)
        self.assertEqual(data["median"]["cases"]["dns parse"]["median_ns_per_op"], 123.4)
        self.assertEqual(data["median"]["cases"]["dns parse"]["iterations"], 2000)
        self.assertGreater(data["median"]["peak_rss_kib"], 0)
        self.assertGreaterEqual(data["median"]["user_seconds"], 0)

    def test_nonzero_exit_is_not_a_measurement(self):
        self.make_binary("import sys\nprint('broken', file=sys.stderr)\nsys.exit(7)\n")
        result = self.run_runner("--runs", "1", "--warmups", "0")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("exited 7", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_signalled_child_is_not_a_measurement(self):
        self.make_binary("import os, signal\nos.kill(os.getpid(), signal.SIGTERM)\n")
        result = self.run_runner("--runs", "1", "--warmups", "0")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("benchmark exited -", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_rejects_missing_or_malformed_results(self):
        for body in ("pass\n", "print('not a benchmark')\n",
                     "print('case 1.0 ns/op 1 ops/s (1 iters)')\n"
                     "print('case 2.0 ns/op 1 ops/s (1 iters)')\n"):
            with self.subTest(body=body):
                self.make_binary(body)
                result = self.run_runner("--runs", "1", "--warmups", "0")
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(result.stdout, "")

    def test_rejects_inconsistent_cases(self):
        counter = Path(self.directory.name) / "count"
        self.make_binary(f"from pathlib import Path\np = Path({str(counter)!r})\n"
                         "n = int(p.read_text()) + 1 if p.exists() else 1\n"
                         "p.write_text(str(n))\n"
                         "print(f'case 1.0 ns/op 1 ops/s ({n} iters)')\n")
        result = self.run_runner("--runs", "2", "--warmups", "0")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("iteration counts changed", result.stderr)

    def test_rejects_invalid_run_count(self):
        self.assertNotEqual(self.run_runner("--runs", "0").returncode, 0)


if __name__ == "__main__":
    unittest.main()
