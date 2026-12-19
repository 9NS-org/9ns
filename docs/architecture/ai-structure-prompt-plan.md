# AI Prompt Plan — Structure, CPU and RAM (9NS)

This document contains **only prompts**. Each block is copy-paste ready for an AI coding agent
working in this repository. It contains no implementation code and no tutorial: the agent reads the
repository, produces the change, and proves it with the repository's own build and test loop.

The plan has two parts:

- **Part I (P0–P13) — structure.** Boundaries, build graph, headers, layers, tests, tooling.
- **Part II (P14–P27) — CPU and RAM reduction.** Idle CPU, per-query CPU, resident memory, worst
  case, with a feature-parity harness that fails the build if any feature disappears.

Part II assumes Part I's module boundaries and library targets exist. It is not a rewrite of the
resolver: it is a measured, revertible sequence in which every step must prove a CPU or memory gain,
prove feature parity, and may not trade correctness, DNSSEC decisions or wire compatibility for
speed. **No feature is removed or downgraded at any point, and no user-visible behaviour changes.**

The plan is ordered. Run one prompt per branch, merge it, then start the next. Prompts are
sequenced so that every later prompt is smaller and safer than it would be on its own.

**Execution status (2026-12-19).** P0 is complete — see `baseline.md`. P1 and P14 are partially
complete and blocked: this environment cannot satisfy the repository's own toolchain gate (GCC 16.2.x,
Qt 6.12.1 EXACT), so no build, test run or benchmark can happen here and no code-changing prompt may
start. `feature-inventory.md` (a P14 artefact) is written. Full evidence and the resume procedure are
in `execution-log.md`. A readiness checker (`scripts/check_build_env.py`) and a reproducible Linux
environment (`scripts/build-env/Dockerfile`) were added so the next attempt starts from a machine
known to pass the gate.

---

## 0. How to run this plan

**Rules of engagement**

1. One prompt = one branch = one mergeable change. Never run two prompts against overlapping
   directories at the same time.
2. Every prompt starts from the merge commit of the previous one. If a prompt fails its own
   "Done when" checks, revert the branch — do not patch forward.
3. Prepend the **Global Rules** block (section 1) to every prompt. It carries the invariants that
   keep a structure refactor from silently becoming a behaviour change.
4. Prompts P0, P1, P14 and P17 change no production behaviour. They exist to give the agent ground
   truth and to leave a measurable baseline behind.
5. Part II prompts use the **Performance Rules** block (section 4.1) instead of the Global Rules
   block. P15 — the feature-parity harness — must be merged before any Part II optimisation, because
   it is what proves no feature was traded away.
6. Each prompt carries a hard size cap. If the agent cannot meet the cap, it must stop and return
   a split proposal instead of proceeding (see the **Split** prompt in section 5).

**Phase map**

| Phase | Prompts | Purpose | Risk |
|---|---|---|---|
| 0 | P0, P1 | Ground truth and behaviour lock | none |
| 1 | P2, P3 | Build graph and dependency contract | low |
| 2 | P4, P5, P6 | Core, headers and transports | medium |
| 3 | P7, P8 | UI shell and dialog boundaries | medium |
| 4 | P9 | Test suite structure | low |
| 5 | P10, P11, P12 | Installer, tooling, docs | low |
| 5b | P13 | Audit, decisions, closing report | none |
| 6 | P14, P15 | Resource baseline, budgets, feature inventory, parity harness | none |
| 7 | P16, P17 | Idle CPU, memory census | low |
| 8 | P18, P19, P20 | Allocation-free path, zero-copy parsing, cache | medium |
| 9 | P21, P22, P23, P24 | Dispatch, observability, rule matching, transport buffers | high |
| 10 | P25, P26, P27 | Layout and shrink, codegen, gates | medium |

Parallel-safe pairs after Phase 1: P6 with P7, P10 with P11. Everything else is strictly serial.
In Part II, P14 and P15 gate everything: no optimisation starts before the harness is reproducible and
the parity suite fails on a deliberately deleted feature. After that, P16 and P17 may run in parallel,
and P23 and P24 may run alongside the P18–P22 chain.

---

## 1. Global Rules — prepend to every prompt

```text
REPOSITORY CONTEXT
Project: 9NS, a Qt6 / C++ desktop DNS client and resolver for Windows and Linux.
Branch: {{BRANCH}}. Base commit: {{BASE_SHA}}. Today's task is prompt {{ID}}: {{TITLE}}.

INVARIANTS — these must still be true when you finish
- No behaviour change. Same DNS wire behaviour, same routing and policy decisions, same
  configuration file schema and keys, same log line formats, same user-visible strings,
  same service names, install paths, command-line flags and environment variables.
- Same translation contexts and source strings. Do not touch translations/ or regen .ts files.
- Do not change VERSION, CHANGELOG.md, LICENSE, release workflows or packaging metadata.
- No new third-party dependency, no framework, no build-system replacement, no formatting-only
  churn, no renaming of user-visible identifiers, no version-control history rewriting.

WORKING METHOD
- Read before you write. Start by listing every file you will touch and every file that includes
  them. If a file you must touch has no test coverage, say so in your report before changing it.
- Prefer moves over rewrites. Every changed line must be explainable as a move, an include
  update, a build-graph edit, or a declaration split. Do not reimplement logic while moving it.
- Keep the change reviewable: same public seams in, same public seams out, mechanical in between.

VERIFICATION — you are not done until you have run this
- Configure with BUILD_TESTING=ON and the repository's pinned toolchain, then build every target
  that the host platform supports. On this host, state explicitly which targets you could not
  build and why.
- Run the full ctest suite. Report exact counts: tests before, tests after, pass/fail/skip.
- If a test fails, the refactor is wrong. Fix the refactor, never the assertion.

SIZE CAP
{{CAP}}. If you cannot finish inside the cap, stop and return a numbered split proposal with
file counts per step. Do not deliver a half-migrated tree.

REPORT — end your response with these headings
Moved / Renamed · Dependency direction changes · Build graph changes · Tests run and results ·
Intentionally not touched · Risks and follow-ups · Suggested next prompt
```

---

## 2. Baseline: what the agent will find

The prompts below assume these facts. They are given so the agent does not have to rediscover them,
and so a reviewer can tell whether the agent's report is grounded.

- ~129 C++ translation units and headers under `src/`, ~24k lines; ~35k lines including `tests/`.
- `src/core/` is a single flat directory mixing five responsibilities: the DNS wire codec
  (`DnsMessage`, `DnsSec`), resolver runtime (`Engine`, `Resolver`, `Cache`, `Pool`, `Rules`),
  network plumbing (`Proxy`, `ProxyProtocol`, `ForwardProxy`, `Net.h`, `SocketPlatform.h`),
  Windows platform code (`SystemDns`, `WindowsService*`, `NetworkDns*`), and configuration and
  security (`Config`, `ProtectedDirectory`, `RuntimeError`, `Text.h`).
- Three small libraries (`ns9_proxy_protocol`, `ns9_dns_wire`, `ns9_config`) are declared in the
  root `CMakeLists.txt`, while `ns9_engine` and the UI sources are declared in two divergent
  Windows/Linux branches of the same file.
- `tests/CMakeLists.txt` compiles production sources directly into individual test executables
  (~37 executables behind ~30 registered ctest tests, 32 link blocks) instead of linking a
  library, so the same code is built many times and the test tree does not mirror `src/`.
- Size outliers: `src/installer/setup.cpp` 2245, `src/ui/MainWindow.cpp` 1717,
  `src/core/Config.cpp` 767, `src/transports/OdohUpstream.cpp` 746, `src/core/ProxyProtocol.cpp` 740,
  `src/ui/PublicResolversDialog.cpp` 715, `src/core/SystemDns.cpp` 701,
  `src/web/PublicResolversLoader.cpp` 626, `src/core/ProtectedDirectory.h` 597 (header-only policy
  implementation), `tests/test_settingspages.cpp` 1617 / 76 KB.
- No project-wide namespace, no installed include tree, `src` is the implicit include root, and
  includes cross layers freely (`src/ui` includes `core/` 23 times).
