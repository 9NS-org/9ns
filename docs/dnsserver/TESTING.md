# Testing

## Running

```sh
cmake --preset gcc16-cxx26 && cmake --build --preset gcc16-cxx26
ctest --preset gcc16-cxx26 --output-on-failure
```

CTest presets exist for `gcc16-cxx26`, `gcc16-cxx26-asan` and
`gcc16-cxx26-tsan`. Useful filters:

```sh
ctest --test-dir build/gcc16-cxx26 -R ctlsvc --output-on-failure   # one suite
ctest --test-dir build/gcc16-cxx26 -L unit                         # label group
ctest --test-dir build/gcc16-cxx26 -L integration
# or run a suite binary directly (same args CTest passes):
./build/gcc16-cxx26/nine_ctlsvc_tests
./build/gcc16-cxx26/nine_fuzz_tests -n 200
```

14 tests are registered by default (`ctest -N`) in the server-only preset:
seven C++ unit suites, four CMake architecture/include checks, the
deterministic fuzz-smoke suite, the Python integration smoke test, and the
benchmark-harness tests.

## Suites

| CTest name | Binary / source | Covers |
| --- | --- | --- |
| `nine_harness_tests` | `tests/unit/core/test_harness.cpp` | shared test harness (`tests/support/ninetest.hpp`): assertions, `NINE_CASE` filtering, temp dirs, `wait_until`, host lookup |
| `nine_byte_lru_tests` | `tests/unit/core/test_byte_lru.cpp` | response-cache replacement, promotion, eviction, clear and overflow-safe size arithmetic |
| `nine_dnssvc_tests` | `tests/unit/core/test_dnssvc.cpp` | DNS service: DNSSEC validation against an in-memory signed tree, signed cache replay, queue limit, config round trip, ignored `http` section (`STRICT_WARNINGS`) |
| `nine_dnsserve_tests` | `tests/unit/core/test_dnsserve.cpp` | shared listener runtime (`net/dnsserve.hpp`): UDP worker pool, queue shedding, throwing handlers, concurrency limit, TCP framing, idle deadlines, connection caps, `stop()` semantics (`STRICT_WARNINGS`) |
| `nine_ctlsvc_tests` | `tests/unit/core/test_ctlsvc.cpp` | control socket: path derivation, request encoding, health/info/settings round trip, patch persistence, patch rejection, stale/duplicate socket handling, ignored `http` key (`STRICT_WARNINGS`) |
| `nine_dns_golden_tests` | `tests/unit/protocol/test_dns_golden.cpp` | DNS wire golden vectors (`tests/testdata/dns_golden.txt`) |
| `nine_dnssec_tests` | `tests/unit/protocol/test_dnssec.cpp` | DNSSEC denial corpus (`tests/testdata/dnssec_denial.txt`) |
| `nine_architecture_checks` | `tests/cmake/architecture/` | rejects missing or duplicate source registrations, forbidden links and forbidden leaf includes on fixture targets |
| `nine_server_boundary` | `tests/cmake/test_server_boundary.cmake` | exercises valid and invalid server and desktop includes in small source trees |
| `nine_server_roots` | `tests/cmake/check_server_roots.cmake` | checks the exported include roots and representative header locations |
| `nine_server_layering` | `tests/check_layering.cmake` | checks quoted includes in the actual server tree |
| `nine_fuzz_tests` | `tests/fuzz/fuzz_targets.cpp` | deterministic fuzz smoke (`-n 200` under CTest) over DNS wire, YAML/typed config and JSON parsers |
| `nine_integration_smoke` | `tests/integration/integration_smoke.py` | real `9ns` binary vs in-process fake upstream: config check, control socket (`health`, `info`, `settings get`, `settings patch-dns`), UDP+TCP forwarding, failed SIGHUP reloads, failed settings write rollback, TCP fallback, SIGTERM; loopback only |
| `nine_benchmark_harness_tests` | `tests/bench/test_*.py` | Python benchmark harness unit tests (measurement report validation, workload matching, golden/report helpers) |

