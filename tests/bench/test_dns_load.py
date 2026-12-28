#!/usr/bin/env python3
"""Loopback-only tests for the DNS load probe."""
import importlib.util
import json
import os
from pathlib import Path
import socketserver
import struct
import subprocess
import sys
import threading
import unittest

SCRIPT = Path(__file__).with_name("dns_load.py")


def response(query, bad_id=False, mode="empty"):
    ident = int.from_bytes(query[:2], "big") ^ int(bad_id)
    flags = 0x8380 if mode == "truncated" else 0x8180
    answer = b""
    if mode in ("answer", "short_answer"):
        answer = b"\xc0\x0c" + struct.pack("!HHIH", 1, 1, 60, 4) + b"\xc0\x00\x02\x0a"
        if mode == "short_answer":
            answer = answer[:-1]
    return struct.pack("!HHHHHH", ident, flags, 1, int(bool(answer)), 0, 0) + query[12:] + answer


class UdpHandler(socketserver.BaseRequestHandler):
    def handle(self):
        packet, sock = self.request
        if hasattr(self.server, "clients_lock"):
            with self.server.clients_lock:
                self.server.clients.add(self.client_address[0])
        sock.sendto(response(packet, self.server.bad_id, self.server.mode), self.client_address)


class TcpHandler(socketserver.StreamRequestHandler):
    def handle(self):
        if hasattr(self.server, "clients_lock"):
            with self.server.clients_lock:
                self.server.clients.add(self.client_address[0])
        size = struct.unpack("!H", self.rfile.read(2))[0]
        packet = self.rfile.read(size)
        answer = response(packet, mode=self.server.mode)
        self.wfile.write(struct.pack("!H", len(answer)) + answer)


class UdpServer(socketserver.ThreadingUDPServer):
    daemon_threads = True
    bad_id = False


class TcpServer(socketserver.ThreadingTCPServer):
    daemon_threads = True


class DnsLoadTests(unittest.TestCase):
    def run_with_server(self, server_type, handler, *args, bad_id=False, mode="empty",
                        capture_clients=False):
        with server_type(("127.0.0.1", 0), handler) as server:
            server.bad_id = bad_id
            server.mode = mode
            server.clients = set()
            server.clients_lock = threading.Lock()
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                result = subprocess.run([sys.executable, str(SCRIPT), "127.0.0.1", "--port",
                                         str(server.server_address[1]), "--count", "20",
                                         "--concurrency", "3", "--warmup", "2", *args],
                                        capture_output=True, text=True, timeout=10, check=False)
                if capture_clients:
                    with server.clients_lock:
                        return result, server.clients.copy()
                return result
            finally:
                server.shutdown()
                thread.join()

    def test_udp_and_tcp(self):
        for server_type, handler, transport in ((UdpServer, UdpHandler, "udp"),
                                                (TcpServer, TcpHandler, "tcp")):
            with self.subTest(transport=transport):
                result = self.run_with_server(server_type, handler, "--transport", transport,
                                              "--unique")
                self.assertEqual(result.returncode, 0, result.stderr)
                data = json.loads(result.stdout)
                self.assertEqual(data["queries"], 20)
                self.assertEqual(data["transport"], transport)
                self.assertTrue(data["unique_names"])
                self.assertGreater(data["queries_per_second"], 0)
                self.assertLessEqual(data["latency_ms"]["p95"], data["latency_ms"]["p99"])

    def test_distinct_loopback_source_prefixes_udp_and_tcp(self):
        for server_type, handler, transport in ((UdpServer, UdpHandler, "udp"),
                                                (TcpServer, TcpHandler, "tcp")):
            with self.subTest(transport=transport):
                result, clients = self.run_with_server(server_type, handler, "--transport",
                                                       transport, "--source-prefixes", "3",
                                                       capture_clients=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(json.loads(result.stdout)["source_prefixes"], 3)
                self.assertEqual(clients, {"127.1.0.1", "127.1.1.1", "127.1.2.1"})

    def test_source_prefixes_reject_non_loopback_and_excessive_pool(self):
        for address, count in (("192.0.2.1", "2"), ("::1", "2"),
                               ("127.0.0.1", "65281")):
            with self.subTest(address=address, count=count):
                result = subprocess.run([sys.executable, str(SCRIPT), address,
                                         "--source-prefixes", count],
                                        capture_output=True, text=True, check=False)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("source-prefixes requires", result.stderr)
                self.assertEqual(result.stdout, "")

    def test_bad_response_fails_without_results(self):
        result = self.run_with_server(UdpServer, UdpHandler, bad_id=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("response ID", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_invalid_name_does_not_produce_results(self):
        result = self.run_with_server(UdpServer, UdpHandler, "--domain", "bad..example")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("nonempty labels", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_expected_ipv4_and_malformed_records(self):
        result = self.run_with_server(UdpServer, UdpHandler, "--expect-ipv4", "192.0.2.10",
                                      mode="answer")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["expected_ipv4"], "192.0.2.10")
        for mode, error in (("empty", "not present"), ("short_answer", "record data"),
                            ("truncated", "truncated DNS response")):
            with self.subTest(mode=mode):
                result = self.run_with_server(UdpServer, UdpHandler, "--expect-ipv4", "192.0.2.10",
                                              mode=mode)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(error, result.stderr)
                self.assertEqual(result.stdout, "")

    def test_integration_measurement_helper_against_fakes(self):
        smoke_path = SCRIPT.parent.parent / "integration" / "integration_smoke.py"
        spec = importlib.util.spec_from_file_location("integration_smoke", smoke_path)
        smoke = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(smoke)
        for server_type, handler, transport in ((UdpServer, UdpHandler, "udp"),
                                                (TcpServer, TcpHandler, "tcp")):
            with self.subTest(transport=transport), server_type(("127.0.0.1", 0), handler) as server:
                server.bad_id = False
                server.mode = "answer"
                thread = threading.Thread(target=server.serve_forever, daemon=True)
                thread.start()
                try:
                    smoke.assert_measurement_tools(os.getpid(), server.server_address[1], transport)
                finally:
                    server.shutdown()
                    thread.join()

    def test_unexpected_rcode_fails(self):
        result = self.run_with_server(UdpServer, UdpHandler, "--rcode", "3")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("unexpected response code", result.stderr)


if __name__ == "__main__":
    unittest.main()
