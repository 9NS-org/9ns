# Execution log — plan run of 2026-12-19

Branch `arena/19aa528f-9ns`, base `0d01334`. This file records what was actually executed, what was
produced, and where the plan's own gates stop the run.

---

## Status

| Prompt | Status | Artefact |
|---|---|---|
| P0 — structure map and invariant record | **done** | `docs/architecture/baseline.md` |
| P1 — behaviour lock and measurements | **partially done, blocked** | static census in `baseline.md` §1–§9; dynamic half blocked by the toolchain gate below |
| P14 — resource baseline / inventory | **partially done, blocked** | `docs/architecture/feature-inventory.md` (artefact 3 of 4); harness blocked |
| P15 — parity harness | **not started** | needs a compiling Qt test target |
| P2 … P13, P16 … P27 | **not started** | each is gated on a green build and test run |

Nothing in `src/`, `tests/`, `CMakeLists.txt`, `packaging/` or `translations/` was modified.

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

## What is genuinely usable from this run

1. **`docs/architecture/baseline.md`** — the P0 deliverable. Responsibility map, measured include
   edges, target inventory, duplicate-compilation table, header-only surface, size census, five
   verified drift items, and the ranked risk register with a "safe to do before the build graph is
   decomposed?" column.
2. **`docs/architecture/feature-inventory.md`** — the P14 inventory in a form the P15 parity suite
   can be driven from directly: 14 sections, stable IDs, and an explicit list of constants (NUM-01 …
   NUM-15) that CPU and memory tuning must not quietly change.
3. **A proven submission checklist** for whoever runs P1 next: the three commands below are the
   exact ones that failed here, so a working environment reproduces the gate in under a minute.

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