- Documentation drift: `CONTRIBUTING.md` documents a checked-in `CMakePresets.json` and a
  `local-ucrt64` preset; no such file exists and `.gitignore` ignores it. `.gitignore` also
  contains a contradictory `packaging/` + `packaging*` + negation sequence.

**Hot-path facts assumed by Part II** (each verified, each to be re-confirmed by the agent before
it changes anything):

- The listener receives one datagram per `recv` into a shared buffer, copies it into a fresh
  `std::vector<uint8_t>`, then moves the job into a `std::deque` under a mutex with one condition
  variable notification per packet; four worker threads consume that queue.
- `Resolver::resolve` returns a byte vector by value, and builds a `ResolveEvent` carrying five
  `std::string`s and two byte vectors per query — both packet buffers are copied in — before the
  sink (a `std::function` guarded by a mutex) sees it.
- The cache is one global mutex over one `unordered_map` plus an insertion-order `std::deque` that
  stores a second copy of every key; eviction scans; keys are per-query concatenated strings.
- Parsing materialises a string per record name and a vector of records per message; the event path
  and the table model keep full packet copies per row for up to 5000 rows.
- Rules are matched by linear scan with string comparison, and `Rules::find` takes a defaulted
  `std::string` argument that is constructed per call.
- The forwarding proxy holds one `std::thread` per client behind a `shared_ptr` and a mutex, with a
  configured default of 128 clients.
- Idle CPU is spent in polling, not waiting: the Windows service sleeps and re-polls every 200 ms,
  and the footer metrics timer fires every second even when nothing is visible.
- The reply cache defaults to 4096 entries holding full reply packets plus a duplicated key per
  entry; the query log defaults to 5000 rows holding a full event — five strings and both packet
  buffers — per row.
- The receive queue is bounded at 256 jobs and a TCP job can carry a 64 KB message, so the queue's
  worst case, not its typical case, is what any new ring design must be measured against.
- Every log line takes a mutex, formats a timestamp with `strftime`, concatenates a string and
  flushes the file handle, on the calling thread.

---

## 3. The prompts

### P0 — Structure map and invariant record (read-only)

**Depends on:** none · **Risk:** none · **Cap:** one new file, zero source edits

```text
Produce a structure map of this repository before anyone moves anything. Change no source, no
build file, and no documentation other than the single report file named below.

Deliver exactly one file: docs/architecture/baseline.md, maximum 250 lines, containing:

1. Responsibility map. For every directory under src/, one line per file group: what it does, who
   includes it, and which target compiles it.
2. Dependency edges. A layer table of "A includes B" counts between src/core, src/transports,
   src/web, src/ui, src/linux, src/installer, and the root sources. Name every edge that points
   from a lower-level module to a higher-level one.
3. Target inventory. Every CMake target, the sources it compiles, its link dependencies, and
   which targets exist only on one platform.
4. Duplicate compilation. List every production source file that is compiled more than once across
   targets or test executables, with the count.
5. Orphans and dead ends. Headers with no translation unit, sources not referenced by any target,
   inline implementations living in headers, and files over 500 lines with a one-line
   responsibility statement each.
6. Drift list. Places where documentation or ignore rules contradict the tree. Verify each claim
   against the actual file before writing it down.
7. Risk register. Ten candidates for restructuring, each with: files affected, blast radius,
   test coverage that would catch a mistake, and whether it is safe to do before or only after
   the build graph is decomposed.

Do not propose a target architecture yet, and do not editorialise. Facts only, each one traceable
to a path. Close with a one-paragraph "what a reviewer should verify in this file".
```

**Done when:** `docs/architecture/baseline.md` exists, every claim names a path, and `git status`
shows no other change.

---

### P1 — Behaviour lock and measurement

**Depends on:** P0 · **Risk:** none · **Cap:** no production source edits

```text
Build a repeatable baseline measurement for this repository so later refactors can be judged
against numbers rather than impressions. Change no production source, no build logic, no test
expectations. If the test suite cannot run on this host as-is, report exactly why; do not "fix"
tests to make them run.

Deliver:

1. A baseline run. Configure with BUILD_TESTING=ON, build every target this host supports, run
   ctest, and record: configure result, per-target build success, test count, pass/fail/skip
   counts, total wall-clock build time, and the slowest five test executables.
2. Compile-cost hotspots. For the five most widely included headers under src/, report how many
   translation units include them, using the compile commands database if available.
3. Size census. Table of all files under src/ and tests/ over 400 lines with line counts, so the
   effect of later splits is measurable.
4. Coverage gaps. Cross-reference test executables to the sources they compile, and list the
   production files that no test executable compiles and no test exercises.
5. A short "how to re-measure" section: the exact command sequence a later prompt must repeat, so
   before/after numbers are comparable. Commands only, no prose tutorial.

Append the results to docs/architecture/baseline.md under a "Measurements" section; do not create
a second document. Commit nothing else.
```

**Done when:** the Measurements section holds concrete numbers that a later prompt can be compared
against.

---

### P2 — Decompose the build graph

**Depends on:** P1 · **Risk:** low · **Cap:** 12 files

```text
Restructure the CMake build so that targets own their sources, without changing any target's
behaviour, output name, compile definitions, or link set.

Current problem: the root CMakeLists.txt declares small libraries at the top, then repeats large
source lists in two divergent Windows/Linux branches, and hardcodes platform-specific files into
the application target.

Do this:

1. Create a CMakeLists.txt in each of src/core, src/transports, src/web, src/ui, src/linux and
   src/installer, each defining its own sources with target_sources or a local target, and add
   them with add_subdirectory. Keep the root file responsible for: project setup, toolchain and
   dependency discovery, options, packaging includes, and nothing else.
2. Remove duplicated source lists by deriving each platform branch from one shared list plus an
   explicit platform-only addition list. When you finish, no source path may appear twice in the
   configuration.
3. Make include directories and compile definitions properties of targets, not of directories, so
   a consumer cannot accumulate them by accident.
4. Keep every existing target name and every existing output artefact name, including the
   core-only mode and the test-only mode. The Windows and Linux targets must remain selectable
   exactly as before.
5. Do not rename, move, or merge source files in this prompt. This prompt is build graph only.

Done when: a clean configure and build succeed for every target this host supports; ctest counts
match P1 exactly; the generated compile commands contain no duplicate source compilation within a
single target; and the number of lines in the root CMakeLists.txt has dropped by at least half.
Report the before/after target graph and any place where you had to preserve an oddity on purpose.
```

**Done when (review):** target names, artefacts and test counts identical; duplicate compilation
gone; per-directory build files exist.

---

### P3 — Make the dependency contract explicit and enforced

**Depends on:** P2 · **Risk:** low · **Cap:** 10 files

```text
Turn the implicit include convention into an enforced contract.

Today src is a single include root, sources reach across layers freely, and nothing fails when a
forbidden edge is introduced.

Do this:

1. Write down the intended layer order, derived from what the code actually needs: wire codec and
   policy below resolver runtime, resolver runtime below transports, transports below the
   application shell. State it as an allowed-edge matrix in docs/architecture/layering.md, one
   short section, no tutorial.
2. Make the include root explicit and uniform: every internal include uses the same prefix scheme,
   no relative parent-directory includes, no includes that only resolve because src happens to be
   on the path by accident.
3. Add one automated check that fails when a forbidden edge appears, wired into the test suite so
   it runs with everything else. The check must be offline, deterministic, and must name the
   offending file and include in its failure message. Keep it small and dependency-free.
4. List every edge that is currently illegal under the new matrix, and either fix it in this
   prompt (if it is a one-line include change) or record it as a known violation with a target
   prompt from this plan. Do not silence violations by widening the matrix.
5. Do not move files in this prompt.

Done when: the check is part of the test run, the full suite still passes, the number of known
violations is written in the report, and a reviewer can add a bad include and watch the check fail.
```

**Done when (review):** the guard actually fails on a deliberately planted violation, then passes
again once removed.

---

### P4 — Split `src/core` by responsibility

