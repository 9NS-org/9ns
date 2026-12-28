# Development guide

## Toolchain (non-negotiable)

`cmake/ProjectOptions.cmake` enforces, at configure time:

- **Linux only** (`CMAKE_SYSTEM_NAME STREQUAL "Linux"`; Debian-based and
  Fedora-based targets ship as `.deb` and `.rpm`. No other OS is supported or
  planned — do not add portability stubs for one).
- **GNU compiler ≥ 16.2** (`CMAKE_CXX_COMPILER_ID STREQUAL "GNU"`);
  Clang is accepted only for libFuzzer builds (`-DNINE_FUZZ_LIBFUZZER=ON`),
  and any other compiler is rejected at configure time.
- **C++26**, extensions off, compile commands exported.
- **OpenSSL ≥ 3.5** (`cmake/Dependencies.cmake`), Python ≥ 3.8 for
  integration tests.

CI reference environment: container `gcc:16.2.0-trixie` on `ubuntu-24.04`
runners with `cmake ninja-build libssl-dev python3 pkg-config` installed
(`.github/workflows/linux.yml`). If your environment has an older GCC (e.g.
GCC 12) you will not get past configure — use the container image or a newer
toolchain; do not weaken the checks.

## Presets

`CMakePresets.json` (schema v6, Ninja):

| Configure preset | Build dir | Notes |
| --- | --- | --- |
| `gcc16-cxx26` | `build/gcc16-cxx26` | Release, `CMAKE_CXX_COMPILER=g++`, server-only |
| `gcc16-cxx26-debug` | `build/gcc16-cxx26-debug` | Debug |
| `gcc16-cxx26-asan` | `build/gcc16-cxx26-asan` | Debug + ASan/UBSan (`-fno-sanitize-recover=all`) |
| `gcc16-cxx26-tsan` | `build/gcc16-cxx26-tsan` | Debug + TSan |

```sh
cmake --preset gcc16-cxx26
cmake --build --preset gcc16-cxx26 --parallel 2   # ci_build.py wraps this in CI
ctest --preset gcc16-cxx26 --output-on-failure
```

CMake options:

| Option | Default | Meaning |
| --- | --- | --- |
| `NINE_BUILD_SERVER` | `OFF` (presets set `ON`) | build the Linux DNS server |
| `NS9_BUILD_DESKTOP` | `ON` (presets set `OFF`) | build the Qt desktop application; disable it for server-only builds |
| `NINE_VERSION` | `v<project version>` (from root `VERSION`) | version string embedded in binary/package |
| `NINE_CHANNEL` | `development` | release channel embedded in binary |
| `NINE_BUILD_BENCHMARKS` | `OFF` | build `nine_bench_tests` (not a CTest test) |
| `NINE_ENABLE_GCC_ANALYZER` | `OFF` | add `-fanalyzer` (CI normal job enables it) |
| `NINE_WARNINGS_AS_ERRORS` | `OFF` | fail the build on any warning in `src/` (CI enables it) |
| `NINE_BUILD_FUZZ_SMOKE` | `ON` | register `nine_fuzz_tests` |
| `NINE_FUZZ_LIBFUZZER` | `OFF` | build per-target libFuzzer binaries instead of the standalone driver (Clang only) |
| `NINE_FUZZ_ENGINE` | empty | libFuzzer engine archive to link fuzz targets against (else `$LIB_FUZZING_ENGINE`, else `-fsanitize=fuzzer`) |
| `NINE_ENABLE_COVERAGE` | `OFF` | build with `--coverage -O0 -g` for gcovr reports |
| `NINE_BUILD_INTEGRATION_TESTS` | `ON` | register `nine_integration_smoke` and `nine_benchmark_harness_tests` (needs Python 3) |
| `NINE_ENABLE_UNITY_BUILD` | `OFF` | compile production libraries in CMake unity batches |

## Where things live

The target graph is defined in `src/dnsserver/CMakeLists.txt` and enforced by
`cmake/ArchitectureChecks.cmake`:

