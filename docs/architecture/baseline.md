# Baseline — structure map, invariant record and static measurements

Prompt: **P0** (structure map) plus the static half of **P1** (behaviour lock).
Method: static analysis of the working tree at commit `0d01334`, plus one configure attempt.
Dynamic measurements (build times, test counts, CPU, RSS) are **not** in this file: the toolchain
gate blocks them, and the blocker is recorded in `execution-log.md`.

Everything below is traceable to a path. Nothing below is a proposal.

---

## 1. Size of the tree

| Area | Files | Lines |
|---|---|---|
| `src/` (C++ sources and headers, plus the kernel driver `.c`) | 130 | 24,403 |
| `tests/` | 36 `.cpp` + 2 fixture headers | 10,833 |
| `CMakeLists.txt` (root) | 1 | 276 |
| `tests/CMakeLists.txt` | 1 | 349 |
| `packaging/linux/packages.cmake` | 1 | 76 |
| `scripts/` (Python and shell) | 13 | — |
| `translations/` | 13 `.ts` | — |
| `docs/` | 42 `.md` across 13 locales | — |

Directory census: `src/core` 43 files, `src/ui` 42 + 12 in `src/ui/pages`, `src/transports` 20,
`src/linux` 5, `src/installer` 3, `src/web` 2, `src` root 2.

---

## 2. Responsibility map

### `src/core` — five responsibilities in one directory (43 files)

| Group | Files | Responsibility | Compiled by |
|---|---|---|---|
| Wire codec | `DnsMessage`, `DnsSec`, `Cache` | DNS message encode/decode, DNSSEC validation, reply cache | `ns9_dns_wire`, `ns9_engine`, 8 test executables |
| Resolver runtime | `Engine`, `Resolver`, `Pool`, `Rules`, `DnsPolicyGuard` | query orchestration, routing, load balancing, policy | `ns9_engine` |
| Network plumbing | `Proxy`, `ProxyProtocol`, `ForwardProxy`, `Net.h`, `SocketPlatform.h` | listener, SOCKS/HTTP framing, inbound proxy, socket seams | `ns9_engine`, `ns9_proxy_protocol` |
| Platform (Windows) | `SystemDns`, `NetworkDns*`, `WindowsService*` | adapter DNS, change monitor, service control | `9ns` (Win), `ns9_engine` (stub on Linux) |
| Config and security | `Config`, `ProtectedDirectory`, `RuntimeError`, `Text.h`, `CacheClear.h` | config load/validate, path policy, error text | `ns9_config`, `9ns`, tests |
| Process-wide | `Logger` | log file, rotation, sink | everything |

### Other directories

| Directory | Responsibility | Note |
|---|---|---|
| `src/transports` | six upstream protocols + `Upstream` factory + `ProxyTunnel` + `Stamp` + `*Ping` | `UpstreamPing.cpp` lives here but is wire-level code |
| `src/ui` | shell, pages, dialogs, models, theming, localisation, jobs | 23 include edges into `core/` |
| `src/ui/pages` | five pages, already the cleanest boundary in the tree | pages own dialogs |
| `src/web` | public-resolver list fetch and parse | includes `transports/Stamp.h` |
| `src/linux` | `Main.cpp` (GUI entry), `Daemon.cpp` (`9nsd`), `SystemDnsStub.cpp`, two headers | entry points and a platform stub |
| `src/installer` | elevated installer (`setup.cpp`, 2245 lines) + policy headers | Win32 only |
| `src/driver` | kernel driver `.c` + `.inf` + scripts, built out-of-tree | not in CMake |

---

## 3. Dependency edges (include counts, `src` → `src`)

Measured by counting `#include "..."` where both endpoints are under `src/`.

| From | To | Edges |
|---|---|---|
| `ui` | `ui` | 78 |
| `core` | `core` | 74 |
| `transports` | `transports` | 31 |
| `ui` | `core` | 23 |
| `transports` | `core` | 23 |
| `linux` | `core` | 8 |
| `src` root (`main.cpp`) | `core` | 6 |
| **`core`** | **`transports`** | **5** |
| `src` root | `ui` | 3 |
| `linux` | `ui` | 3 |
| `web` | `transports` | 3 |
| `ui` | `web` | 2 |
| `ui` | `linux` | 1 |
| `ui` | `transports` | 1 |
| `web` | `core` | 1 |

**The one inverted edge** is `core → transports` (5 uses): `Resolver` and `NetworkDns` include
`transports/Upstream.h`, so the resolver runtime depends on the transport family. Every other
cross-directory edge points downward. This is the single edge a layer guard has to decide about —
either `Upstream` becomes an interface owned by `core`, or `core` splits into "runtime" and
"transport-facing" parts.

---

## 4. Target inventory

