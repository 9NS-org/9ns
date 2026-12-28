#!/usr/bin/env python3
"""Loopback-only deterministic DNS upstream for local performance experiments."""
import argparse
import ipaddress
import json
import math
import signal
import socketserver
import struct
import sys
import threading
import time


def make_response(packet, address, rcode):
    if len(packet) < 12:
        return None
    ident, flags, questions, answers, authorities, additionals = struct.unpack("!HHHHHH", packet[:12])
    if flags & 0x8000 or flags & 0x7800 or questions != 1 or answers or authorities or additionals > 1:
        return None
    end = 12
    while True:
        if end >= len(packet):
            return None
        length = packet[end]
        end += 1
        if length == 0:
            break
        if length > 63 or end + length > len(packet):
            return None
        end += length
    if packet[end:end + 4] != b"\0\x01\0\x01":
        return None
    question = packet[12:end + 4]
    end += 4
    if additionals:
        # Accept one root-owned EDNS OPT record, but do not echo EDNS options.
        if end + 11 > len(packet) or packet[end:end + 3] != b"\0\0\x29":
            return None
        option_length = int.from_bytes(packet[end + 9:end + 11], "big")
        end += 11 + option_length
    if end != len(packet):
        return None
    answer = b"" if rcode else b"\xc0\x0c" + struct.pack("!HHIH", 1, 1, 60, 4) + address.packed
    return struct.pack("!HHHHHH", ident, 0x8080 | (flags & 0x0100) | rcode,
                       1, int(bool(answer)), 0, 0) + question + answer


class UdpHandler(socketserver.BaseRequestHandler):
    def handle(self):
        packet, sock = self.request
        answer = self.server.fixture.respond(packet, "udp")
        if answer is not None:
            try:
                sock.sendto(answer, self.client_address)
            except OSError:
                # The server may be shut down while a delayed reply is pending.
                pass


class TcpHandler(socketserver.StreamRequestHandler):
    def handle(self):
        self.request.settimeout(5)
        try:
            size = self.rfile.read(2)
            if len(size) != 2:
                return
            length = struct.unpack("!H", size)[0]
            packet = self.rfile.read(length)
            if len(packet) != length:
                return
            answer = self.server.fixture.respond(packet, "tcp")
            if answer is not None:
                self.wfile.write(struct.pack("!H", len(answer)) + answer)
        except (OSError, ValueError):
            return


class UdpServer(socketserver.ThreadingUDPServer):
    daemon_threads = True
    allow_reuse_address = False


class TcpServer(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = False


class Fixture:
    def __init__(self, port=0, delay=0, rcode=0, drop=False, address="192.0.2.10"):
        self.delay = delay
        self.rcode = rcode
        self.drop = drop
        self.address = ipaddress.IPv4Address(address)
        self.lock = threading.Lock()
        self.counters = {transport: {"received": 0, "replies_prepared": 0, "dropped": 0,
                                     "invalid": 0, "errors": 0, "in_flight": 0}
                         for transport in ("udp", "tcp")}
        self.tcp = TcpServer(("127.0.0.1", port), TcpHandler)
        try:
            self.udp = UdpServer(("127.0.0.1", self.tcp.server_address[1]), UdpHandler)
        except Exception:
            self.tcp.server_close()
            raise
        self.port = self.tcp.server_address[1]
        self.tcp.fixture = self.udp.fixture = self
        self.threads = []

    def respond(self, packet, transport):
        with self.lock:
            self.counters[transport]["received"] += 1
            self.counters[transport]["in_flight"] += 1
        outcome = "errors"
        try:
            if self.delay:
                time.sleep(self.delay)
            if self.drop:
                outcome, answer = "dropped", None
            else:
                answer = make_response(packet, self.address, self.rcode)
                outcome = "replies_prepared" if answer is not None else "invalid"
            return answer
        finally:
            with self.lock:
                self.counters[transport][outcome] += 1
                self.counters[transport]["in_flight"] -= 1

    def snapshot(self):
        with self.lock:
            return {transport: counters.copy() for transport, counters in self.counters.items()}

    def start(self):
        for server in (self.tcp, self.udp):
            thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.05},
                                      daemon=True)
            thread.start()
            self.threads.append(thread)

    def close(self):
        for server in (self.tcp, self.udp):
            server.shutdown()
        for thread in self.threads:
            thread.join()
        self.tcp.server_close()
        self.udp.server_close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=0)
    parser.add_argument("--delay", type=float, default=0, help="response delay in seconds")
    parser.add_argument("--rcode", type=int, default=0, help="response code 0-15")
    parser.add_argument("--drop", action="store_true", help="drop UDP and close TCP without a reply")
    parser.add_argument("--address", type=ipaddress.IPv4Address, default="192.0.2.10")
    args = parser.parse_args()
    if not 0 <= args.port <= 65535 or not 0 <= args.rcode <= 15:
        parser.error("port must be 0-65535 and rcode must be 0-15")
    if not math.isfinite(args.delay) or args.delay < 0:
        parser.error("delay must be finite and nonnegative")
    try:
        fixture = Fixture(args.port, args.delay, args.rcode, args.drop, args.address)
    except OSError as exc:
        print(f"cannot bind fixture: {exc}", file=sys.stderr)
        return 1
    stop = threading.Event()
    signal.signal(signal.SIGTERM, lambda *_: stop.set())
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    fixture.start()
    try:
        print(json.dumps({"address": "127.0.0.1", "port": fixture.port}), flush=True)
        stop.wait()
    finally:
        fixture.close()
        print(json.dumps({"event": "stopped", "counters": fixture.snapshot()}), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