- `nine_dns` (leaf): `src/dnsserver/dns/*.{cpp,hpp}` plus `core/{net,service}.hpp`
  and the standard library/OpenSSL. `nine_headers` publishes `src/dnsserver/`
  and `src/dnsserver/core/` in that order. Include by area, e.g.
  `config/schema.hpp` (see [`PUBLIC_HEADERS.md`](PUBLIC_HEADERS.md)).
- `nine_core`: `src/dnsserver/core/config/`,
  `src/dnsserver/core/net/dnsserve.cpp`,
  `src/dnsserver/core/service/{dnssvc,ctlsvc}.cpp`,
  `src/dnsserver/core/{json,log,version}.cpp` and
  `src/dnsserver/core/util/renameio.cpp`.
- `nine_server` (`src/dnsserver/app/main.cpp`) is the `9ns` executable.
- Tests register through `tests/CMakeLists.txt` and the shared
  `nine_add_test()` helper. Unit suites live under `tests/unit/{core,protocol}/`;
  optional fuzz, integration, and benchmark targets live in their own
  directories under `tests/`. CMake architecture checks live in `tests/cmake/`.

Every `.cpp` under `src/dnsserver/` must be registered exactly once; configure
fails when one is missing or duplicated.

## Code conventions

- Errors: `nine::Result<T>` (`std::expected<T, std::string>`). No throwing
  across subsystem boundaries. `Json::parse` throws `JsonError` internally;
  catch at API/config boundaries.
- Inject dependencies with `std::function` or small structs so unit tests need
  no sockets, processes or wall-clock.
- Logging: `Logger::with("component")`, `{key, value}` fields, discard logger by
  default in subsystem configs.
- Flags: `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` on libraries,
  `-fdiagnostics-color=always`. Test suites build with
  `-Wall -Wextra -Wpedantic` (`nine_test_warnings`) or the strict set
  (`STRICT_WARNINGS`).
- **clang-format** for `src/`: 2-space indent, 100 columns, sorted include
  blocks. CI checks with pinned clang-format 23.1.8.
- **No trailing whitespace** in `*.cpp *.hpp *.cmake *.md *.py *.txt *.yml
  *.yaml` — CI runs `scripts/check_whitespace.py` first.

## CLI and schema changes

- Flags live in `src/dnsserver/app/main.cpp` (`option_specs()`).
  Parse errors exit with code `2`.
- The `personal` subcommand client maps to `ctlsvc` operations in the same
  file (`personal_operation()` / `run_personal()`); update `docs/dnsserver/API.md`
  whenever operations or fields change.
- Schema bumps: update `kLastSchemaVersion` in
  `src/dnsserver/core/config/schema.hpp`, update `config/9ns.example.yaml`,
  `docs/dnsserver/CONFIGURATION.md`, and `CHANGELOG.md`.

## CI summary

`.github/workflows/linux.yml`, six jobs:

1. `linux-gcc-cxx26` — on `gcc:16.2.0-trixie`: whitespace check →
   clang-format check (pinned 23.1.8) → configure with
   `-DNINE_ENABLE_GCC_ANALYZER=ON -DNINE_WARNINGS_AS_ERRORS=ON` →
   `scripts/ci_build.py` → CTest → controlled end-to-end diagnostics artifact
   → `package` target + install smoke test (`9ns --version`, `--check-config`
   on the installed example and on `config/9ns.server.yaml`, tarball + sha256
   existence) → `.deb` build + extracted-contents smoke test.
2. `linux-coverage` — `--coverage` build, CTest, gcovr report with a line
   coverage floor (`--fail-under-line 50`).
3. `linux-clang-tidy` — pinned clang-tidy 23.1.8 on changed `src/**/*.cpp`
   using `.clang-tidy`.
4. `linux-asan` — ASan+UBSan preset, full CTest.
5. `linux-tsan` — TSan preset, full CTest.
6. `linux-rpm-fedora` — on `fedora:rawhide`: Release build → `.rpm` build
   (`cpack -G RPM`) + extracted-contents smoke test.

Local pre-push checklist: build (relevant preset) → affected CTest suites →
`python3 scripts/check_whitespace.py` → clang-format `src/` → docs updated →
`CHANGELOG.md` entry. For concurrency/memory changes, run ASan+TSan.