**Depends on:** P2, P3 · **Risk:** medium · **Cap:** 40 files, no logic edits

```text
Split the flat src/core directory into modules that match the responsibilities identified in
docs/architecture/baseline.md. This is a move-and-rewire prompt: no function bodies change except
for include lines and namespace-free renaming of paths.

Start with a mapping table in your response, before touching files, with a justification per row:

- wire-level DNS encoding and validation
- resolver runtime: engine, resolver, cache, pool, rule evaluation, policy guard
- network plumbing: proxy, proxy protocol, forward proxy, socket and platform seams
- platform code: adapter/system DNS, Windows service, network change monitoring
- configuration and security: config load/validate, protected-directory policy, runtime errors
- shared primitives: small header-only helpers that more than one module needs

Rules for the move:

1. Use file moves, not copies. Preserve file names so blame and history stay readable.
2. Keep every public declaration's meaning. Update includes centrally: after the move, no source
   outside the moved set should need more than an include-path edit.
3. Platform-specific code must end up behind a directory or target boundary that makes "this does
   not build on the other platform" obvious at a glance.
4. Do not split oversized files yet, and do not touch tests in this prompt. Tests will be updated
   only as far as the build requires.
5. Keep the layer guard from the previous prompt green; report every edge you had to add.

Done when: the tree shows one responsibility per directory, the guard passes, the full suite
passes with counts matching P1, and a reviewer can predict where new code belongs without asking.
```

**Done when (review):** no file remains in a catch-all directory; platform boundaries visible;
guard and suite green.

---

### P5 — Header hygiene and physical decoupling

**Depends on:** P4 · **Risk:** medium · **Cap:** 15 files

```text
Reduce compile-time coupling and stop headers from carrying implementation.

Targets, in priority order:

1. The header-only policy implementation (src/core/ProtectedDirectory.h, ~600 lines of inline
   policy functions). Move the implementations into a translation unit, leave only declarations
   and the smallest necessary inline surface, and keep the offline-testability property it
   currently guarantees.
2. The most widely included headers (Engine, Resolver, Proxy, Cache, Pool). Replace heavy includes
   with forward declarations where the type is only used by reference or pointer, and move
   members behind an opaque implementation pointer only where it removes a real include chain —
   justify each one, and do not do it where it would change destructor or copy semantics.
3. Platform headers. Ensure Win32 and POSIX headers appear only in platform translation units and
   never travel through a header that the UI includes. Measure the number of translation units
   that see the platform SDK before and after.
4. Uniform header hygiene: one include guard convention, includes ordered by standard library then
   project, no header depending on an include order.

Do not change any public API signature, class layout that is exposed to tests, or behaviour.
Measure before and after: translation units per hot header, total include edges, and clean-build
wall-clock time on this host. Report all three.
```

**Done when (review):** no header contains a substantial function body; platform SDK reach is
reduced and quantified; build time comparison is reported; suite green.

---

### P6 — Normalise the transport layer

**Depends on:** P4 · **Risk:** medium · **Cap:** 12 files

```text
Make the upstream transports a uniform family behind one interface.

Current state: six protocol implementations plus ping, ping-adjacent and tunnel helpers live
side by side, with one implementation nearly 750 lines, and the shape of a transport is inferred
by reading one of them.

Do this:

1. Describe, in one page in your response, the contract every transport actually implements:
   construction inputs, lifecycle, request/response path, error surface, cancellation, and
   diagnostics ownership. Derive it from the existing code; do not invent a cleaner contract.
2. Make that contract a named interface with one implementation per protocol, and make the
   factory or selection point single and explicit.
3. Split the oversized implementation into cohesive units (for example: fetch/transport,
   message construction, response validation, cryptographic or stamp handling) without changing
   any observable behaviour or error text.
4. Move helpers that are not transports out of the transport directory, and transport-specific
   headers that leak into the UI back behind the interface.
5. Keep the existing transport tests untouched and passing. Do not add tests in this prompt; if a
   behaviour is untested, record it in the report as risk instead of silently changing it.

Done when: every protocol is selectable through the same path, no transport header is included by
UI code, the largest transport file is under 400 lines, and the suite passes with P1 counts.
```

**Done when (review):** one selection point, uniform contract, no oversized transport file, green.

---

### P7 — Decompose the main window shell

**Depends on:** P4, P5 · **Risk:** medium · **Cap:** 12 files

```text
Split the application shell (src/ui/MainWindow.cpp, ~1700 lines) into a thin window plus focused
collaborators, without changing any user-visible behaviour, layout, ordering, shortcuts, or
dialog flow.

Do this:

1. Inventory what the file currently owns: page construction, navigation and selection state,
   tray and window lifecycle, service control, status and metrics presentation, query log wiring,
   file and config operations, and any platform-specific branches. Give counts of methods and
   lines per responsibility in your response.
2. Extract the non-view responsibilities into collaborators with narrow interfaces: one for
   system-service operations, one for tray and window lifecycle, one for status presentation, and
   one for configuration save/load orchestration. Keep configuration mutation going through the
   existing GUI-owned configuration session; do not create a second mutation path.
3. Leave the window responsible for: building pages, wiring signals, and forwarding user intent.
   It must not call platform APIs, spawn processes, or format log or status text itself.
4. Keep pages owning their own dialogs. If a dialog launch currently lives in the window, move
   the launch to the page it belongs to.
5. Touch no translation source strings. If a string must move to another file, keep its context
   and text byte-identical and verify the translation extraction still resolves it.

Done when: the window file is under 500 lines, no behaviour or focus-order change is observable in
the existing UI tests, the suite passes with P1 counts, and each extracted collaborator is
independently constructible in a test.
```

**Done when (review):** window under 500 lines; no platform API calls in it; UI tests green with
identical counts.

---

### P8 — Dialog, model and service boundaries in the UI

**Depends on:** P7 · **Risk:** medium · **Cap:** 20 files

```text
Finish the UI layer's internal structure.

Do this:

1. Group the UI directory by role rather than by accident: shell and navigation, pages, dialogs,
   models and proxies, reusable widgets, theming and localisation. Move files accordingly; keep
   names.
2. The public-resolver feature currently spans a network loader, a dialog of ~700 lines, a
   production adapter, an importer and a page entry point. Separate fetch, parse, selection model
   and view so the dialog contains no network or parsing logic, and the loader has no Qt widget
   dependency.
3. Make every dialog take its inputs through a narrow structure or interface instead of reaching
   into shared mutable state, wherever that can be done without changing behaviour.
4. Do not change any widget text, tab order, validation message, or file format.
5. Do not add features, options, or settings.

Done when: no dialog file exceeds 400 lines except where you justify a single screen that cannot
be split, no UI file performs network or file parsing, and the UI test executables pass with the
same counts as P1.
```

**Done when (review):** role-based grouping; loader has no widget dependency; dialog size cap
respected or justified.

---

### P9 — Restructure the test suite

**Depends on:** P4, P8 · **Risk:** low · **Cap:** 25 files

```text
Bring the test tree in line with the source tree and stop rebuilding production code per test.

Do this:

1. Mirror the source layout under tests/ (core, transports, web, ui, platform, installer, tools),
   moving test files without renaming test cases.
2. Replace per-executable compilation of production sources with links to the corresponding
   library targets. Where a test deliberately supplies a stub instead of a real symbol, keep that
   seam and document it in the test file's header comment. The duplicate-compilation list from
   docs/architecture/baseline.md is the work list; after this prompt, no production source should
   be compiled by more than one test executable.
3. Split the largest test files by behaviour, not by line count, so one failing area does not drag
   a 1600-line file with it. Keep every assertion; the total test count must not drop, and every
   old test name must map to a new one in a table in your report.
4. Hoist shared fixtures into one fixture library instead of copy-pasted headers.
5. Preserve the offline guarantee: no test may touch the network, real adapters, the registry, a
   real service, or the user profile. State how you verified this.
6. Keep ctest test names stable, or provide the mapping so CI and any external runner keep
   working.

Done when: test targets link libraries instead of compiling sources, the test count is unchanged
or higher, the suite runs in less wall-clock time than P1, and the offline guarantee is explicitly
verified.
```

