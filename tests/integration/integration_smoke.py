#!/usr/bin/env python3
"""Local-only server smoke test using an in-process fake upstream."""
import argparse
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time


def free_listener_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as tcp:
        tcp.bind(("127.0.0.1", 0))
        port = tcp.getsockname()[1]
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
            udp.bind(("127.0.0.1", port))
        return port


def make_query(name="smoke.test"):
    labels = b"".join(bytes((len(label),)) + label.encode("ascii")
                     for label in name.rstrip(".").split(".")) + b"\0"
    return b"\x12\x34\x01\x00\x00\x01\x00\x00\x00\x00\x00\x00" + labels + b"\x00\x01\x00\x01"


def question_end(packet):
    pos = 12
    while pos < len(packet) and packet[pos] != 0:
        size = packet[pos]
        if size & 0xC0 or pos + 1 + size > len(packet):
            raise ValueError("malformed QNAME")
        pos += size + 1
    if pos + 5 > len(packet):
        raise ValueError("truncated DNS question")
    return pos + 5


def fake_upstream(sock, stopped):
    sock.settimeout(0.2)
    while not stopped.is_set():
        try:
            query, peer = sock.recvfrom(4096)
        except socket.timeout:
            continue
        except OSError:
            return
        try:
            end = question_end(query)
        except ValueError:
            continue
        header = query[:2] + b"\x81\x80\x00\x01\x00\x01\x00\x00\x00\x00"
        answer = b"\xc0\x0c\x00\x01\x00\x01\x00\x00\x00\x3c\x00\x04\xc0\x00\x02\x0a"
        sock.sendto(header + query[12:end] + answer, peer)


def query_udp(port):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(3)
        sock.sendto(make_query(), ("127.0.0.1", port))
        return sock.recvfrom(4096)[0]


def recv_exact(sock, size):
    chunks = bytearray()
    while len(chunks) < size:
        block = sock.recv(size - len(chunks))
        if not block:
            raise RuntimeError("DNS TCP connection closed early")
        chunks.extend(block)
    return bytes(chunks)


def query_tcp(port, name="smoke.test"):
    packet = make_query(name)
    with socket.create_connection(("127.0.0.1", port), timeout=3) as sock:
        sock.settimeout(3)
        sock.sendall(len(packet).to_bytes(2, "big") + packet)
        size = int.from_bytes(recv_exact(sock, 2), "big")
        return recv_exact(sock, size)


def assert_answer(packet, transport):
    if len(packet) < 16 or packet[:2] != b"\x12\x34":
        raise AssertionError(f"{transport}: invalid DNS response header")
    if int.from_bytes(packet[6:8], "big") < 1 or not (packet[2] & 0x80):
        raise AssertionError(
            f"{transport}: response has no answer "
            f"(flags=0x{packet[2]:02x}, ancount={int.from_bytes(packet[6:8], 'big')}, "
            f"packet={packet.hex()})"
        )
    if b"\xc0\x00\x02\x0a" not in packet:
        raise AssertionError(f"{transport}: fake upstream A record missing")


def control(binary, config, words, body=None):
    result = subprocess.run(
        [binary, "--config", config, "personal", *words],
        input=body or "", capture_output=True, text=True, timeout=15, check=False)
    if result.returncode != 0:
        raise AssertionError(
            f"control {words} failed: exit={result.returncode} stderr={result.stderr}")
    try:
        return json.loads(result.stdout)
    except json.JSONDecodeError as exc:
        raise AssertionError(f"control {words} returned non-JSON: {result.stdout}") from exc


def assert_measurement_tools(pid, port, transport):
    bench = Path(__file__).resolve().parent.parent / "bench"
    command = [sys.executable, str(bench / "measure_process.py"), "--pid", str(pid),
               "--interval", "0.05", "--", sys.executable, str(bench / "dns_load.py"),
               "127.0.0.1", "--port", str(port), "--transport", transport,
               "--domain", "smoke.test", "--count", "8", "--concurrency", "2",
               "--warmup", "1", "--timeout", "2", "--expect-ipv4", "192.0.2.10"]
    result = subprocess.run(command, text=True, capture_output=True, timeout=20, check=False)
    if result.returncode:
        raise AssertionError(f"{transport} measurement tools failed: {result.stderr}")
    try:
        measurement = json.loads(result.stdout)
        load = json.loads(measurement["workload_stdout"])
        if (measurement["target_pid"] != pid or measurement["sample_count"] < 2
                or load["queries"] != 8 or load["transport"] != transport
                or load["expected_ipv4"] != "192.0.2.10"):
            raise ValueError("measurement report does not match workload")
    except (ValueError, KeyError, TypeError) as exc:
        raise AssertionError(f"invalid {transport} measurement report: {result.stdout}") from exc


