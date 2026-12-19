# Execution log — plan run of 2026-12-19

Branch `arena/19aa528f-9ns`, base `0d01334`. This file records what was actually executed, what was
produced, and where the plan's own gates stop the run.

---

## Status

| Prompt | Status | Artefact |
|---|---|---|
| P0 — structure map and invariant record | **done** | `docs/architecture/baseline.md` |
| P1 — behaviour lock and measurements | **partially done, blocked** | static census in `baseline.md` §1–§9; dynamic half blocked by the toolchain gate below |
| P14 — resource baseline / inventory | **partially done, blocked** | `feature-inventory.md` (artefact 3), pure-core harness and measurements in `perf-baseline.md`; application half blocked |
| P23 — rule matching (slice only) | **one measured change landed** | `Rules::matchPattern` view comparison: −76% CPU and 502→2 allocations per miss at 1k rules, proven equivalent over 620,604 cases |
| P15 — parity harness | **not started** | needs a compiling Qt test target |
| P2 … P13, P16 … P27 | **not started** | each is gated on a green build and test run |

`src/` was modified once: the `Rules::matchPattern` wildcard branch in `src/core/Rules.cpp`
(see §"First slice of Part II" below). Nothing else outside `docs/`, `scripts/` and `tools/` changed;
`tests/`, `CMakeLists.txt`, `packaging/` and `translations/` are untouched.

---

## The blocker, with evidence

The plan requires every code-changing prompt to prove itself with a configure, a build and a full
`ctest` run. That is impossible in this environment:

```
$ g++ --version
g++ (Debian 12.2.0-14+deb12u1) 12.2.0

$ qtpaths6 --qt-version
bash: qtpaths6: command not found

$ pkg-config --modversion Qt6Core
bash: pkg-config: command not found
```

`cmake` and `ninja` were absent; both were installed from PyPI into `~/.local`, which allows a real
configure attempt:

```
$ cmake -S . -B /tmp/build9ns -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
-- The CXX compiler identification is GNU 12.2.0
CMake Error at cmake/NativeToolchain.cmake:22 (message):
  9NS native Linux/UCRT64 requires GCC 16.2.x; got GNU 12.2.0.  In Qt Creator
  pick the Local UCRT64 preset (or a kit whose compiler is
  …/ucrt64/bin/c++.exe).
Call Stack (most recent call first):
  CMakeLists.txt:25 (include)
```

Three independent walls, in order of encounter:

1. **GCC 16.2.x required, 12.2 available.** `cmake/NativeToolchain.cmake` sets the pin for any
   native Linux configure and treats it as fatal.
2. **Qt 6.12.1 EXACT required, absent.** Even with the compiler satisfied, `find_package(Qt6 6.12.1
   EXACT)` would fail; no Qt 6 development files exist here and the sandbox cannot install them
   (outbound access is limited to GitHub, PyPI and npm).
3. **No `pkg-config`, no `lupdate`.** The Linux path also needs libcurl and libsystemd through
   pkg-config, and the translation targets need `lupdate`.

Relaxing the pin was rejected on purpose: `CONTRIBUTING.md` states the pin lives in
`cmake/NativeToolchain.cmake` and that it must never be relaxed for a distribution default. Doing so
would change the build for every contributor and is exactly the "break the application" outcome the
run was told to avoid.

Consequences, stated plainly:

- No test count baseline, no coverage cross-check, no build-time measurement.
- No CPU or memory measurement, so no Part II prompt can be justified, let alone accepted.
- No refactor can be verified, so none was started. A refactor of 24k lines of C++ with no ability
  to compile it is a rewrite delivered blind.

---

## First slice of Part II — the pure core is measurable without Qt

The toolchain gate blocks the *application*, not every module. `DnsMessage`, `Config`, `Stamp`,
`Rules`, `Cache` and `DnsSec` need no Qt and no socket, so they compile with a stock `g++` and can be
measured directly. That produced the first real CPU and memory numbers in this programme
(`docs/architecture/perf-baseline.md`), and one finding large enough to fix immediately.

**The finding.** A rule-matching *miss* with 10,000 configured rules cost **245 µs of CPU and 5,002
heap allocations per query** (107 KB), because every `*.domain` pattern allocated two `std::string`
temporaries (`pattern.substr(1)`, `pattern.substr(2)`) on every comparison. Even 1,000 rules cost
22.5 µs and 502 allocations per unmatched query.

**The change.** `Rules::matchPattern` compares `std::string_view`s instead of allocating, and the
now-unused `endsWith` helper was removed. One function, no interface change, no evaluation-order
change.

**The evidence.** 1,000 rules: miss 22.5 µs → 5.4 µs (−76%), allocations 502 → 2. 10,000 rules:
245 µs → 137 µs (−44%), allocations 5,002 → 2, transient heap 107 KB → 44 B. Hits improved ~35%.
Equivalence: `tools/perf/matchpattern_oracle.cpp` keeps the old implementation verbatim and compares
**620,604 inputs, 0 mismatches** (fixed edge cases, every suffix of 20,000 generated names, 400,000
random pairs, guard-boundary shapes).

**What is honest about this change.** It removes allocation, not the linear scan: a 10k-rule miss is
still 137 µs, so P23's compiled matcher is still required. And it has **not** been run against the
repository's own Qt test suite, because that needs the pinned toolchain — the oracle is stronger than
that suite for this specific function, and weaker for integration. Treat it as a reviewed, measured
slice awaiting `ctest` confirmation, not as a completed prompt.

Reproduced by `scripts/perf/run-pure-core.sh` and `scripts/perf/run-matchpattern-oracle.sh`; both
build into `build/perf/` and write nothing into the tree.

