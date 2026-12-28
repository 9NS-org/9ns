#!/usr/bin/env python3
"""Tests for the deterministic loopback upstream fixture."""
import importlib.util
import json
import os
from pathlib import Path
import select
import socket
import subprocess
import sys
import tempfile
import unittest

DIRECTORY = Path(__file__).parent
spec = importlib.util.spec_from_file_location("upstream_fixture", DIRECTORY / "upstream_fixture.py")
upstream = importlib.util.module_from_spec(spec)
spec.loader.exec_module(upstream)


class UpstreamFixtureTests(unittest.TestCase):
    def setUp(self):
        self.fixture = None
        self.addCleanup(self.cleanup_fixture)

    def cleanup_fixture(self):
        if self.fixture:
            self.fixture.close()

    def start_fixture(self, **kwargs):
        self.fixture = upstream.Fixture(**kwargs)
        self.fixture.start()

    def run_probe(self, transport="udp", *extra):
        return subprocess.run([sys.executable, str(DIRECTORY / "dns_load.py"), "127.0.0.1",
                               "--port", str(self.fixture.port), "--count", "3", "--warmup", "0",
                               "--transport", transport, "--timeout", "0.15", *extra],
                              capture_output=True, text=True, check=False, timeout=5)

    def test_cli_announces_port_and_stops_on_sigterm(self):
        proc = subprocess.Popen([sys.executable, str(DIRECTORY / "upstream_fixture.py")],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            ready, _, _ = select.select([proc.stdout], [], [], 5)
            self.assertTrue(ready, "fixture did not announce its port")
            address = json.loads(proc.stdout.readline())
            self.assertEqual(address["address"], "127.0.0.1")
            self.assertGreater(address["port"], 0)
            proc.terminate()
            proc.wait(timeout=5)
            self.assertEqual(proc.returncode, 0, proc.stderr.read())
            summary = json.loads(proc.stdout.readline())
            self.assertEqual(summary["event"], "stopped")
            self.assertEqual(summary["counters"]["udp"]["received"], 0)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait(timeout=5)
            proc.stdout.close()
            proc.stderr.close()

    def test_udp_and_tcp_answers(self):
        self.start_fixture()
        for transport in ("udp", "tcp"):
            with self.subTest(transport=transport):
                result = self.run_probe(transport, "--expect-ipv4", "192.0.2.10")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(json.loads(result.stdout)["queries"], 3)
        counters = self.fixture.snapshot()
        for transport in ("udp", "tcp"):
            self.assertEqual(counters[transport]["received"], 3)
            self.assertEqual(counters[transport]["replies_prepared"], 3)
            self.assertEqual(counters[transport]["in_flight"], 0)

    def test_integration_measurement_helper(self):
        self.start_fixture()
        smoke_path = DIRECTORY.parent / "integration" / "integration_smoke.py"
        smoke_spec = importlib.util.spec_from_file_location("integration_smoke", smoke_path)
        smoke = importlib.util.module_from_spec(smoke_spec)
        smoke_spec.loader.exec_module(smoke)
        for transport in ("udp", "tcp"):
            with self.subTest(transport=transport):
                smoke.assert_measurement_tools(os.getpid(), self.fixture.port, transport)

    def test_opt_in_diagnostics_against_fake_server(self):
        self.start_fixture()
        path = DIRECTORY.parent / "integration" / "integration_smoke.py"
        spec = importlib.util.spec_from_file_location("integration_smoke", path)
        smoke = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(smoke)
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            smoke.collect_diagnostics(os.getpid(), self.fixture.port, output)
            self.assertEqual(len(json.loads((output / "dns-packets.json").read_text())["entries"]), 4)
            for transport in ("udp", "tcp"):
                data = json.loads((output / f"{transport}-uncached.json").read_text())
                self.assertEqual(len(data["runs"]), 3)
                self.assertGreater(data["median_of_runs"]["queries_per_second"], 0)

    def test_error_response(self):
        self.start_fixture(rcode=2)
        result = self.run_probe("udp", "--rcode", "2")
        self.assertEqual(result.returncode, 0, result.stderr)
        result = self.run_probe("udp")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("unexpected response code 2", result.stderr)

    def test_dropped_udp_times_out(self):
        self.start_fixture(drop=True)
        result = self.run_probe()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("timed out", result.stderr)
        self.assertEqual(result.stdout, "")
        counters = self.fixture.snapshot()["udp"]
        self.assertEqual(counters["received"], 1)
        self.assertEqual(counters["dropped"], 1)
        self.assertEqual(counters["in_flight"], 0)

    def test_edns_query_and_malformed_packet(self):
        self.start_fixture()
        q = b"\x12\x34\x01\x00\x00\x01\x00\x00\x00\x00\x00\x01"
        q += b"\x05smoke\x04test\x00\x00\x01\x00\x01"
        q += b"\x00\x00\x29\x04\xd0\x00\x00\x00\x00\x00\x00"
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.settimeout(1)
            sock.sendto(q, ("127.0.0.1", self.fixture.port))
            answer, _ = sock.recvfrom(1024)
        self.assertEqual(answer[:2], q[:2])
        self.assertTrue(answer.endswith(b"\xc0\x00\x02\x0a"))
        self.assertIsNone(upstream.make_response(q[:-1], self.fixture.address, 0))

    def test_delay_causes_timeout(self):
        self.start_fixture(delay=0.3)
        result = self.run_probe()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("timed out", result.stderr)


if __name__ == "__main__":
    unittest.main()