Options: `-DNINE_BUILD_FUZZ_SMOKE=OFF` drops the fuzz suite;
`-DNINE_BUILD_INTEGRATION_TESTS=OFF` drops both the integration smoke test and
the benchmark harness tests (and the Python requirement). Benchmarks
(`-DNINE_BUILD_BENCHMARKS=ON` → `build/.../nine_bench_tests`, `-n
<multiplier>`) are deliberately **not** CTest tests.

## Test style

- Services are tested transport-neutrally with fakes where practical. The
  integration smoke test runs real loopback sockets against the built binary.
- Shared harness: `tests/support/ninetest.hpp`. Fixtures live in
  `tests/testdata/` (`dns_golden.txt`, `dnssec_denial.txt`) and
  `tests/corpus/` (`dns/`, `json/`).
- Suites that need the source tree get `NINE_SOURCE_DIR` defined by their
  CMake registration — follow that pattern instead of hardcoding paths.

## Sanitizers & analyzer (CI gates)

| Job | Preset / flags | Notes |
| --- | --- | --- |
| normal + analyzer | `gcc16-cxx26`, `-DNINE_ENABLE_GCC_ANALYZER=ON` | `-fanalyzer` diagnostics visible in build log |
| ASan+UBSan | `gcc16-cxx26-asan` | `-fsanitize=address,undefined -fno-sanitize-recover=all`; leaks fail the test |
| TSan | `gcc16-cxx26-tsan` | `-fsanitize=thread` |

Run the matching preset locally for changes touching memory, lifetimes or
concurrency:

```sh
cmake --preset gcc16-cxx26-asan && cmake --build --preset gcc16-cxx26-asan
ctest --preset gcc16-cxx26-asan --output-on-failure
```

## Fuzzing

`nine_fuzz_tests` runs the seeded/deterministic drivers in
`tests/fuzz/fuzz_targets.cpp` for the three remaining targets: `dns`, `config`
and `json`, for `-n` iterations. Keep crash inputs as regression fixtures in
the owning suite or as new seeds under `tests/corpus/<target>/`.

The same target functions also build as
[libFuzzer](https://llvm.org/docs/LibFuzzer.html) binaries, one per target
(`nine_fuzz_dns`, `nine_fuzz_config`, `nine_fuzz_json`), with Clang:

```sh
cmake -S . -B build-fuzz -G Ninja \
  -DCMAKE_CXX_COMPILER=clang++ -DNINE_BUILD_SERVER=ON -DNS9_BUILD_DESKTOP=OFF \
  -DNINE_FUZZ_LIBFUZZER=ON
cmake --build build-fuzz --target nine_fuzz_dns
./build-fuzz/nine_fuzz_dns tests/corpus/dns -max_total_time=60
```

Local builds link `-fsanitize=fuzzer,address`; pass
`-DNINE_FUZZ_ENGINE=<path>` (or set `LIB_FUZZING_ENGINE`) to link a prebuilt
engine instead. Each libFuzzer build also registers a 512-run smoke test per
target (`nine_fuzz_<target>_smoke`, label `fuzz`) against a writable copy of
its seed corpus.

The [ClusterFuzzLite workflow](../../.github/workflows/clusterfuzzlite.yml)
requests an ASan batch run every Monday at 07:00 UTC or on manual dispatch.
The workflow is separate from local CTest smoke tests. See
[OSS_FUZZ.md](OSS_FUZZ.md) for the missing integration files and the
requirements for an upstream submission.

## Coverage

Configure with `-DNINE_ENABLE_COVERAGE=ON` (adds `--coverage -O0 -g`
directory-wide) and render a report with [gcovr](https://gcovr.com/):

```sh
cmake --preset gcc16-cxx26 -DCMAKE_CXX_COMPILER=g++ -DNINE_ENABLE_COVERAGE=ON
cmake --build --preset gcc16-cxx26
ctest --preset gcc16-cxx26 --output-on-failure
gcovr --root . --object-directory build/gcc16-cxx26 \
  --exclude 'tests/.*' \
  --fail-under-line 50 \
  --xml-pretty coverage.xml --print-summary
```