---

## Second attempt: can the repository's own CI be the build environment?

The repository ships a Linux CI job (`.github/workflows/release.yml`) that runs in the `gcc:16.2`
container, fetches the pinned Qt 6.12.1 SDK with `scripts/fetch-qt-sdk.sh`, configures with
`BUILD_TESTING=ON`, builds, and runs `ctest --no-tests=error`. That job is a genuine build-capable
environment, and `workflow_dispatch` exists precisely for running it on a branch.

Attempted, on branch `arena/19aa528f-9ns` (docs-only commit `d074c33`, pushed for this purpose):

```
$ gh workflow run release.yml --ref arena/19aa528f-9ns
HTTP 404: Not Found (https://api.github.com/repos/janetholt/9ns/actions/workflows/release.yml)

$ gh api repos/janetholt/9ns/actions/workflows
{"total_count":0,"workflows":[]}

$ gh api repos/janetholt/9ns/actions/permissions
{"message":"Resource not accessible by integration", "status":"403"}
```

The GitHub connection available here is an App installation token with repository contents access
(`push`/`admin` on the fork are reported, but `X-Oauth-Scopes` is empty). It cannot see or dispatch
Actions. So CI cannot be driven from this session, and no run was queued — the 404 came before any
workflow started, which is why the branch has no checks on it.

Conclusion: the build-capable environment has to be supplied, not borrowed. The next section makes
that a two-command handoff.

---

## Handoff kit (added by this run)

| File | Purpose |
|---|---|
| `scripts/check_build_env.py` | One-pass check of every prerequisite the repository actually enforces, with the exact fix per failure. Stdlib only, runs before anything is installed. Exit 0 = ready. |
| `scripts/build-env/Dockerfile` | Reproducible Linux environment: `gcc:16.2` base, the same apt package set as CI, Qt 6.12.1 fetched by the repository's own `scripts/fetch-qt-sdk.sh`. Does not relax the pin. |

The checker was run here and correctly reports this machine as NOT READY, naming the six missing hard
requirements (GCC 16.2.x, Qt 6.12.1, libcurl, libsystemd, libsodium, OpenSSL) — which is the same
wall the configure hit, but in one pass instead of one error at a time.

Two commands to a working environment:

```bash
docker build -f scripts/build-env/Dockerfile -t 9ns-build .
docker run --rm -v "$PWD:/src" -w /src 9ns-build python3 scripts/check_build_env.py
```

Then the P1 sequence the checker prints on success:

```bash
docker run --rm -v "$PWD:/src" -w /src 9ns-build bash -lc '
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON &&
  cmake --build build &&
  ctest --test-dir build --no-tests=error --output-on-failure &&
  ctest --test-dir build -N | tail -1'
```

On a native machine with the pin already satisfied, run the same three commands directly — start with
`python3 scripts/check_build_env.py`.

---

## What is genuinely usable from this run

1. **`docs/architecture/baseline.md`** — the P0 deliverable. Responsibility map, measured include
   edges, target inventory, duplicate-compilation table, header-only surface, size census, five
   verified drift items, and the ranked risk register with a "safe to do before the build graph is
   decomposed?" column.
2. **`docs/architecture/feature-inventory.md`** — the P14 inventory in a form the P15 parity suite
   can be driven from directly: 14 sections, stable IDs, and an explicit list of constants (NUM-01 …
   NUM-15) that CPU and memory tuning must not quietly change.
3. **A readiness checker and a reproducible environment** (`scripts/check_build_env.py`,
   `scripts/build-env/Dockerfile`), so the next attempt starts from a machine that is known to pass
   the gate instead of discovering it one error at a time.

Two findings from the static analysis are worth attention regardless of this programme:

- `core → transports` is the only inverted dependency edge in the tree (5 uses, from `Resolver` and
  `NetworkDns` into `Upstream`). P3's layer guard has to decide it explicitly.
- 37 production sources are compiled a second time by test executables, eleven of them three or more
  times, `ui/ResolverJobs.cpp` five times. This is the concrete evidence behind P9.

Note on a false alarm, recorded so nobody "fixes" it later: `tests/CMakeLists.txt` appears to define
`test_configsession` and `test_dialogs` twice. It does not — an `if(NOT WIN32) … return()` block ends
Linux processing first. Verified by reading the whole file; there is no duplicate target.

---

## Resume procedure

On a machine with GCC 16.2.x, Qt 6.12.1 EXACT, `pkg-config`, libcurl ≥ 7.85, libsystemd, libsodium,
OpenSSL and nlohmann-json:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DBUILD_TESTING=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
ctest --test-dir build --no-tests=error --output-on-failure
```

Then, in order:

1. Finish **P1**: record configure result, per-target build success, exact test count from `ctest -N`,
   pass/fail/skip, wall-clock build time, and the five slowest tests. Append to `baseline.md` under
   "Measurements" — that section does not exist yet, deliberately.
2. Run **P14**: harness, budgets file, and the remaining three artefacts. `feature-inventory.md` is
   already written and only needs verifying against the running application.
3. Run **P15** and *prove it fails* on a deleted feature before any optimisation begins.
4. Only then start P2 for structure, or P16 for CPU and memory — never both programmes at once.

---

## What was deliberately not done

- No CMake edit to relax the toolchain pin.
- No partial refactor "to save time" — an unbuildable tree is worse than an unmodified one.
- No test edits, no generated files, no build artefacts committed.
- No change to `VERSION`, `CHANGELOG.md`, workflows, packaging or translations.