**Done when (review):** no duplicate compilation, count preserved, runtime improved, mapping table
present.

---

### P10 — Installer, driver and packaging boundaries

**Depends on:** P2 · **Risk:** low · **Cap:** 10 files

```text
Give the elevated installer and the packaging scripts the same internal discipline as the app,
without changing any installation behaviour.

Do this:

1. Split the single installer translation unit (~2200 lines) into cohesive units: page and flow
   definitions, filesystem and registry operations, security and elevation checks, and the entry
   point. Keep the executable's behaviour, arguments, exit codes, and messages byte-identical.
2. Separate installer policy and validation logic from Win32 side effects so the policy part is
   unit-testable offline, matching the pattern already used for protected-directory policy.
3. Review packaging inputs for duplication between the CMake packaging include, the Windows
   installer definitions, the Linux unit and script files, and the version-checking scripts. Make
   one source of truth for version numbers and installed paths, and derive the rest.
4. Do not add installer features, change installed layout, change service definitions, or alter
   upgrade or repair semantics.

Done when: no installer file exceeds 600 lines, policy logic is separated and covered by existing
tests, version and path literals exist in exactly one place, and the packaging script tests still
pass.
```

**Done when (review):** installer split, single source of truth for versions/paths, tests green.

---

### P11 — Consolidate scripts and repository hygiene

**Depends on:** P2 · **Risk:** low · **Cap:** 15 files

```text
Consolidate the repository's scripts and fix the hygiene defects recorded in
docs/architecture/baseline.md.

Do this:

1. Inventory every script under scripts/ and tests/. Identify duplicated helpers, duplicated path
   and version logic, and inconsistent entry points (argument style, exit codes, output format).
2. Consolidate them into one tools package with one shared module for repository paths, version
   parsing, subprocess execution and reporting, and a single documented entry point per task.
   Keep every existing invocation working: if a workflow or a document calls a script by path,
   either keep that path working or update every caller in the same change.
3. Make every tool fail loudly: non-zero exit on error, no silent fallbacks, no writes outside the
   build directory or an explicit temporary directory.
4. Fix the ignore-rule defects and the documentation drift listed in the baseline report. For the
   presets file that is documented but ignored and absent, choose one: ship a minimal preset set
   that matches the documented workflow, or correct the documentation. State the decision and why.
5. Add one aggregate check the maintainer can run to validate the repository offline: translation
   validation, version consistency, and script syntax. Wire it where the existing checks run.

Done when: no task is implemented twice, every documented command still works, the aggregate check
runs green, and `git status` after a full build shows no tracked-file changes.
```

**Done when (review):** single tool entry points; documented commands verified; aggregate check
green; clean tree after build.

---

### P12 — Documentation and translation structure

**Depends on:** P11 · **Risk:** low · **Cap:** 35 files

```text
Put the documentation and the 13 locale trees under a structure that can be kept in sync
mechanically.

Do this:

1. Establish English as the single source of truth per document family (readme, features,
   install), with locale files as derived artefacts of identical section structure.
2. Make the structural contract explicit and checkable: same heading order, same anchors, same
   link targets, same command blocks across locales. Add one offline check that reports missing
   sections, broken relative links and stale cross-references, and wire it into the aggregate
   repository check.
3. Update the contributor documentation so that every build, test and packaging command it states
   is one you actually ran in this session. Delete or correct anything unverifiable. Do not
   rewrite the documents' content or tone elsewhere, and do not translate or retranslate any
   text.
4. Link the architecture notes produced by this plan from the contributor documentation, so a new
   contributor finds the layer contract without searching.

Done when: the structure check passes for all 13 locales, every command in the contributor
documentation was executed successfully, and no translated sentence changed.
```

**Done when (review):** structure check green, commands verified, translations untouched.

---

### P13 — Closing audit and decision record

**Depends on:** all previous · **Risk:** none · **Cap:** documentation only

```text
Close the restructuring programme with evidence, not with adjectives.

Do this:

1. Re-run the exact measurement sequence from P1 and produce a before/after table: files over 400
   lines, largest file per layer, duplicate compilations, known layering violations, translation
   units per hot header, clean-build wall-clock time, test count, test wall-clock time, count of
   build files, and lines in the root build file. Mark every number as measured or estimated.
2. Write short decision records in docs/architecture/decisions/ for the choices that will be
   questioned later: layer order and its allowed edges, module boundaries, the transport
   interface, the UI collaborator split, the test linking strategy, and the tooling entry points.
   Each record: context, decision, alternatives rejected, consequences, and what would make us
   revisit it. No more than one page each.
3. Audit for regressions this plan could have introduced: unintended behaviour differences,
   translation contexts lost, build flags dropped on one platform, tests weakened or skipped, new
   warnings. Report findings as a fix list with severity, and fix nothing in this prompt.
4. Write the "do not do next" list: restructuring ideas that look attractive but are not worth
   their risk at the current size, with the reason.
5. Close with a one-page handover: what a new maintainer must read first, in order.

Done when: the before/after table is complete and honest, every number is traceable to a command
or a path, and the fix list is specific enough to become the next branch.
```

---

## 4. Part II — CPU and RAM reduction programme (P14–P27)

Part II exists because this is a hot-path server that also sits on a user's desktop: it must answer
queries with as little CPU as possible, and it must hold as little memory as possible while idle and
while running for days. The current code pays for both at nearly every step — per-query allocation
and copying, a global cache lock, polling loops, per-line log flushes, and a query log that keeps
full packet copies per row.

Two things are explicitly **not** on the table: **removing features** and **changing behaviour**.
Every prompt below must prove feature parity, not merely "tests pass". Sequence: measure, guard
parity, then cut CPU, then cut RAM, then gate it so it stays cut.

### 4.1 Objective and resource contract

State this to the agent before any Part II work. It is the definition of success.

```text
OBJECTIVE
Reduce CPU consumption (idle, per query, and at saturation) and resident memory (idle, steady state,
worst case) of 9NS. Do not remove, hide, simplify, downgrade or defer any feature. Do not change any
observable behaviour.

FEATURES THAT MUST SURVIVE EVERY PROMPT — removing any one of these is an automatic rejection
- Every transport: plain DNS, DoH, DoH3, DoT, DNSCrypt, ODoH, DoQ, plus the SOCKS/HTTP upstream
  proxy path and the inbound forwarding proxy.
- Every configuration key, with identical parse, validation, defaults, omission rules and
  round-trip output. No key may become optional, ignored, or normalized differently.
- Every rule action (process, block, bypass, local), every block mode (nxdomain, null_ip, refused,
  drop), every DNSSEC mode (default, force, ignore), query-type filtering, hosts files, wildcards
  and the protected default rule.
- Every EDNS feature: payload size, client subnet, NSID, cookies, arbitrary options.
- Every UI surface: pages, dialogs, columns, filters, sorting, shortcuts, tray behaviour, wizard,
  public-resolver import, query details, system log, themes, all 13 translations.
- Every log line, level and field, and the query-log retention count.
- Cache behaviour: minimum and maximum TTL overrides, negative caching, provenance, flush.
- Service and installer operations: install, uninstall, start, stop, autostart, repair, reset,
  data-folder access, unattended options, exit codes.
- Command-line switches, environment variables, file locations and on-disk formats.

RESOURCE TARGETS — provisional, calibrated and frozen by P14, then enforced by P27
- Idle CPU with the window open and zero queries: at or below the calibrated baseline's 25%.
- Idle CPU of the background service with a client connected and zero queries: halved against
  baseline, and never a busy wakeup loop.
- Cache-hit query CPU, single worker: at or below 40% of baseline.
- Upstream-resolved query CPU: at or below 60% of baseline, excluding network wait.
- Saturated throughput with four workers: at least double baseline.
- Resident memory idle: at or below baseline, and at or below the calibrated budget in megabytes.
- Memory growth over 100k queries: bounded, and no growth over a 24-hour soak beyond the calibrated
  noise band.
- Query log at full retention (5000 rows): at or below 25% of baseline footprint.
- Reply cache at its configured maximum: at or below baseline, with no per-shard over-reservation.

NON-NEGOTIABLE ENGINEERING RULES
- Correctness first: identical wire bytes, identical rcode, identical policy outcome, identical
  TTLs, identical DNSSEC verdicts, identical text.
- No query loss, duplication, reordering per client, or cross-client reply.
- No data race, no lock inversion, no lifetime bug. Views and spans carry a written lifetime rule.
- No undefined behaviour: alignment, aliasing, bounds, overflow, initialization.
- Both platforms build and pass, with the pinned toolchains and warnings intact.
- No new dependency, no framework, no machine-specific instruction selection in shipped binaries,
  no unguarded compiler extension without a scalar fallback.
- Memory must be bounded and stated: worst case per structure, and the arithmetic that produces it.
- Prefer paying at configuration time over query time; prefer lazy allocation over preallocation
  unless the CPU measurement justifies the resident cost, and cap either way.

MEASUREMENT IS THE ACCEPTANCE CRITERION
Every prompt starts and ends with the P14 harness plus the P15 parity suite. Report CPU and memory
before and after, with dispersion, the feature-parity result, sanitizer results, and a revert
recommendation. A gain inside noise is not a gain. A gain bought by removing a feature is a defect.
```

