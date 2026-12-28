#!/usr/bin/env python3
"""Tests for process measurement using the current process as target."""
import json
import os
from pathlib import Path
import subprocess
import sys
import unittest

SCRIPT = Path(__file__).with_name("measure_process.py")


class ProcessMeasurementTests(unittest.TestCase):
    def invoke(self, *workload, pid=None):
        return subprocess.run([sys.executable, str(SCRIPT), "--pid", str(pid or os.getpid()),
                               "--interval", "0.01", "--", *workload],
                              text=True, capture_output=True, timeout=10, check=False)

    def test_measure_successful_workload(self):
        result = self.invoke(sys.executable, "-c", "import time; time.sleep(0.05); print('ok')")
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(result.stdout)
        self.assertEqual(data["workload_stdout"], "ok\n")
        self.assertGreaterEqual(data["sample_count"], 2)
        self.assertGreater(data["rss_kib"]["max_sampled"], 0)
        self.assertGreaterEqual(data["user_cpu_seconds"], 0)
        self.assertGreaterEqual(data["system_cpu_seconds"], 0)
        self.assertGreaterEqual(data["voluntary_context_switches"], 0)

    def test_failed_workload_is_not_reported_as_success(self):
        result = self.invoke(sys.executable, "-c", "import sys; print('oops', file=sys.stderr); sys.exit(3)")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("workload exited 3", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_missing_target_does_not_start_workload(self):
        result = self.invoke(sys.executable, "-c", "print('unexpected')", pid=999999999)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("cannot read process", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_missing_command_fails(self):
        result = self.invoke()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("specify a workload", result.stderr)


if __name__ == "__main__":
    unittest.main()
