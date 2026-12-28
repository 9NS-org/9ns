# Repeated microbenchmarks

> The benchmark sources live under `tests/bench/`; commands below are run
> from the repository root.

On a fixed, supported Linux toolchain and machine, build the opt-in benchmark
in Release mode and run it repeatedly:

```sh
cmake --preset gcc16-cxx26 -DNINE_BUILD_BENCHMARKS=ON
cmake --build --preset gcc16-cxx26 --parallel 2
python3 tests/bench/repeat.py build/gcc16-cxx26/nine_bench_tests \
  --warmups 2 --runs 7 --multiplier 10 > /tmp/9ns-microbench.json
```

`tests/bench/bench.cpp` measures four cases:

- `dns parse` — `nine::dns::Message::parse` over a synthetic A response
- `dns serialize` — parse then `serialize()`
- `config parse` — `nine::configmgr::parse_yaml` over a minimal v35 config
- `json parse` — `nine::Json::parse` over a small object

Keep the JSON outside the repository and record the commit, compiler, OpenSSL,
CPU, operating system, build flags, machine load, and workload configuration
alongside it. Use identical settings when comparing commits. Warmups and each
measured run are separate processes. The runner preserves all samples and
reports medians. It fails if a run fails, emits diagnostics, produces malformed
output, or changes its set of cases or iteration counts.

The per-case times are the benchmark's rounded wall-clock averages, not
latency percentiles. User/system CPU time, peak RSS (KiB), context switches,
and elapsed time cover the **entire benchmark process**, including startup,
setup, and all cases.

## End-to-end probe

`dns_load.py` sends A/IN queries to an explicitly specified server. It supports
UDP and TCP, bounded concurrent clients, warmup, and either one repeated name
or sequential unique names:

```sh
python3 tests/bench/dns_load.py 127.0.0.1 --port 15353 --domain example.test \
  --transport udp --count 10000 --concurrency 16 --warmup 100
```

Use `--unique` for a cache-miss-oriented workload. Pass
`--expect-ipv4 192.0.2.10` to require that A record in the answer section.
`--source-prefixes N` cycles through `127.1.0.1`, `127.1.1.1`, etc. for
rate-limit probes. The probe is closed-loop load and does not validate full
message semantics or DNSSEC.

### Repeated end-to-end runs

`repeat_load.py` combines the probe and server process monitor, preserves each
run, and reports medians of the run-level summaries:

```sh
python3 tests/bench/repeat_load.py 127.0.0.1 --pid "$SERVER_PID" --port 15353 \
  --domain example.test --expect-ipv4 192.0.2.10 --warmup-runs 1 --runs 5 \
  --warmup 100 --count 10000 --concurrency 16 > /tmp/9ns-load-runs.json
```

The server and its upstream must already be running. An unsuccessful run
invalidates the whole report.

## Exact-response behavior snapshots

Use `dns_golden.py` with a fixed server configuration, deterministic upstream,
and **cache disabled** (or another setup with stable TTLs):

```sh
python3 tests/bench/dns_golden.py capture /tmp/9ns-golden.json 127.0.0.1 \
  --port 15353 --name example.test --name MiXeD.test
python3 tests/bench/dns_golden.py verify /tmp/9ns-golden.json 127.0.0.1 --port 15353
```

Capture refuses to overwrite an existing file. The JSON holds complete query
and response packet hex for UDP and TCP, with fixed IDs. Replay sends the same
queries and requires exact response bytes.

## CI end-to-end diagnostics (not a performance baseline)

The supported-toolchain Release CI job optionally invokes
`tests/integration/integration_smoke.py build/gcc16-cxx26/9ns --diagnostics DIR`
after its regular tests. It starts the server with a loopback UDP upstream,
cache and rate limiting disabled, records exact UDP/TCP packet responses,
replays them, and runs measured UDP and TCP batches with 100 queries per batch.
Shared GitHub runners vary in hardware and contention: do not compare these
samples as performance results or use them to gate a hot-path optimization.

## Controlled upstream fixture

`upstream_fixture.py` serves UDP and TCP on the same loopback port and prints
its address and selected port as one JSON line:

```sh
python3 tests/bench/upstream_fixture.py --port 1053
```

Point the server under test at that port using a suitable local configuration.
The fixture returns a fixed A record (default `192.0.2.10`), with options for
`--delay`, `--rcode`, or `--drop`.

## Server process measurements

`measure_process.py` observes an already-running server while it launches a
workload command (no shell is used):

```sh
python3 tests/bench/measure_process.py --pid "$SERVER_PID" --interval 0.1 -- \
  python3 tests/bench/dns_load.py 127.0.0.1 --port 15353 --domain example.test \
  --count 10000 --concurrency 16 > /tmp/9ns-process-run.json
```

The JSON includes the workload's stdout, elapsed time, process user/system CPU
deltas, and sampled RSS. The runner unit tests need only Python 3 on Linux and
are registered with CTest as `nine_benchmark_harness_tests` when
`NINE_BUILD_INTEGRATION_TESTS` is enabled:

```sh
python3 -m unittest discover -s tests/bench -p 'test_*.py'
```
