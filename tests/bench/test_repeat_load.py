#!/usr/bin/env python3
"""Loopback tests for repeated end-to-end probe orchestration."""
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import unittest

DIRECTORY = Path(__file__).parent
spec = importlib.util.spec_from_file_location("upstream_fixture", DIRECTORY / "upstream_fixture.py")
upstream = importlib.util.module_from_spec(spec)
spec.loader.exec_module(upstream)
load_spec = importlib.util.spec_from_file_location("repeat_load", DIRECTORY / "repeat_load.py")
repeat_load = importlib.util.module_from_spec(load_spec)
load_spec.loader.exec_module(repeat_load)


class SummaryTests(unittest.TestCase):
    def test_per_query_medians_use_each_runs_issued_count(self):
        def run(count, warmup, user, system, rss):
            return {"load": {"queries": count, "warmup_queries": warmup,
                             "queries_per_second": count, "latency_ms": {
                                 "median": 1, "p95": 2, "p99": 3, "max": 4}},
                    "measurement": {"user_cpu_seconds": user, "system_cpu_seconds": system,
                                    "voluntary_context_switches": 6,
                                    "involuntary_context_switches": 3,
                                    "rss_kib": {"initial": rss, "final": rss + 4,
                                                "max_sampled": rss + 8,
                                                "median_sampled": rss + 2}}}
        summary = repeat_load.summarize([run(2, 1, 0.003, 0.006, 100),
                                         run(5, 1, 0.012, 0.006, 200)])
        self.assertEqual(summary["cpu_us_per_issued_query"],
                         {"user": 1500, "system": 1500, "total": 3000})
        self.assertEqual(summary["context_switches_per_issued_query"],
                         {"voluntary_context_switches": 1.5,
                          "involuntary_context_switches": 0.75})
        self.assertEqual(summary["rss_kib"]["initial"], 150)
        self.assertEqual(summary["rss_kib"]["final"], 154)
        self.assertEqual(summary["max_sampled_rss_kib"], 158)


class RepeatLoadTests(unittest.TestCase):
    def setUp(self):
        self.fixture = upstream.Fixture()
        self.fixture.start()
        self.addCleanup(self.fixture.close)

    def invoke(self, *extra):
        return subprocess.run([sys.executable, str(DIRECTORY / "repeat_load.py"), "127.0.0.1",
                               "--pid", str(os.getpid()), "--port", str(self.fixture.port),
                               "--count", "3", "--warmup", "1", "--warmup-runs", "1",
                               "--runs", "2", "--interval", "0.01", *extra],
                              capture_output=True, text=True, timeout=15, check=False)

    def test_repeats_and_reports_medians(self):
        result = self.invoke("--unique", "--expect-ipv4", "192.0.2.10")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(len(report["warmup_runs"]), 1)
        self.assertEqual(len(report["runs"]), 2)
        self.assertEqual(self.fixture.snapshot()["udp"]["received"], 12)
        domains = [run["load"]["domain"] for run in report["warmup_runs"] + report["runs"]]
        self.assertEqual(len(set(domains)), 3)
        self.assertGreater(report["median_of_runs"]["queries_per_second"], 0)
        self.assertGreater(report["median_of_runs"]["max_sampled_rss_kib"], 0)
        self.assertEqual(report["median_of_runs"]["rss_kib"]["max_sampled"],
                         report["median_of_runs"]["max_sampled_rss_kib"])
        for key in ("user", "system", "total"):
            self.assertGreaterEqual(report["median_of_runs"]["cpu_us_per_issued_query"][key], 0)
        self.assertGreaterEqual(report["median_of_runs"]["rss_kib"]["final"], 0)

    def test_tcp_repeated_load(self):
        result = self.invoke("--transport", "tcp", "--expect-ipv4", "192.0.2.10")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.fixture.snapshot()["tcp"]["received"], 12)
        self.assertEqual(json.loads(result.stdout)["runs"][0]["load"]["transport"], "tcp")

    def test_source_prefixes_propagate_to_each_run(self):
        result = self.invoke("--source-prefixes", "3")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        for run in report["warmup_runs"] + report["runs"]:
            self.assertEqual(run["load"]["source_prefixes"], 3)

    def test_failure_produces_no_report(self):
        result = self.invoke("--expect-ipv4", "192.0.2.11")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(result.stdout, "")
        self.assertIn("not present", result.stderr)

    def test_invalid_options_fail(self):
        result = self.invoke("--concurrency", "4")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("concurrency", result.stderr)


if __name__ == "__main__":
    unittest.main()