| Target | Kind | Sources | Platform |
|---|---|---|---|
| `ns9_proxy_protocol` | static lib | `core/ProxyProtocol.cpp` | both |
| `ns9_dns_wire` | static lib | `core/DnsMessage.cpp` | both |
| `ns9_config` | static lib | `core/Config.cpp`, `transports/Stamp.cpp` | both |
| `ns9_engine` | static lib | 20 files from `core/` + `transports/` + `web/`, plus `linux/SystemDnsStub.cpp` | Linux only |
| `9ns` | executable | 24 `NS9_UI_SOURCES` + `linux/Main.cpp` + qrc | Linux |
| `9ns` | executable | engine + UI + 5 platform files + `main.cpp` + qrc | Windows |
| `9nsd` | executable | `linux/Daemon.cpp` | Linux only |
| test targets | 38 executable declarations (27 direct, 11 via `ns9_core_test`) | 37 tests + 1 benchmark | split by `if(NOT WIN32)` |

Observations, not yet changes:

- Two small libraries are declared at the top of the root file; the rest of the source graph is
  assembled inside two divergent platform branches of the same 276-line file.
- `ns9_engine` exists only on Linux. On Windows the same sources are listed inline in the
  executable, so the Windows and Linux source sets are maintained twice.
- `9ns_lrelease` is an implicit Qt target that test targets depend on (`add_dependencies`), so the
  test graph reaches into the translation toolchain.
- Linux tests `return()` at line 75 of `tests/CMakeLists.txt`; everything after that is
  Windows-only. Verified, not a defect — but it means "run the test suite" is platform-specific.

---

## 5. Duplicate compilation

37 production sources are compiled a second time by test executables instead of being linked from
the libraries above.

| Times compiled | Sources |
|---|---|
| 5 | `ui/ResolverJobs.cpp` |
| 4 | `core/DnsSec.cpp` |
| 3 | `core/Cache.cpp`, `core/Pool.cpp`, `core/Rules.cpp`, `ui/ConfigSession.cpp`, `ui/Theme.cpp`, `ui/PublicResolverImport.cpp`, `web/PublicResolversLoader.cpp`, `transports/ProxyTunnel.cpp`, `transports/UpstreamPing.cpp` |
| 2 | `ui/QueryLogModel.cpp`, `ui/QueryLogFilterProxyModel.cpp`, `ui/SelectableTable.cpp`, `ui/RuleDialog.cpp`, `ui/ServerDialog.cpp`, `ui/Donate.cpp`, `ui/PublicResolversDialog.cpp`, `core/Logger.cpp`, `core/Resolver.cpp` |
| 1 | 16 more, including `installer/setup.cpp` and `core/WindowsServiceInstall.cpp` |

Consequence: a change to `Resolver.cpp` or `DnsSec.cpp` rebuilds and relinks a large part of the
test graph, and no test proves the library target and the test copy are the same code.

---

## 6. Header-only surface and orphans

18 headers have no matching translation unit:

| Header | Assessment |
|---|---|
| `core/ProtectedDirectory.h` (597 lines) | **Header-only policy implementation.** Real coupling and compile cost; the largest single header-only surface. |
| `core/Net.h`, `core/SocketPlatform.h`, `core/Text.h`, `core/CacheClear.h`, `core/NetworkDnsPolicy.h` | Small seam or helper headers; plausible as header-only. |
| `transports/DoqFraming.h`, `LinuxHttp.h`, `LinuxTrust.h` | Platform or framing helpers. |
| `ui/DeletionPlan.h`, `FormFields.h`, `QueryLogSettings.h`, `ServerProbe.h`, `ServerTestSummary.h` | Small UI value types; `QueryLogSettings.h` also performs QSettings I/O inline. |
| `installer/SetupOptions.h`, `SetupSecurity.h` | Deliberately header-only so they are testable offline. |
| `linux/Desktop.h`, `Profile.h`, `version.h` | Tiny. |

No `.cpp` is absent from every build file. Nothing is dead by construction; deadness would have to
be proven by coverage, which needs a working test run.

---

## 7. Size census (files over 400 lines)