def collect_diagnostics(pid, port, output_dir):
    """Controlled, shared-runner-only data plane samples (not a baseline)."""
    bench = Path(__file__).resolve().parent.parent / "bench"
    golden = output_dir / "dns-packets.json"
    capture = [sys.executable, str(bench / "dns_golden.py"), "capture", str(golden),
               "127.0.0.1", "--port", str(port), "--name", "smoke.test",
               "--name", "MiXeD.smoke.test"]
    replay = [sys.executable, str(bench / "dns_golden.py"), "verify", str(golden),
              "127.0.0.1", "--port", str(port)]
    for command in (capture, replay):
        subprocess.run(command, check=True, timeout=20)
    for transport in ("udp", "tcp"):
        command = [sys.executable, str(bench / "repeat_load.py"), "127.0.0.1",
                   "--pid", str(pid), "--port", str(port), "--transport", transport,
                   "--domain", "smoke.test", "--expect-ipv4", "192.0.2.10",
                   "--count", "100", "--concurrency", "4", "--warmup", "5",
                   "--warmup-runs", "1", "--runs", "3"]
        with (output_dir / f"{transport}-uncached.json").open("w", encoding="utf-8") as output:
            subprocess.run(command, stdout=output, check=True, timeout=60)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", help="built 9ns executable")
    parser.add_argument("--diagnostics", type=Path, help="write opt-in CI diagnostic artifacts")
    args = parser.parse_args()
    binary = os.path.abspath(args.binary)

    # The server has no HTTP API, legacy shell, TUI or service controls.
    for removed in (["--legacy"], ["--service", "status"], ["--update"], ["--no-check-update"],
                     ["--glinet"], ["--no-permcheck"], ["--tui"],
                     ["--web-addr", "127.0.0.1:3000"], ["--local-frontend"]):
        rejected = subprocess.run([binary, *removed], capture_output=True, text=True,
                                   timeout=10, check=False)
        if rejected.returncode != 2:
            raise AssertionError(
                f"removed option accepted {removed}: exit={rejected.returncode} "
                f"stderr={rejected.stderr}")

    if args.diagnostics is not None:
        args.diagnostics.mkdir(parents=True, exist_ok=True)
    upstream = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    upstream.bind(("127.0.0.1", 0))
    upstream_port = upstream.getsockname()[1]
    dns_port = free_listener_port()
    stop_upstream = threading.Event()
    thread = threading.Thread(target=fake_upstream, args=(upstream, stop_upstream), daemon=True)
    thread.start()

    with tempfile.TemporaryDirectory(prefix="nine-smoke-") as work:
        config = os.path.join(work, "config.yaml")
        with open(config, "w", encoding="utf-8") as out:
            out.write(f"""dns:
  upstream_mode: parallel
  addresses: [127.0.0.1:{dns_port}]
  bootstrap_dns: []
  upstream_dns: [udp://127.0.0.1:{upstream_port}]
  dns64_prefixes: []
  upstream_timeout: 2s
  ratelimit: 0
  cache_size: 0
  queue_limit: 0
  bootstrap_prefer_ipv6: false
  refuse_any: true
  use_dns64: false
log:
  verbose: false
schema_version: 35
""")
        os.chmod(config, 0o600)
        check = subprocess.run([binary, "--config", config, "--check-config"],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                               timeout=10)
        if check.returncode:
            raise AssertionError(f"config check failed: {check.stdout}{check.stderr}")

        # An unsupported upstream scheme must fail the config check instead of
        # producing a server that answers every query with SERVFAIL.
        bad_config = os.path.join(work, "bad-config.yaml")
        with open(config, encoding="utf-8") as src:
            text = src.read()
        with open(bad_config, "w", encoding="utf-8") as out:
            out.write(text.replace("udp://127.0.0.1:", "tls://127.0.0.1:"))
        os.chmod(bad_config, 0o600)
        bad = subprocess.run([binary, "--config", bad_config, "--check-config"],
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                             timeout=10)
        if bad.returncode == 0:
            raise AssertionError("config check accepted unsupported upstream scheme")
        if "upstream_dns" not in (bad.stdout + bad.stderr):
            raise AssertionError(f"config check error does not name upstream_dns: "
                                 f"{bad.stdout}{bad.stderr}")

        # Failed reloads can temporarily close the listeners. Wait for refresh()
        # to report its outcome, not a timer or a response from the old listener.
        rejected_config = threading.Event()
        restored_services = threading.Event()
        proc = subprocess.Popen([binary, "--config", config, "--work-dir", work],
                                stderr=subprocess.PIPE, text=True, errors="replace")

        def monitor_reload():
            with proc.stderr as stream:
                for line in stream:
                    sys.stderr.write(line)
                    if "updating configuration manager:" in line and "upstream_dns" in line:
                        rejected_config.set()
                    elif "reload failed; previous services restored:" in line:
                        restored_services.set()

        monitor = threading.Thread(target=monitor_reload, daemon=True)
        monitor.start()
        socket_path = Path(work) / "control.sock"
        try:
            deadline = time.monotonic() + 10
            healthy = False
            while time.monotonic() < deadline and proc.poll() is None:
                try:
                    if control(binary, config, ["health"]).get("ok") is True:
                        healthy = True
                        break
                except AssertionError:
                    pass
                time.sleep(0.1)
            if not healthy:
                raise AssertionError(f"server did not become healthy (exit={proc.poll()})")
            if not socket_path.exists():
                raise AssertionError(f"control socket was not created: {socket_path}")
            info = control(binary, config, ["info"])
            if not isinstance(info.get("version"), str) or info.get("os") != "linux":
                raise AssertionError(f"invalid info response: {info}")
            settings = control(binary, config, ["settings", "get"])
            if set(settings.keys()) != {"dns"}:
                raise AssertionError(f"settings response must contain only dns: {settings}")
            if settings["dns"]["ratelimit"] != 0:
                raise AssertionError("unexpected initial ratelimit")
            assert_answer(query_udp(dns_port), "UDP")
            assert_answer(query_tcp(dns_port), "TCP")
            for limit in (12, 0):
                patched = control(binary, config, ["settings", "patch-dns"],
                                   json.dumps({"ratelimit": limit}))
                if patched["dns"]["ratelimit"] != limit:
                    raise AssertionError(f"ratelimit patch failed: {patched}")
                if control(binary, config, ["settings", "get"])["dns"]["ratelimit"] != limit:
                    raise AssertionError("ratelimit patch did not persist")
            with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as busy:
                busy.bind(("127.0.0.1", 0))
                busy.listen()
                conflict = text.replace(f":{dns_port}]", f":{busy.getsockname()[1]}]")
                if conflict == text:
                    raise AssertionError("conflict config did not change the DNS port")
                for invalid, outcome in ((Path(bad_config).read_text(), rejected_config),
                                          (conflict, restored_services)):
                    outcome.clear()
                    Path(config).write_text(invalid, encoding="utf-8")
                    proc.send_signal(signal.SIGHUP)
                    if not outcome.wait(timeout=10):
                        raise AssertionError(
                            f"reload did not report expected failure (exit={proc.poll()})")
                    assert_answer(query_udp(dns_port), "UDP after failed reload")
                    if control(binary, config, ["health"]).get("ok") is not True:
                        raise AssertionError("control lost after failed reload")
            Path(config).write_text(text, encoding="utf-8")
            saved = Path(work) / "saved.yaml"
            Path(config).rename(saved)
            Path(config).mkdir()
            try:
                failed = control(binary, config, ["settings", "patch-dns"], '{"ratelimit":12}')
                if "msg" not in failed:
                    raise AssertionError(f"DNS settings accepted despite write failure: {failed}")
                assert_answer(query_udp(dns_port), "UDP after failed settings write")
                live = control(binary, config, ["settings", "get"])
                if live["dns"]["ratelimit"] != 0:
                    raise AssertionError("failed write changed live DNS settings")
            finally:
                Path(config).rmdir()
                saved.rename(config)
            assert_measurement_tools(proc.pid, dns_port, "udp")
            assert_measurement_tools(proc.pid, dns_port, "tcp")
            if args.diagnostics is not None:
                collect_diagnostics(proc.pid, dns_port, args.diagnostics)
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as silent, socket.socket() as tcp:
                silent.bind(("127.0.0.1", 0))
                tcp.bind(("127.0.0.1", 0))
                tcp.listen()
                tcp.settimeout(4)
                servers = [f"udp://127.0.0.1:{silent.getsockname()[1]}",
                           f"tcp://127.0.0.1:{tcp.getsockname()[1]}"]
                patched = control(binary, config, ["settings", "patch-dns"],
                                   json.dumps({"upstream_servers": servers}))
                if "msg" in patched:
                    raise AssertionError(f"upstream patch failed: {patched}")
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                    client.settimeout(3)
                    client.sendto(make_query(), ("127.0.0.1", dns_port))
                    conn, _ = tcp.accept()
                    with conn:
                        conn.settimeout(2)
                        query = recv_exact(conn, int.from_bytes(recv_exact(conn, 2), "big"))
                        reply = query[:2] + bytes.fromhex("81800001000100000000") + query[12:question_end(query)]
                        reply += bytes.fromhex("c00c000100010000003c0004c000020a")
                        conn.sendall(len(reply).to_bytes(2, "big") + reply)
                    assert_answer(client.recv(4096), "TCP fallback")
        finally:
            if proc.poll() is None:
                proc.send_signal(signal.SIGTERM)
                try:
                    proc.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=3)
                    raise AssertionError("server did not stop after SIGTERM")
            monitor.join(timeout=1)
            if proc.returncode not in (0, -signal.SIGTERM):
                raise AssertionError(f"server exited unexpectedly: {proc.returncode}")
            if socket_path.exists():
                raise AssertionError(f"control socket was not removed: {socket_path}")
    stop_upstream.set()
    upstream.close()
    thread.join(timeout=1)
    print("local smoke test passed: config check, control socket, UDP/TCP forwarding, SIGTERM")


if __name__ == "__main__":
    main()
