#!/usr/bin/env python3
"""Measure a DNS server with bounded concurrent UDP or TCP clients."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ipaddress
import json
import math
import socket
import statistics
import struct
import sys
import time


def positive(value):
    value = int(value)
    if value <= 0:
        raise argparse.ArgumentTypeError("must be positive")
    return value


def question(name):
    try:
        labels = name.rstrip(".").encode("ascii").split(b".")
    except UnicodeEncodeError as exc:
        raise ValueError("domain must be ASCII") from exc
    if not labels or any(not label or len(label) > 63 for label in labels):
        raise ValueError("domain must contain nonempty labels of at most 63 bytes")
    wire = b"".join(bytes([len(label)]) + label for label in labels) + b"\0"
    if len(wire) > 255:
        raise ValueError("domain exceeds the DNS wire length limit")
    return wire + b"\0\x01\0\x01"


def recv_exact(sock, length):
    result = bytearray()
    while len(result) < length:
        chunk = sock.recv(length - len(result))
        if not chunk:
            raise ValueError("connection closed before complete DNS response")
        result.extend(chunk)
    return bytes(result)


def skip_name(packet, offset):
    """Skip an encoded owner name, checking labels and compression pointers."""
    start = offset
    while True:
        if offset >= len(packet):
            raise ValueError("truncated DNS name")
        length = packet[offset]
        if length & 0xc0 == 0xc0:
            if offset + 1 >= len(packet):
                raise ValueError("truncated DNS compression pointer")
            pointer = ((length & 0x3f) << 8) | packet[offset + 1]
            if pointer >= offset:
                raise ValueError("invalid DNS compression pointer")
            return offset + 2
        if length & 0xc0 or length > 63:
            raise ValueError("invalid DNS label")
        offset += 1
        if not length:
            return offset
        offset += length
        if offset > len(packet) or offset - start > 255:
            raise ValueError("truncated or oversized DNS name")


def check_records(packet, offset, counts, expected_ipv4):
    found = False
    for section, count in enumerate(counts):
        for _ in range(count):
            offset = skip_name(packet, offset)
            if offset + 10 > len(packet):
                raise ValueError("truncated DNS record header")
            record_type, record_class, _, length = struct.unpack_from("!HHIH", packet, offset)
            offset += 10
            if offset + length > len(packet):
                raise ValueError("truncated DNS record data")
            if (section == 0 and record_type == 1 and record_class == 1 and length == 4
                    and expected_ipv4 is not None and packet[offset:offset + 4] == expected_ipv4.packed):
                found = True
            offset += length
    if offset != len(packet):
        raise ValueError("trailing data after DNS records")
    if expected_ipv4 is not None and not found:
        raise ValueError(f"expected A record {expected_ipv4} not present")


def source_for(sequence, source_prefixes):
    """One 127/8 loopback address per /24, cycling when the pool is exhausted."""
    if not source_prefixes:
        return None
    index = sequence % source_prefixes
    return f"127.{index // 256 + 1}.{index % 256}.1"


def query(address, port, transport, timeout, qname, sequence, expected_rcode, expected_ipv4,
          source_ip=None):
    q = question(qname)
    ident = sequence & 0xffff
    request = struct.pack("!HHHHHH", ident, 0x0100, 1, 0, 0, 0) + q
    family = socket.AF_INET6 if address.version == 6 else socket.AF_INET
    kind = socket.SOCK_DGRAM if transport == "udp" else socket.SOCK_STREAM
    start = time.perf_counter_ns()
    with socket.socket(family, kind) as sock:
        sock.settimeout(timeout)
        if source_ip is not None:
            sock.bind((source_ip, 0))
        sock.connect((str(address), port))
        if transport == "udp":
            sock.sendall(request)
            response = sock.recv(65535)
        else:
            sock.sendall(struct.pack("!H", len(request)) + request)
            length = struct.unpack("!H", recv_exact(sock, 2))[0]
            response = recv_exact(sock, length)
    elapsed = time.perf_counter_ns() - start
    if len(response) < 12:
        raise ValueError("truncated response header")
    response_id, flags, qdcount, ancount, nscount, arcount = struct.unpack("!HHHHHH", response[:12])
    if response_id != ident or not flags & 0x8000 or flags & 0x7800:
        raise ValueError("response ID, QR, or opcode mismatch")
    if flags & 0x0200:
        raise ValueError("truncated DNS response")
    if flags & 0x000f != expected_rcode:
        raise ValueError(f"unexpected response code {flags & 0x000f}")
    if qdcount != 1 or response[12:12 + len(q)] != q:
        raise ValueError("response question does not match the request")
    check_records(response, 12 + len(q), (ancount, nscount, arcount), expected_ipv4)
    return elapsed


def percentile(values, percent):
    return values[math.ceil(len(values) * percent / 100) - 1]


def run(address, port, transport, timeout, domain, count, concurrency, warmup, unique, rcode,
        expected_ipv4, source_prefixes=0):
    def name_for(i):
        return f"q{i}.{domain.rstrip('.')}" if unique else domain

    question(name_for(count + warmup - 1))
    for i in range(warmup):
        query(address, port, transport, timeout, name_for(i), i, rcode, expected_ipv4,
              source_for(i, source_prefixes))

    def worker(index):
        samples = []
        for i in range(index, count, concurrency):
            sequence = i + warmup
            samples.append(query(address, port, transport, timeout, name_for(sequence),
                                 sequence, rcode, expected_ipv4,
                                 source_for(sequence, source_prefixes)))
        return samples

    start = time.perf_counter_ns()
    with ThreadPoolExecutor(max_workers=concurrency) as executor:
        samples = [sample for group in executor.map(worker, range(concurrency)) for sample in group]
    duration = (time.perf_counter_ns() - start) / 1e9
    samples.sort()
    return {"queries": count, "concurrency": concurrency, "warmup_queries": warmup,
            "transport": transport, "address": str(address), "port": port,
            "domain": domain, "unique_names": unique, "source_prefixes": source_prefixes,
            "expected_rcode": rcode,
            "expected_ipv4": str(expected_ipv4) if expected_ipv4 is not None else None,
            "timeout_seconds": timeout, "wall_seconds": duration,
            "queries_per_second": count / duration,
            "latency_ms": {"median": statistics.median(samples) / 1e6,
                           "p95": percentile(samples, 95) / 1e6,
                           "p99": percentile(samples, 99) / 1e6,
                           "max": samples[-1] / 1e6}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", type=ipaddress.ip_address, help="DNS server IP address")
    parser.add_argument("--port", type=positive, default=53)
    parser.add_argument("--transport", choices=("udp", "tcp"), default="udp")
    parser.add_argument("--domain", default="example.com")
    parser.add_argument("--count", type=positive, default=1000)
    parser.add_argument("--concurrency", type=positive, default=1)
    parser.add_argument("--warmup", type=int, default=10)
    parser.add_argument("--timeout", type=float, default=3.0)
    parser.add_argument("--unique", action="store_true", help="generate a unique name for every query")
    parser.add_argument("--source-prefixes", type=positive, metavar="N",
                        help="cycle through N distinct 127/8 loopback /24 IPv4 source prefixes")
    parser.add_argument("--rcode", type=int, default=0, help="expected DNS response code (0-15)")
    parser.add_argument("--expect-ipv4", type=ipaddress.IPv4Address,
                        help="require this IPv4 address in an answer A record")
    args = parser.parse_args()
    if args.port > 65535 or args.warmup < 0 or args.concurrency > args.count:
        parser.error("port must be <= 65535, warmup nonnegative, and concurrency <= count")
    if not math.isfinite(args.timeout) or args.timeout <= 0 or not 0 <= args.rcode <= 15:
        parser.error("timeout must be finite and positive and rcode must be in 0-15")
    if args.source_prefixes is not None and (args.address.version != 4
                                             or not args.address.is_loopback
                                             or args.source_prefixes > 255 * 256):
        parser.error("source-prefixes requires an IPv4 loopback destination and N <= 65280")
    try:
        result = run(args.address, args.port, args.transport, args.timeout, args.domain,
                     args.count, args.concurrency, args.warmup, args.unique, args.rcode,
                     args.expect_ipv4, args.source_prefixes or 0)
    except (OSError, ValueError) as exc:
        print(f"load run failed: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