| Lines | File | One-line responsibility |
|---|---|---|
| 2245 | `src/installer/setup.cpp` | Entire elevated installer: pages, flow, FS/registry, security |
| 1717 | `src/ui/MainWindow.cpp` | Shell: pages, menus, tray, service control, status, log wiring |
| 1617 | `tests/test_settingspages.cpp` | Settings page behaviour (76 KB) |
| 843 | `tests/test_config.cpp` | Config parsing, validation, round-trip |
| 767 | `src/core/Config.cpp` | Parse, validate, save, defaults |
| 746 | `src/transports/OdohUpstream.cpp` | ODoH: config fetch, HPKE, HTTP, cache |
| 740 | `src/core/ProxyProtocol.cpp` | SOCKS5/SOCKS4a/HTTP CONNECT framing |
| 715 | `src/ui/PublicResolversDialog.cpp` | Public-resolver browser |
| 701 | `src/core/SystemDns.cpp` | Adapter DNS read/write/restore |
| 629 | `tests/test_plainupstreamproxy.cpp` | Proxy-pathed plain upstream |
| 626 | `src/web/PublicResolversLoader.cpp` | List fetch, parse, cache |
| 597 | `src/core/ProtectedDirectory.h` | Path policy, header-only |
| 587 | `src/core/DnsMessage.cpp` | Wire codec |
| 533 | `src/ui/pages/SettingsPage.cpp` | Settings page |
| 516 | `src/core/ForwardProxy.cpp` | Inbound SOCKS/HTTP proxy |
| 506 | `src/ui/QueryDetailsDialog.cpp` | Query detail view |
| 478 | `src/ui/SelectableTable.cpp` | Shared table widget |
| 472 | `src/core/WindowsService.cpp` | Service control and poll loop |
| 458 | `src/core/Proxy.cpp` | UDP/TCP listener and workers |

---

## 8. Drift list (verified against the tree)

1. **`CMakePresets.json` documented but absent and ignored.** `CONTRIBUTING.md` states "The
   repository ships `CMakePresets.json`" and describes a checked-in `local-ucrt64` preset. No such
   file exists, and `.gitignore` lists `CMakePresets.json`.
2. **`.gitignore` packaging rules are self-contradictory.** The file contains `packaging/`,
   `packaging*`, then `!packaging/`, `packaging/*`, then four specific negations. It resolves today
   only because the tracked files are already committed; a new file under `packaging/linux/` would
   be silently ignored.
3. **Toolchain pin is undocumented in the plan, load-bearing in practice.** `cmake/NativeToolchain.cmake`
   makes GCC 16.2.x and Qt 6.12.1 EXACT hard requirements on Linux. `README.md` and `CONTRIBUTING.md`
   describe them as a Windows/UCRT64 concern as well, but the fatal check fires on any native Linux
   configure.
4. **A config key with a space in its name.** `Config.cpp` reads `root.value("First start wizard", …)`.
   Every other key is snake_case. It must be preserved verbatim by any config refactor; a parity test
   that enumerates keys will otherwise "fix" it and break existing files.
5. **`tests/CMakeLists.txt` looks like it defines two targets twice** (`test_configsession`,
   `test_dialogs`); it does not, because an `if(NOT WIN32) … return()` block ends Linux processing
   before the duplicate declarations. Verified as correct, recorded here so the next reader does not
   "fix" it.

---

## 9. Risk register — the ten candidates, ranked by readiness

| # | Candidate | Files affected | Blast radius | Would be caught by | Safe before build decomposition? |
|---|---|---|---|---|---|
| 1 | Build-graph decomposition (P2) | root CMakeLists + new per-dir files | every target | configure + full build + ctest | is itself the precondition |
| 2 | Header hygiene, especially `ProtectedDirectory.h` (P5) | ~15 | all consumers of policy | offline policy tests (`test_protectedpaths`, `test_installerpolicy`) | yes |
| 3 | Test-tree restructuring (P9) | `tests/` | test graph only | the tests themselves | yes |
| 4 | `src/core` split (P4) | ~45 | everything | full suite + layer guard | after P2 |
| 5 | UI shell decomposition (P7) | ~12 | shell behaviour | `test_settingspages`, `test_querypage`, `test_dialogs`, `test_querylog` | after P4 |
| 6 | Transport normalisation (P6) | ~12 | all protocols | `test_odoh`, `test_doq`, `test_dnstrust`, `test_plainupstreamproxy` | after P4 |
| 7 | Installer split (P10) | ~10 | install/repair/uninstall | `test_setupoptions`, `test_setupsecurity`, `test_setupfiles`, `test_installerpolicy` | yes |
| 8 | Scripts and ignore hygiene (P11) | ~15 | tooling, CI | script self-checks | yes |
| 9 | Docs and locale structure (P12) | ~35 | docs only | structure check to be written | yes |
| 10 | Any CPU/RAM work (P16–P26) | wide | hot path, memory | parity suite + budgets, none of which exist yet | no — needs P14/P15 |

Coverage gaps that matter for the risk ranking: no test compiles `Engine.cpp`, `Proxy.cpp`,
`ForwardProxy.cpp`, `SystemDns.cpp` or `WindowsService.cpp`; the listener and the engine are
exercised only end-to-end, and only on a machine where they can bind port 53.

---

## 10. What a reviewer should verify in this file

1. That section 3's `core → transports` edge is the only inversion, by re-running an include count.
2. That section 5's duplicate-compilation table matches `tests/CMakeLists.txt` after P9.
3. That every line in section 8 is still true — drift gets fixed, and this file must not become the
   next piece of drift.
4. That section 9's "safe before build decomposition" column is honoured: prompts ordered after P2
   must not be executed before it.