### 4.2 Sequence

```text
P14 baseline and feature inventory  ->  P15 parity harness  ->  P16 idle CPU, P17 memory census
  ->  P18 allocation-free query path  ->  P19 zero-copy parsing  ->  P20 cache
  ->  P21 dispatch  ->  P22 observability  ->  P23 rule matching  ->  P24 transport buffers
  ->  P25 layout and shrink policy  ->  P26 codegen  ->  P27 gates
```

P16 and P17 may run in parallel. P23 and P24 may run in parallel with the P18–P22 chain once P15 is
merged. Nothing in Part II starts before P14 and P15 are merged and green.

---

### P14 — Resource baseline, budgets and feature inventory

**Depends on:** P2, P9 · **Risk:** none to production code · **Cap:** harness, budgets and docs only

```text
Build the measuring instrument and the feature list before touching any hot path. Production changes
are limited to instrumentation that is removed by a compile flag; behaviour must not change.

Deliver four artefacts.

1. docs/architecture/perf-baseline.md — measured CPU and memory, offline and deterministic:
   a. Idle CPU: application with the window open at zero queries, and the daemon with one connected
      idle client. Report percent of one core over a 10-minute window, plus wakeups per second and
      voluntary context switches, because a sleeping poll loop hides cost that shows up on battery.
   b. Query CPU, measured separately: cache hit, rule-blocked, local answer, and upstream-resolved
      against a fake loopback peer that answers instantly. Report microseconds of CPU per query,
      not wall clock, for single-worker and four-worker runs.
   c. Load shapes: single query, 100-query burst, 1000-query burst, saturated. p50, p90, p99, p999
      latency and throughput at saturation.
   d. Memory: resident and private bytes after start, after 10k, 100k and 1M queries; footprint of a
      full 5000-row query log; footprint of the reply cache at 4096 entries with 512-byte and
      4096-byte replies; footprint with 128 idle forwarding-proxy clients.
   e. Growth: 24-hour soak at a slow query rate, with a fitted growth line so a leak is
      distinguishable from fragmentation.
2. budgets.json (or the repository's equivalent) — every number above as a budget with its tolerance
   and the command that produced it. Provisional targets from the Objective section become concrete
   here.
3. docs/architecture/feature-inventory.md — the complete, enumerated list of features that must
   survive: config keys with defaults and validation rules, transports and their options, rule
   actions and modes, EDNS options, UI pages/dialogs/columns/actions/shortcuts, log levels and line
   shapes, CLI switches, service and installer operations, on-disk formats, and the 13 translation
   catalogs. Derive it from the code and configuration, not from the README.
4. A one-page "how to re-measure" sequence, commands only, so every later prompt is comparable.

Harness constraints: no root, no real adapters, no services, no registry, no network beyond
loopback, and it must not run in the default offline suite. Put it behind an opt-in build option with
a quick smoke mode for CI.

Done when: two consecutive runs agree within 5% on headline numbers, the budgets file is committed,
and the inventory names every user-visible feature with the file that implements it.
```

---

### P15 — Feature-parity harness: prove nothing was removed

**Depends on:** P14 · **Risk:** low · **Cap:** tests only

```text
Create a guard that fails the build when a feature silently disappears. This is the safety net for
every CPU and memory change that follows; it must exist before the first optimisation lands.

Build it from docs/architecture/feature-inventory.md:

1. Configuration parity: every documented key round-trips through load and save, is validated with
   the same error text, and keeps its default and its omission rule. Assert the exact key set, so a
   key that stops being read fails the test.
2. Transport parity: every transport type can be constructed from configuration and completes one
   exchange against a fake loopback peer, including the proxy-tunnelled variant, with the same
   timeout and error surfaces.
3. Policy parity: every rule action, block mode, DNSSEC mode, query-type filter, wildcard form and
   the protected default rule produce their documented verdict over a table of cases.
4. Wire parity: a corpus of queries and replies round-trips to identical bytes; TTL rewrite, EDNS
   echo and negative caching produce identical output.
5. UI surface parity: every page, dialog, table column, action and shortcut named in the inventory
   exists and is reachable; column count, labels and sort roles are asserted, not eyeballed.
6. Log parity: every level and every line shape the inventory lists is still emitted with the same
   fields in the same order.
7. Translation parity: all 13 catalogs load and resolve a sample of their strings.
8. Service and installer parity: the operations enumerated in the inventory still exist, with their
   arguments and exit codes.

Keep every assertion data-driven from one inventory file, so adding a feature later means adding one
row. Runs offline, in the normal suite, fast enough for every commit.

Done when: the suite passes on the current tree, and deliberately deleting one feature (a config key,
a column, a rule action) makes it fail with a message naming that feature. Record that demonstration
in your report, then restore it.
```

---

### P16 — Idle and steady-state CPU

**Depends on:** P15 · **Risk:** medium · **Cap:** 12 files

```text
Reduce CPU when no queries are flowing. On a desktop application this is often the largest real-world
saving, and it is invisible to query benchmarks.

Confirm and then fix, one at a time, measuring each:

1. Polling loops. The Windows service wakes every 200 ms to poll state; the forwarding proxy and the
   listener use select with timeouts; the policy guard sleeps to retry. For each: measure wakeups per
   second at idle, then replace polling with an event-driven wait where an equivalent exists, or an
   adaptive interval with backoff where it does not. Responsiveness is a feature: prove with a test
   that control latency (start, stop, status change) does not regress beyond the inventory's stated
   bound.
2. Periodic timers. The footer metrics timer fires every second regardless of whether anyone can see
   the result. Keep the visible cadence identical when the surface is visible; when the window is
   minimised, hidden or on another page whose metrics are not shown, stop computing what nobody sees.
   State the exact rule you implement and prove the visible behaviour is unchanged.
3. Wakeup hygiene. After the change, at idle the process must spend its time blocked, not waking and
   finding nothing. Report wakeups per second, context switches per second and CPU per hour.
4. Per-line work that need not happen per line: timestamp formatting, string concatenation, mutex
   contention and a flush of the log file on every single line. Batch the flush with a bounded delay
   and a stated durability trade-off, or keep the flush and say why it must stay. Do not change log
   content, ordering, rotation thresholds or levels.
5. Redraw and repaint: avoid model resets or full-table invalidations where a range update is
   equivalent; a hidden page must not repaint.

Done when: idle CPU and wakeups per second meet the calibrated budgets, control latency is unchanged
within its stated bound, the parity suite passes, and every removed timer or poll has a test or a
measurement that proves the behaviour it used to provide is still provided.
```

---

### P17 — Memory census and per-structure budget

**Depends on:** P14 · **Risk:** low · **Cap:** analysis plus small fixes

