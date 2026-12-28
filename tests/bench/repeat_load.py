#!/usr/bin/env python3
"""Repeat a DNS load probe while measuring an existing Linux server process."""
import argparse
import ipaddress
import json
import math
from pathlib import Path
import statistics
import subprocess
import sys

DIRECTORY = Path(__file__).resolve().parent


def positive(value):
    value = int(value)
    if value <= 0:
        raise argparse.ArgumentTypeError("must be positive")
    return value


def nonnegative(value):
    value = int(value)
    if value < 0:
        raise argparse.ArgumentTypeError("must be nonnegative")
    return value


def summarize(runs):
    """Median of independent run metrics, not a pooled-query percentile."""
    median = lambda values: statistics.median(values)
    issued = lambda run: run["load"]["queries"] + run["load"]["warmup_queries"]
    cpu = lambda run, key: run["measurement"][key] * 1e6 / issued(run)
    switches = lambda run, key: run["measurement"][key] / issued(run)
    return {"queries_per_second": median(run["load"]["queries_per_second"] for run in runs),
            "latency_ms": {key: median(run["load"]["latency_ms"][key] for run in runs)
                           for key in ("median", "p95", "p99", "max")},
            "user_cpu_seconds": median(run["measurement"]["user_cpu_seconds"] for run in runs),
            "system_cpu_seconds": median(run["measurement"]["system_cpu_seconds"] for run in runs),
            "cpu_us_per_issued_query": {
                "user": median(cpu(run, "user_cpu_seconds") for run in runs),
                "system": median(cpu(run, "system_cpu_seconds") for run in runs),
                "total": median((cpu(run, "user_cpu_seconds") + cpu(run, "system_cpu_seconds"))
                                for run in runs)},
            "context_switches_per_issued_query": {
                key: median(switches(run, key) for run in runs)
                for key in ("voluntary_context_switches", "involuntary_context_switches")},
            "rss_kib": {key: median(run["measurement"]["rss_kib"][key] for run in runs)
                        for key in ("initial", "final", "max_sampled", "median_sampled")},
            "max_sampled_rss_kib": median(run["measurement"]["rss_kib"]["max_sampled"]
                                          for run in runs)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", type=ipaddress.ip_address)
    parser.add_argument("--pid", type=positive, required=True, help="server PID on this host")
    parser.add_argument("--port", type=positive, default=53)
    parser.add_argument("--transport", choices=("udp", "tcp"), default="udp")
    parser.add_argument("--domain", default="example.test")
    parser.add_argument("--count", type=positive, default=1000)
    parser.add_argument("--concurrency", type=positive, default=1)
    parser.add_argument("--warmup", type=nonnegative, default=10, help="warmup queries per run")
    parser.add_argument("--warmup-runs", type=nonnegative, default=1)
    parser.add_argument("--runs", type=positive, default=5)
    parser.add_argument("--timeout", type=float, default=3.0)
    parser.add_argument("--interval", type=float, default=0.1)
    parser.add_argument("--unique", action="store_true", help="unique names across all runs")
    parser.add_argument("--source-prefixes", type=positive, metavar="N",
                        help="cycle through N loopback IPv4 /24 source prefixes")
    parser.add_argument("--rcode", type=int, default=0)
    parser.add_argument("--expect-ipv4", type=ipaddress.IPv4Address)
    args = parser.parse_args()
    if args.port > 65535 or args.concurrency > args.count or not 0 <= args.rcode <= 15:
        parser.error("port must be <= 65535, concurrency <= count, and rcode in 0-15")
    if not math.isfinite(args.timeout) or args.timeout <= 0 or not math.isfinite(args.interval) or args.interval <= 0:
        parser.error("timeout and interval must be finite and positive")
    if args.source_prefixes is not None and (args.address.version != 4
                                             or not args.address.is_loopback
                                             or args.source_prefixes > 255 * 256):
        parser.error("source-prefixes requires an IPv4 loopback destination and N <= 65280")

    runs = []
    try:
        for run_index in range(args.warmup_runs + args.runs):
            # Distinct suffixes prevent a prior run from warming a unique-name run.
            domain = f"run{run_index}.{args.domain.rstrip('.')}" if args.unique else args.domain
            load = [sys.executable, str(DIRECTORY / "dns_load.py"), str(args.address),
                    "--port", str(args.port), "--transport", args.transport,
                    "--domain", domain, "--count", str(args.count),
                    "--concurrency", str(args.concurrency), "--warmup", str(args.warmup),
                    "--timeout", str(args.timeout), "--rcode", str(args.rcode)]
            if args.unique:
                load.append("--unique")
            if args.source_prefixes is not None:
                load.extend(["--source-prefixes", str(args.source_prefixes)])
            if args.expect_ipv4 is not None:
                load.extend(["--expect-ipv4", str(args.expect_ipv4)])
            command = [sys.executable, str(DIRECTORY / "measure_process.py"),
                       "--pid", str(args.pid), "--interval", str(args.interval), "--", *load]
            proc = subprocess.run(command, text=True, capture_output=True, check=False)
            if proc.returncode:
                raise RuntimeError(f"run {run_index + 1} failed: {proc.stderr.strip()}")
            measurement = json.loads(proc.stdout)
            workload = json.loads(measurement.pop("workload_stdout"))
            if (measurement["target_pid"] != args.pid or workload["queries"] != args.count
                    or workload["transport"] != args.transport or workload["domain"] != domain
                    or workload["source_prefixes"] != (args.source_prefixes or 0)):
                raise RuntimeError(f"run {run_index + 1} returned inconsistent metadata")
            runs.append({"measurement": measurement, "load": workload})
        start_ticks = runs[0]["measurement"]["target_start_ticks"]
        if any(run["measurement"]["target_start_ticks"] != start_ticks for run in runs):
            raise RuntimeError("server PID was reused between runs")
    except (OSError, RuntimeError, ValueError, KeyError, TypeError) as exc:
        print(f"repeated load failed: {exc}", file=sys.stderr)
        return 1

    measured = runs[args.warmup_runs:]
    summary = summarize(measured)
    print(json.dumps({"warmup_runs": runs[:args.warmup_runs], "runs": measured,
                      "median_of_runs": summary}, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
