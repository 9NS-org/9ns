#!/usr/bin/env python3
"""Sample a Linux process while running a workload, and emit a JSON report."""
import argparse
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time


class MeasurementError(Exception):
    pass


def sample(pid):
    root = Path("/proc") / str(pid)
    try:
        # comm may contain spaces and parentheses; fields after its last ')' start at state (3).
        stat = (root / "stat").read_text()
        rest = stat[stat.rfind(")") + 2:].split()
        if len(rest) < 20 or rest[0] == "Z":
            raise MeasurementError("target exited or has invalid process statistics")
        status = {}
        for line in (root / "status").read_text().splitlines():
            key, sep, value = line.partition(":")
            if sep:
                status[key] = value.strip()
        def number(key, unit=None):
            parts = status[key].split()
            if len(parts) != (2 if unit else 1) or (unit and parts[1] != unit):
                raise MeasurementError(f"unexpected {key} in process status")
            return int(parts[0])
        return {"start_ticks": int(rest[19]), "user_ticks": int(rest[11]),
                "system_ticks": int(rest[12]), "rss_kib": number("VmRSS", "kB"),
                "lifetime_peak_rss_kib": number("VmHWM", "kB"),
                "voluntary_context_switches": number("voluntary_ctxt_switches"),
                "involuntary_context_switches": number("nonvoluntary_ctxt_switches")}
    except (OSError, ValueError, IndexError, KeyError) as exc:
        raise MeasurementError(f"cannot read process {pid}: {exc}") from exc


def measure(pid, interval, command):
    if sys.platform != "linux":
        raise MeasurementError("process measurement requires Linux /proc")
    ticks_per_second = os.sysconf("SC_CLK_TCK")
    first = sample(pid)
    samples = [first]
    start = time.monotonic()
    # Files, rather than pipes, allow a verbose workload to run without blocking.
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        try:
            child = subprocess.Popen(command, stdout=out, stderr=err)
        except OSError as exc:
            raise MeasurementError(f"cannot start workload: {exc}") from exc
        try:
            while True:
                try:
                    code = child.wait(timeout=interval)
                    finished = True
                except subprocess.TimeoutExpired:
                    finished = False
                current = sample(pid)
                if current["start_ticks"] != first["start_ticks"]:
                    raise MeasurementError("target PID was reused during measurement")
                samples.append(current)
                if finished:
                    break
        finally:
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()
        elapsed = time.monotonic() - start
        if code:
            err.seek(0)
            raise MeasurementError(f"workload exited {code}: "
                                   + err.read(4096).decode("utf-8", errors="replace").strip())
        # Reject, rather than silently truncate, a workload result too large for this report.
        size = out.tell()
        if size > 1024 * 1024:
            raise MeasurementError("workload stdout exceeds 1 MiB")
        out.seek(0)
        workload_stdout = out.read().decode("utf-8", errors="replace")
    last = samples[-1]
    delta = lambda key: last[key] - first[key]
    if any(delta(key) < 0 for key in ("user_ticks", "system_ticks",
                                      "voluntary_context_switches", "involuntary_context_switches")):
        raise MeasurementError("process counters decreased during measurement")
    rss = [s["rss_kib"] for s in samples]
    return {"target_pid": pid, "target_start_ticks": first["start_ticks"],
            "command": command, "interval_seconds": interval, "wall_seconds": elapsed,
            "clock_ticks_per_second": ticks_per_second, "sample_count": len(samples),
            "user_cpu_seconds": delta("user_ticks") / ticks_per_second,
            "system_cpu_seconds": delta("system_ticks") / ticks_per_second,
            "voluntary_context_switches": delta("voluntary_context_switches"),
            "involuntary_context_switches": delta("involuntary_context_switches"),
            "rss_kib": {"initial": rss[0], "final": rss[-1], "max_sampled": max(rss),
                        "median_sampled": statistics.median(rss),
                        "lifetime_peak_final": last["lifetime_peak_rss_kib"]},
            "workload_stdout": workload_stdout}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", type=int, required=True, help="PID of the server to observe")
    parser.add_argument("--interval", type=float, default=0.1, help="RSS sample interval in seconds")
    parser.add_argument("command", nargs=argparse.REMAINDER, help="workload command after --")
    args = parser.parse_args()
    if args.pid <= 0 or not math.isfinite(args.interval) or args.interval <= 0:
        parser.error("PID and interval must be positive; interval must be finite")
    command = args.command
    if command and command[0] == "--":
        command = command[1:]
    if not command:
        parser.error("specify a workload command after --")
    try:
        result = measure(args.pid, args.interval, command)
    except MeasurementError as exc:
        print(f"measurement failed: {exc}", file=sys.stderr)
        return 1
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