```text
Produce a complete account of where the memory goes, and fix only the items the account proves are
wasteful. This is the memory counterpart of P14 and the input to P22 and P25.

Deliver a table, per structure and per subsystem, with: element size, alignment, padding waste,
count at steady state, count at worst case, and the arithmetic for the total. Cover at minimum:

- The 5000-row query log: the full event per row with five strings and two packet buffers, plus its
  date/time and deque overhead. Give the measured footprint at 5000 rows with realistic and with
  maximum-size replies.
- The reply cache at its configured maximum: response bytes, key duplication in two containers, node
  overhead, and container growth policy.
- Receive buffers, job slots, the queue and its worst case, per-worker state, and the arenas any new
  design would need. Include the arithmetic for the current queue bound with maximum-size TCP
  messages, because that is the number a careless ring design will blow up.
- The forwarding proxy with 128 clients: per-client thread stack reservation and commit, buffers,
  shared control block.
- Threads: stacks reserved versus committed for the listener, four workers and the UI.
- Qt: translation catalog, icon resources, stylesheet and font caches, and the cost of the widget
  tree per page.
- Logger and its rotation buffers.

Then: rank the top five by avoidable bytes, distinguish "waste" (duplication, over-reservation,
retained payload nobody reads) from "cost" (payload a feature genuinely needs), and for each waste
item state the smallest change that fixes it without removing the feature. Fix nothing that would
require a behaviour change; anything that would, gets written down as a proposal instead.

Done when: the census totals agree with the measured resident set within a stated margin, the top
five are ranked with concrete fixes, and the waste items are small enough to become P22 and P25.
```

---

### P18 — Allocation-free query path

**Depends on:** P15, P17 · **Risk:** medium · **Cap:** 15 files

```text
Remove avoidable dynamic allocation and copying from the per-query path. CPU and transient memory
both improve here, and the transient memory must stay bounded.

Observed shapes to confirm: each datagram is copied into a fresh vector, moved into a job, then moved
into a queue node; the event record carries five separately allocated strings plus two packet copies
per query; the cache key is a concatenated string per query; the client address is formatted per
query; upstream, pool and rule lookups hash a target string per query.

Do this:

1. One per-query scratch arena, owned by the job, released exactly once. All transient parse results,
   keys, formatted addresses and detail records come from it.
2. Size the arena by job kind, not by the global maximum: a UDP job needs the UDP bound, a TCP job the
   TCP bound. State the worst-case transient total as slots times capacity, compare it against the
   P17 budget, and if it does not fit, shrink the slot count or recycle buffers — do not quietly
   reserve 64 KB per slot for 256 slots.
3. Make the job a move-only, fixed-size value with no dynamic container.
4. Split the event into a compact always-populated core (identifiers, enums, timings, sizes — no
   strings, no payloads) and an optional detail blob materialised only when a consumer asks. No
   subscriber, no detail: no allocation. With details enabled, output must be identical.
5. Intern names at configuration time and pass indices or handles along the query path, so no
   per-query string hashing is needed to find an upstream, pool or rule.

Lifetime: write the table of every borrowed view, what owns it, and how long it lives. The arena must
not be reachable after the reply is sent.

Done when: a cache-hit query performs at most one allocation, an upstream query allocates at least
80% less than P14, transient memory per slot is inside the P17 budget, p99 latency is unchanged or
better, the parity suite passes, and ASan, UBSan and TSan are clean.
```

---

### P19 — Zero-copy wire parsing

**Depends on:** P18 · **Risk:** medium-high · **Cap:** 12 files

```text
Turn the DNS wire parser into a non-owning view parser, cutting both CPU and per-query allocation,
without changing a single byte of wire behaviour.

Do this:

1. View types over a caller-owned packet: header, question, records as offsets. One sentence of
   lifetime rule at each type: valid while the packet is alive and unmodified.
2. No string per record name on the hot path. The question name must be comparable in place,
   case-insensitively, label by label, with compression-pointer protection preserved.
3. Materialise only where a feature needs it: the detailed query view, cache-key construction, and
   formatted record data. Those paths may allocate, from the arena.
4. No per-record dynamic allocation on any path; records come from arena-backed storage.
5. Prove equivalence with a differential oracle: keep today's parser compiled into a test-only target
   and compare old against new over captured and generated packets — truncated, compressed, looping,
   oversized labels, EDNS edge cases, and a fuzz corpus. Divergence is a bug in the new code.

Safety: no unaligned access, no read past the end, no overflowable pointer arithmetic. Case folding
may go word-at-a-time or vectorised only behind a measured, guarded branch with an identical scalar
fallback, and the scalar path stays the reference.

Done when: parsing a 512-byte reply allocates nothing outside the arena, the differential test passes
over at least ten thousand packets, parse CPU per query drops measurably, and the parity suite plus
sanitizers are green.
```

---

### P20 — Reply cache: CPU under contention and bytes held

**Depends on:** P18 · **Risk:** medium-high · **Cap:** 8 files

```text
Rebuild the reply cache so it costs less CPU per lookup and holds fewer bytes per entry, with
identical semantics.

Current shape to confirm: one global mutex over one hash map, an insertion-order deque holding a
second copy of every key, scan-based eviction, no memory cap beyond entry count.

Do this:

1. Shard by key hash, one lock per shard, with a shard count chosen by measurement. Divide capacity
   deterministically so the configured maximum still holds globally, and do not over-reserve: the
   configured entry count is a hard cap, not a promise to allocate that much at startup. Measure the
   resident cost of any reservation you do keep and reject it if it exceeds the P17 budget.
2. Store each key once, owned in place, with the index pointing at the owned copy. No duplicated key
   strings anywhere.
3. Maintain an expiry index or intrusive list so insertion and eviction are constant or logarithmic
   instead of a scan. Preserve the existing eviction order semantics; proposing least-recently-used is
   fine, changing it in this prompt is not.
4. Bound the bytes, not just the count: cap the stored reply size per entry as today, and account for
   key, node and container overhead in the documented worst case.
5. Make the hit path one counter bump plus one shard lock. Reply materialisation stays the only copy.
   Preserve every semantic: TTL reduction on serve, negative caching, min/max overrides, bogus never
   stored, provenance re-evaluated at retrieval, identical key partitioning.

Done when: cache-hit CPU at four workers is at or below 40% of baseline with the same hit ratio, a hit
allocates nothing beyond the reply buffer, the cache's resident footprint at its configured maximum is
within the P17 budget, TSan is clean under a concurrent stress test, and every existing test passes
unchanged.
```

---

### P21 — Dispatch: fewer wakeups, bounded rings

**Depends on:** P18 · **Risk:** high · **Cap:** 10 files

```text
Remove the per-packet mutex, notification and deque node from the receive-to-worker path, keeping the
memory bound explicit.

Do this:

1. Replace the shared queue with a bounded preallocated ring of fixed-size job slots: single producer
   to one consumer per worker, or one multi-producer ring with written memory-ordering arguments. State
   which atomics need acquire and release and why.
2. Batch receives where the platform allows a batched receive call, and dispatch a batch rather than a
   single job. One path with a portable fallback — never two forked implementations.
3. Keep producer and consumer indices, counters and per-worker state on separate cache lines, and state
   the padding cost in bytes.
4. Bound the memory: slots times slot size must fit the P17 budget including the worst-case TCP job.
   Backpressure semantics stay exactly as today — same drop-when-full behaviour, same counter, same
   log level, no ring corruption on drop.
5. Shutdown: no lost in-flight reply, no hang, no use-after-free when the listener stops mid-exchange.
   Extend the shutdown stress test to prove it.

Measure: saturated throughput, syscalls per second, context switches per second, p99 latency, CPU per
query, and resident memory at idle and at saturation. Report the one-to-four-worker scaling curve.

Done when: saturated throughput at least doubles with unchanged or better p99, resident memory stays
inside budget, the shutdown stress test is green under TSan and ASan, and no per-packet heap
allocation remains on the receive path.
```

---

### P22 — Observability: less CPU per event, far fewer bytes per row

**Depends on:** P18, P21, P17 · **Risk:** medium · **Cap:** 12 files

