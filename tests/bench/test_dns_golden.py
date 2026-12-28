#!/usr/bin/env python3
"""Golden DNS replay tests against the local controlled upstream fixture."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

DIRECTORY = Path(__file__).parent
spec = importlib.util.spec_from_file_location("upstream_fixture", DIRECTORY / "upstream_fixture.py")
upstream = importlib.util.module_from_spec(spec)
spec.loader.exec_module(upstream)


class GoldenTests(unittest.TestCase):
    def setUp(self):
        self.fixture = upstream.Fixture()
        self.fixture.start()
        self.addCleanup(self.fixture.close)
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.file = Path(self.directory.name) / "golden.json"

    def invoke(self, mode, *extra):
        return subprocess.run([sys.executable, str(DIRECTORY / "dns_golden.py"), mode,
                               str(self.file), "127.0.0.1", "--port", str(self.fixture.port),
                               *extra], capture_output=True, text=True, timeout=10, check=False)

    def test_capture_and_verify_udp_tcp_and_names(self):
        result = self.invoke("capture", "--name", "example.test", "--name", "MiXeD.test")
        self.assertEqual(result.returncode, 0, result.stderr)
        entries = json.loads(self.file.read_text())["entries"]
        self.assertEqual(len(entries), 4)
        self.assertEqual([e["transport"] for e in entries], ["udp", "udp", "tcp", "tcp"])
        self.assertEqual(self.fixture.snapshot()["udp"]["received"], 2)
        self.assertEqual(self.fixture.snapshot()["tcp"]["received"], 2)
        result = self.invoke("verify")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("verified 4", result.stdout)
        self.assertEqual(self.fixture.snapshot()["udp"]["received"], 4)
        self.assertEqual(self.fixture.snapshot()["tcp"]["received"], 4)
        result = self.invoke("capture")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(len(json.loads(self.file.read_text())["entries"]), 4)

    def test_different_answer_fails_exact_replay(self):
        self.assertEqual(self.invoke("capture", "--transport", "udp").returncode, 0)
        self.fixture.address = upstream.ipaddress.IPv4Address("192.0.2.11")
        result = self.invoke("verify")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("entry 1 (udp) differs", result.stderr)

    def test_invalid_golden_file_rejected(self):
        self.file.write_text('{"format_version":1,"entries":[]}')
        result = self.invoke("verify")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("invalid or empty", result.stderr)

    def test_malformed_response_rejected_before_network(self):
        self.assertEqual(self.invoke("capture", "--transport", "tcp").returncode, 0)
        data = json.loads(self.file.read_text())
        data["entries"][0]["response_hex"] = "00"
        self.file.write_text(json.dumps(data))
        result = self.invoke("verify")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("invalid packet length", result.stderr)
        self.assertEqual(self.fixture.snapshot()["tcp"]["received"], 1)


if __name__ == "__main__":
    unittest.main()
