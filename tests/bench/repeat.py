#!/usr/bin/env python3
"""Repeat the opt-in microbenchmark and emit measurements as JSON (Linux)."""

import argparse
import json
import os
import platform
import re
import statistics
import subprocess
import sys
import tempfile
import time

LINE = re.compile(r"^(.+?)\s+([0-9.]+) ns/op\s+([0-9]+) ops/s\s+\(([0-9]+) iters\)$")


def positive(value):
    number = int(value)
    if number <= 0:
        raise argparse.ArgumentTypeError("must be positive")
    return number


def run_once(command):
    # Temporary files avoid deadlocking on a full pipe while wait4 collects
    # resource usage for this child only (not cumulative RUSAGE_CHILDREN).
    with tempfile.TemporaryFile() as stdout, tempfile.TemporaryFile() as stderr:
        started = time.monotonic_ns()
        child = subprocess.Popen(command, stdout=stdout, stderr=stderr)
        _, status, usage = os.wait4(child.pid, 0)
        elapsed = time.monotonic_ns() - started
        if os.WIFEXITED(status):
            child.returncode = os.WEXITSTATUS(status)
        elif os.WIFSIGNALED(status):
            child.returncode = -os.WTERMSIG(status)
        else:
            raise RuntimeError("benchmark stopped without exiting")
        stdout.seek(0)
        stderr.seek(0)
        out = stdout.read().decode("utf-8", errors="replace")
        err = stderr.read().decode("utf-8", errors="replace")
        if child.returncode != 0:
            raise RuntimeError(f"benchmark exited {child.returncode}: {err.strip()}")
        cases = {}
        for line in out.splitlines():
            match = LINE.fullmatch(line)
            if not match:
                raise RuntimeError(f"unrecognized benchmark output: {line!r}")
            name, ns, ops, iterations = match.groups()
            name = name.strip()
            if name in cases:
                raise RuntimeError(f"duplicate benchmark case: {name}")
            cases[name] = {"ns_per_op": float(ns), "ops_per_second": int(ops),
                           "iterations": int(iterations)}
        if not cases:
            raise RuntimeError("benchmark produced no cases")
        if err.strip():
            raise RuntimeError(f"benchmark wrote to stderr: {err.strip()}")
        return {"wall_seconds": elapsed / 1e9, "user_seconds": usage.ru_utime,
                "system_seconds": usage.ru_stime, "peak_rss_kib": usage.ru_maxrss,
                "voluntary_context_switches": usage.ru_nvcsw,
                "involuntary_context_switches": usage.ru_nivcsw, "cases": cases}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", help="path to nine_bench_tests")
    parser.add_argument("--runs", type=positive, default=5)
    parser.add_argument("--warmups", type=int, default=1)
    parser.add_argument("--multiplier", type=positive, default=1)
    args = parser.parse_args()
    if args.warmups < 0:
        parser.error("--warmups must be nonnegative")
    command = [args.binary, "-n", str(args.multiplier)]
    try:
        for _ in range(args.warmups):
            run_once(command)
        runs = [run_once(command) for _ in range(args.runs)]
        expected = {name: case["iterations"] for name, case in runs[0]["cases"].items()}
        if any({name: case["iterations"] for name, case in run["cases"].items()} != expected
               for run in runs[1:]):
            raise RuntimeError("benchmark cases or iteration counts changed between runs")
    except (OSError, RuntimeError) as exc:
        print(f"benchmark failed: {exc}", file=sys.stderr)
        return 1
    metrics = ("wall_seconds", "user_seconds", "system_seconds", "peak_rss_kib",
               "voluntary_context_switches", "involuntary_context_switches")
    summary = {key: statistics.median(run[key] for run in runs) for key in metrics}
    summary["cases"] = {
        name: {"median_ns_per_op": statistics.median(run["cases"][name]["ns_per_op"]
                                                     for run in runs),
               "iterations": iterations}
        for name, iterations in expected.items()
    }
    result = {"command": command, "warmups": args.warmups, "runs": runs,
              "median": summary,
              "environment": {"platform": platform.platform(), "machine": platform.machine(),
                              "processor": platform.processor(), "python": platform.python_version()}}
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