```text
Stop paying string formatting, packet copies and per-row retention for observability, while keeping
every column, filter, sort and detail view exactly as it is.

Current shape to confirm: the full event with all strings and both packet buffers reaches the GUI
through a sink while the worker still holds the query; the table model stores a full event per row for
up to 5000 rows.

Do this:

1. Publish compact trivially copyable records into a fixed-size single-producer ring: identifiers,
   enums, timings, sizes. No strings, no payloads, no allocation on the producer side.
2. Format on the consumer. Displayed text must be byte-identical for the same input, including
   latency formatting and error strings.
3. Explicit drop policy when the ring is full: which end is dropped, how it is counted, and where the
   loss surfaces, using existing status or log surfaces and no new user-facing wording.
4. Batch into the model with range insertions instead of one row per query, keeping order, sorting and
   filtering identical.
5. Reduce per-row bytes: keep the full query and response payload only where a detail view can still
   open it — a small side buffer of the most recent N rows, or on-demand materialisation from it — and
   keep all five strings only if they are genuinely shown. State the new per-row footprint and the
   total at 5000 rows, and keep the retention count at 5000.

Done when: resolver-side observability cost is below 5% of query CPU at saturation, UI thread time
under load drops, the 5000-row footprint is at or below 25% of baseline, and no displayed column,
sort order, filter result or detail view changes.
```

---

### P23 — Rule matching without per-query scaling

**Depends on:** P15 · **Risk:** medium · **Cap:** 10 files

```text
Make per-query rule evaluation independent of rule count, without changing a single verdict.

Current shape to confirm: linear scan over rule structs with string comparisons, a defaulted string
argument constructed per call, and string comparison for actions and modes.

Do this:

1. Compile rules at load into one immutable snapshot: reversed-label suffix structure for domain
   masks, precompiled wildcards, exact-name set, query-type bitset, enums for actions and modes. No
   string comparison in the query path.
2. Publish the snapshot so reloads are lock-free for readers and old snapshots die only when no reader
   holds them; prove the lifetime argument under concurrent reload and query traffic.
3. Return a small handle or view, not a pointer into mutable configuration and not a rule copy.
4. Preserve precedence exactly, plus interface-binding rejection, legacy field mapping, default-rule
   behaviour and query-type filtering.
5. Prove equivalence against the current implementation kept as a test-only oracle over generated rule
   sets and query corpora, at least a million cases including adversarial masks.

Also account for memory: the snapshot's bytes per rule must be stated, and a 10k-rule configuration
must fit the P17 budget; if a structure is much larger than today's, justify it or choose another.

Done when: match CPU at ten thousand rules is at least ten times lower, matching allocates nothing,
snapshot memory per rule is documented and within budget, verdicts are proven identical, and reload
under load is TSan-clean.
```

---

### P24 — Transport buffers and per-exchange cost

**Depends on:** P14, P17 · **Risk:** medium-high · **Cap:** 12 files

```text
Cut per-exchange CPU and per-connection memory across the transports, keeping every timeout, error
string and tunnelling semantic.

Do this:

1. Measure per transport (plain, DoT, DoH, DoH3, DoQ, DNSCrypt, ODoH): syscalls, allocations, bytes
   copied and handshakes per exchange.
2. Buffer reuse from a pool sized per transport maximum, instead of allocating per exchange. State the
   pool's resident cost and cap it; a pool that holds 64 KB per idle connection is not free.
3. Connection reuse for connection-oriented transports with an idle policy matching the configured
   timeouts: no handshake per query where a live connection exists. Keep tls_verify, proxy tunnelling
   and every error string identical.
4. One deadline computed per exchange and enforced across connect, write, read and TLS steps, so a
   stalled peer cannot exceed today's total bound. Timeouts must be no more permissive than before.
5. Keep the contract: one exchange blocks its worker for at most the documented few seconds and never
   shares a mutable buffer across threads.

Done when: handshakes per thousand queries fall by at least 90% on keep-alive-capable transports
against the loopback peer, syscalls per query fall measurably, resident memory per idle connection is
within budget, timeout behaviour is proven no more permissive, and all transport tests pass unchanged.
```

---

### P25 — Layout, pooling and shrink policy

**Depends on:** P17, P20, P21 · **Risk:** medium · **Cap:** 12 files

```text
Spend the remaining memory budget deliberately: better locality where it also saves CPU, and no
retained bytes that nothing uses.

Do this:

1. Apply the P17 census findings in order of avoidable bytes: remove duplication, right-size buffers,
   drop payloads nobody reads, and release memory when a feature no longer needs it (empty cache,
   cleared log, closed dialog).
2. Act on locality only where a counter justifies it: cache misses or branch misses in an identified
   loop, false sharing on a shared counter, allocation churn for per-connection objects. Report the
   counter before and after.
3. Layout work allowed: fixed inline capacity for names bounded by the protocol, small-buffer storage
   for short error and status strings, intrusive linkage instead of node-per-entry containers, pooled
   per-client state for the forwarding proxy, grouped fields to cut padding. Report sizeof, alignment
   and padding per hot struct before and after.
4. Shrink policy: after eviction, flush, clear or idle periods, memory that is no longer needed must
   be released or reused, not retained by container growth. State the policy and measure resident
   memory after the workload, not during it.
5. No hand-written assembly, no prefetch that a counter did not ask for, and no layout change that
   leaks into a header another module compiles unless the ABI note says so.

Done when: resident memory at idle, after 100k queries and at full retention meet the budgets, the
hot-loop counters improve measurably where you acted, the size table is in the report, and the parity
suite plus sanitizers are green.
```

---

### P26 — Codegen: LTO and PGO for CPU, without regressions in size or reproducibility

**Depends on:** P19, P20, P21 · **Risk:** medium · **Cap:** build files and docs

```text
Let the compiler contribute CPU savings, without shipping machine-specific or non-reproducible
binaries.

Do this:

1. Add opt-in build modes: thin link-time optimisation, and a two-stage profile-guided build trained
   on the P14 harness. Default release behaviour stays unchanged.
2. Measure per mode: cache-hit and upstream CPU per query, p99, saturated throughput, binary size and
   build time, on both platforms. Publish the table and recommend a default with the trade-off stated,
   including the memory effect of code layout.
3. No machine-specific instruction selection in shipped artefacts. Where a vectorised routine is worth
   it, use a guarded multiversion entry point with runtime detection and a scalar fallback, and prove
   both paths return identical results.
4. Keep sanitizers, warnings and pinned-toolchain checks intact. Document the exact profile-guided
   sequence and do not commit profile blobs.

Done when: gains are quantified per mode, default builds are byte-for-byte behaviourally identical,
both platforms build, and the documented sequence reproduces from a clean tree.
```

---

### P27 — Gates: keep the savings, prove no feature was lost

**Depends on:** all of Part II · **Risk:** low · **Cap:** harness, CI and docs

```text
Make CPU, memory and feature parity properties the repository defends after this programme ends.

Do this:

1. Finish budgets.json: every budget from P14 updated to the achieved number with a tolerance, plus
   the command that produces it. Include idle CPU, wakeups per second, cache-hit and upstream CPU per
   query, saturated throughput, resident memory at four checkpoints, 5000-row footprint, cache at
   maximum, and growth over a soak.
2. Add a labelled performance test that runs a fixed workload and fails when a median leaves its
   budget by more than the tolerance. Not in the default offline suite; one documented command for a
   nightly or pre-release run.
3. Add the soak gate: 24 hours at a slow rate, asserting bounded growth of resident memory and zero
   query loss, with the parity suite running at the end.
4. Demonstrate both gates work: force a 2x CPU regression and a feature deletion in throwaway commits,
   show each gate failing with a readable message naming the metric or the feature, then revert.
   Record both outputs.
5. Write the maintenance note: which budgets drift on their own, which must be re-baselined after a
   compiler upgrade, how a budget is intentionally raised and who signs off, and how the harness rots.

Done when: both gates pass on the current tree, both demonstrations are recorded, and a maintainer can
run everything from one documented command.
```

