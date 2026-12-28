#!/usr/bin/env python3
"""Capture and replay exact DNS responses against a controlled server configuration."""
import argparse
import json
from pathlib import Path
import socket
import struct
import sys

from dns_load import question, recv_exact, skip_name


class GoldenError(Exception):
    pass


def query_wire(name, ident):
    return struct.pack("!HHHHHH", ident, 0x0100, 1, 0, 0, 0) + question(name)


def exchange(address, port, transport, timeout, request):
    family = socket.AF_INET6 if ":" in address else socket.AF_INET
    kind = socket.SOCK_DGRAM if transport == "udp" else socket.SOCK_STREAM
    with socket.socket(family, kind) as sock:
        sock.settimeout(timeout)
        sock.connect((address, port))
        if transport == "udp":
            sock.sendall(request)
            response = sock.recv(65535)
        else:
            sock.sendall(struct.pack("!H", len(request)) + request)
            size = struct.unpack("!H", recv_exact(sock, 2))[0]
            response = recv_exact(sock, size)
    validate_response(request, response)
    return response


def validate_response(request, response):
    if len(response) < 12:
        raise GoldenError("truncated DNS response")
    ident, flags, questions, answers, authorities, additionals = struct.unpack_from("!HHHHHH", response)
    if response[:2] != request[:2] or not flags & 0x8000 or flags & 0x7800 or flags & 0x0200:
        raise GoldenError("DNS ID/QR/opcode mismatch or truncated response")
    if questions != 1:
        raise GoldenError("expected exactly one question")
    offset = skip_name(response, 12)
    if offset + 4 > len(response):
        raise GoldenError("truncated DNS question")
    # A server may canonicalize case in the question. Exact output is checked by replay.
    if response[offset:offset + 4] != request[-4:]:
        raise GoldenError("response question type/class differs from request")
    offset += 4
    for count in (answers, authorities, additionals):
        for _ in range(count):
            offset = skip_name(response, offset)
            if offset + 10 > len(response):
                raise GoldenError("truncated DNS record header")
            length = struct.unpack_from("!H", response, offset + 8)[0]
            offset += 10 + length
            if offset > len(response):
                raise GoldenError("truncated DNS record data")
    if offset != len(response):
        raise GoldenError("trailing data after DNS records")


def capture(address, port, timeout, names, transports):
    entries = []
    for index, (transport, name) in enumerate((t, n) for t in transports for n in names):
        if index >= 65535:
            raise GoldenError("too many queries for unique DNS IDs")
        request = query_wire(name, index + 1)
        response = exchange(address, port, transport, timeout, request)
        entries.append({"transport": transport, "request_hex": request.hex(),
                        "response_hex": response.hex()})
    return {"format_version": 1, "entries": entries}


def verify(address, port, timeout, data):
    if (not isinstance(data, dict) or data.get("format_version") != 1
            or not isinstance(data.get("entries"), list) or not data["entries"]):
        raise GoldenError("invalid or empty golden file")
    for index, entry in enumerate(data["entries"], 1):
        if not isinstance(entry, dict) or entry.get("transport") not in ("udp", "tcp"):
            raise GoldenError(f"invalid entry {index}")
        try:
            request = bytes.fromhex(entry["request_hex"])
            expected = bytes.fromhex(entry["response_hex"])
        except (KeyError, ValueError, TypeError) as exc:
            raise GoldenError(f"invalid hex in entry {index}") from exc
        if len(request) < 17 or len(request) > 65535 or len(expected) < 12:
            raise GoldenError(f"invalid packet length in entry {index}")
        validate_response(request, expected)
        actual = exchange(address, port, entry["transport"], timeout, request)
        if actual != expected:
            raise GoldenError(f"entry {index} ({entry['transport']}) differs: "
                              f"expected {expected.hex()}, got {actual.hex()}")
    return len(data["entries"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("capture", "verify"))
    parser.add_argument("file", type=Path, help="JSON snapshot; capture will not overwrite a file")
    parser.add_argument("address", help="server IP address")
    parser.add_argument("--port", type=int, default=53)
    parser.add_argument("--timeout", type=float, default=3.0)
    parser.add_argument("--transport", choices=("udp", "tcp", "both"), default="both")
    parser.add_argument("--name", action="append", help="A/IN name to capture (repeatable)")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or not 0 < args.timeout <= 60:
        parser.error("port must be 1-65535 and timeout must be positive and <= 60 seconds")
    try:
        if args.mode == "capture":
            names = args.name or ["example.test"]
            transports = ("udp", "tcp") if args.transport == "both" else (args.transport,)
            data = capture(args.address, args.port, args.timeout, names, transports)
            with args.file.open("x", encoding="utf-8") as output:
                json.dump(data, output, indent=2)
                output.write("\n")
            print(f"captured {len(data['entries'])} DNS responses")
        else:
            if args.name or args.transport != "both":
                parser.error("--name and --transport apply only to capture")
            data = json.loads(args.file.read_text(encoding="utf-8"))
            print(f"verified {verify(args.address, args.port, args.timeout, data)} DNS responses")
    except (GoldenError, OSError, ValueError, socket.timeout) as exc:
        print(f"golden replay failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