---

## 5. Supporting prompts

### Split — use when the agent hits a size cap

```text
You have exceeded the size cap for prompt {{ID}}. Stop making changes and instead propose a split:
return an ordered list of steps, each independently buildable and mergeable, each with the exact
files it touches, the acceptance check it must pass, and the dependency it has on the others.
The union of the steps must deliver the original prompt's outcome, and no step may leave the tree
in a state where the build or the test suite is broken. Do not write code in this response.
```

### Review — use on the resulting diff, before merging

```text
Review this branch as a structure-only change. Reject it if any of the following is true:
behaviour, output text, error text, configuration schema, or user-visible ordering changed;
a test assertion was modified, disabled, or made more permissive; a public declaration changed
meaning; the change is not a subset of the prompt's stated scope; a dependency was added;
the layer guard was satisfied by widening the allowed matrix; or the reported test counts differ
from the P1 baseline without justification.

Then answer, briefly: does the directory layout now make the next change easier or harder,
and is there a cheaper way to have achieved the same structural result? Name the single change in
this diff most likely to cause a future bug, and the one file you would want a test for first.
```

### Abort — use when a prompt goes wrong mid-run

```text
Abandon this refactor cleanly. Restore the branch to its base commit state, keep no partial moves,
and report: what you attempted, the first point where the build or tests broke, the root cause in
the code (not in the plan), and what the prompt would need to say differently to succeed. Do not
attempt a second design in the same response.
```

### Performance Review — use on any Part II diff, before merging

```text
Review this branch as a CPU and memory change. Reject it if any of the following is true:

- FEATURE LOSS. Any feature from the inventory is removed, hidden, deferred, simplified, made
  optional, or rendered unreachable; any UI column, action, filter, shortcut, dialog, log field,
  config key, transport, rule mode, DNSSEC mode, EDNS option, service or installer operation is
  gone; retention counts, cache maximum, timeout bounds or refresh cadence changed.
- BEHAVIOUR CHANGE. Wire bytes, rcode, policy verdicts, TTL handling, cache semantics, error text,
  ordering, or the number of queries answered differs.
- CORRECTNESS RISK. Undefined behaviour, unaligned or out-of-bounds access, a view without a written
  lifetime rule, a data race, a lock inversion, or a shutdown path that can lose in-flight work.
- UNMEASURED. No measured CPU or memory number, a number inside the reported noise, or a win claimed
  on one platform and shipped on both.
- UNBOUNDED. No stated worst case for any new buffer, ring, arena, pool or cache, or a worst case
  that exceeds the budget.
- FRAGILE. A compiler extension without a guarded scalar fallback, a new dependency, a machine-
  specific instruction selection, or a temporary dual code path left behind.

Then answer, briefly and concretely:
1. Which measured CPU or memory number justifies this change, and would it still be worth it at half
   the reported gain?
2. Which feature is closest to breaking, and does the parity suite actually cover it?
3. What is the most likely latent bug in the new lifetime or concurrency reasoning, and which test
   would catch it?
4. Which simplification would have delivered at least 80% of the same gain with less machinery?
5. If this must be reverted in six months by someone who did not write it, is that a single revert
   or an archaeology project? Say which, and why.
```

### Revert — use when a measurement does not justify the change

```text
Revert this branch to its base commit. The measurement does not clear the bar defined in the
prompt: state the metric, the before and after values, the dispersion, and the threshold it failed.
Do not attempt an alternative optimisation in this response. Instead record, in one paragraph, what
the measurement ruled out, so the next attempt does not repeat it, and name the cheapest remaining
candidate that the same harness could test next.
```

---

## 6. Tracking table

Copy this into the working issue and fill it as prompts land.

| Prompt | Branch | Status | Files changed | Net lines | Test delta | Build time delta | Notes |
|---|---|---|---|---|---|---|---|
| P0 | | | | | 0 | — | |
| P1 | | | | | 0 | — | |
| P2 | | | | | 0 | | |
| P3 | | | | | +1 | | |
| P4 | | | | | 0 | | |
| P5 | | | | | 0 | | |
| P6 | | | | | 0 | | |
| P7 | | | | | 0 | | |
| P8 | | | | | 0 | | |
| P9 | | | | | ≥0 | | |
| P10 | | | | | 0 | | |
| P11 | | | | | 0 | | |
| P12 | | | | | 0 | | |
| P13 | | | | | 0 | | |

Part II uses a different row shape, because lines changed say nothing about CPU or memory:

| Prompt | Branch | Status | CPU metric | RAM metric | Before → after | Feature parity | Revert risk |
|---|---|---|---|---|---|---|---|
| P14 | | | idle / query CPU baseline | RSS baseline | — | inventory complete | none |
| P15 | | | — | — | — | guard proven to fail on deletion | none |
| P16 | | | idle CPU, wakeups/s | — | | parity green | medium |
| P17 | | | — | census total vs RSS | | parity green | none |
| P18 | | | query CPU | transient bytes per slot | | parity green | medium |
| P19 | | | parse CPU | allocations per parse | | differential + parity | medium-high |
| P20 | | | cache-hit CPU at 4 workers | cache bytes at max | | parity green | medium-high |
| P21 | | | saturated throughput | ring worst case | | parity green | high |
| P22 | | | observability share | 5000-row footprint | | parity green | medium |
| P23 | | | match CPU at 10k rules | snapshot bytes | | differential + parity | medium |
| P24 | | | syscalls, handshakes | bytes per idle connection | | parity green | medium-high |
| P25 | | | cache misses | RSS at 4 checkpoints | | parity green | medium |
| P26 | | | CPU per build mode | code size | | parity green | medium |
| P27 | | | gate sensitivity | gate sensitivity | — | gate proven to fail | none |

---

## 7. Non-goals (state these to the agent explicitly, every time)

- Do not introduce a plugin system, dependency-injection container, event bus, or generic
  abstraction layer. The problem is boundaries, not indirection.
- Do not port the project to another build system, test framework, or UI toolkit.
- Do not rewrite the DNS codec, resolver scheduling, or transport implementations for elegance.
- Do not reformat files, rename classes for taste, or reorder members without a measured reason.
- Do not add features, options, settings, or telemetry while restructuring.
- Do not touch release workflows, version numbers, licences, or translations.
- Do not chase a coverage percentage. Chasing structure is the goal; coverage is evidence, not a
  target.

CPU- and memory-specific non-goals, to be stated with every Part II prompt:

- **Do not remove or degrade a feature to save CPU or memory.** Lowering a retention count, dropping
  a log field, skipping a validation step, shortening a timeout, disabling a transport, hiding a
  column, deferring a refresh the user can observe, or making an option a no-op are all defects, not
  optimisations. The parity suite exists to catch exactly this.
- Do not optimise what has not been measured, and do not accept a win that is inside the noise.
- Do not convert a CPU saving into a memory cost, or a memory saving into a CPU cost, without saying
  so in the report and comparing against both budgets.
- Do not buy speed with semantic debt: no skipped validation, no shortened TTL handling, no dropped
  logging without a counter, no relaxed DNSSEC policy, no silent query loss, no missing query-log row.
- Do not hand-write assembly, do not ship machine-specific instruction selection, and do not rely on
  undefined behaviour that happens to work with today's compiler.
- Do not introduce an unbounded queue, ring, arena, pool or cache, and do not preallocate a worst case
  you never reach. Every new buffer states its worst case in bytes and fits the budget.
- Do not reserve "just in case", and do not let containers grow and never release: state the shrink
  or reuse policy for anything that can peak.
- Do not replace the standard library wholesale, vendor a hash map, or add an allocator dependency.
- Do not accept a change that improves one platform while leaving the other unmeasured.
- Do not keep a "temporary" dual code path. Either the new path is the only path and the fallback is
  a documented portable one, or the change is not ready.
- Do not chase benchmark numbers that no user experiences: a microsecond saved on a path that runs
  once at startup is not a result, and a tenth of a percent of idle CPU lost to a spin loop that
  looks clean in a query benchmark is a real battery cost.

