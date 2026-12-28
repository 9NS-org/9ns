# Contributing to 9NS

Thanks for your interest in contributing. By participating, you agree to
abide by the [Code of Conduct](CODE_OF_CONDUCT.md).

For the product overview, see [README.md](README.md); [features.md](docs/features/features.md)
describes application capabilities, and [install.md](docs/install/install.md) covers the
native Windows setup, repair, and uninstall workflows.


## Getting the code

```bash
git clone https://github.com/9NS-org/9ns.git 9ns
cd 9ns
```

## Development setup

The app is a Qt6 desktop application for Windows and Linux. The Windows
build uses the MSYS2 UCRT64 toolchain. Install the toolchain packages in an
MSYS2 UCRT64 shell:

```bash
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-svg,qt6-tools,qt6-declarative,openssl,libsodium,libssh,nlohmann-json} python
```

Native UCRT64 builds require Qt 6.12.1, GCC 16.2.x and CMake with C++26
support for GCC. Check `qtpaths6 --qt-version` and `g++ -dumpfullversion`
before configuring. MSYS2 packages roll forward; the install command above
does not pin these versions.

The optional kernel driver (`src/driver/`) additionally needs Visual Studio
Build Tools (C++) and the Windows Driver Kit.

## Building and testing

From the MSYS2 UCRT64 shell at the repository root:

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

`build-win/` is a gitignored scratch directory; never commit build outputs.

### Qt Creator (Windows)

The repository ships `CMakePresets.json` so Qt Creator can configure the same UCRT64 toolchain without copying the command line by hand.

1. Install the **MSYS2 UCRT64** packages listed above (Qt **6.12.1**, GCC **16.2.x**, Ninja, CMake, OpenSSL, libsodium, libssh, nlohmann-json).
2. Register the UCRT64 CMake in Qt Creator: **Edit → Preferences → Kits → CMake → Add…** and select `…/ucrt64/bin/cmake.exe` (for example `C:\Users\<you>\scoop\apps\msys2\<ver>\ucrt64\bin\cmake.exe`). Without this, preset setup reports *“No CMake Tool available”*.
3. Optionally add the same `ucrt64/bin` directory to a custom kit’s compiler (`gcc.exe` / `c++.exe`) and Qt 6.12.1 from that prefix.
4. Copy or edit **`CMakeUserPresets.json`** so `MSYSTEM_PREFIX` and the `CMAKE_*_COMPILER` / `CMAKE_MAKE_PROGRAM` cache entries point at your UCRT64 prefix. That file is gitignored. The checked-in `local-ucrt64` sample already uses absolute paths for a scoop MSYS2 layout.
5. **File → Open File or Project…** → `CMakeLists.txt` (or `CMakePresets.json`).
6. Choose preset **Local UCRT64 (this machine)** or **Windows UCRT64 (Qt 6.12.1 / GCC 16.2 / C++26)**. Build directory defaults to `build-win/`.
7. Build target **9ns**. Run tests with the matching test preset (`ctest`) or the Tests panel.

If configure still fails with the GCC 16.2 pin or Qt 6.12.1 `EXACT` error, Qt Creator is using a different compiler or Qt than MSYS2 UCRT64 — point the preset cache variables at `ucrt64/bin/c++.exe` and that prefix’s Qt, and keep `MSYSTEM=UCRT64` in the preset environment (required by `cmake/NativeToolchain.cmake`).

### Native Linux build

On Linux the project builds natively with the same pin: Qt 6.12.1 EXACT,
GNU GCC/G++ 16.2.x (>=16.2, <16.3) and ISO C++26 with extensions off. The pin
lives in `cmake/NativeToolchain.cmake` and is enforced at configure time on
both platforms; never relax it for a distribution default.

Verify the toolchain before configuring:

```bash
g++ -dumpfullversion          # must report 16.2.x
pkg-config --exact-version=6.12.1 Qt6Core Qt6Widgets Qt6Network Qt6Svg Qt6Test
lupdate -version 2>&1 | grep -E '6[.]12[.]1([^0-9]|$)'
```

Then configure, build and test outside the source tree:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
ctest --test-dir build --output-on-failure
python3 tests/check_compile_mode.py build/compile_commands.json
```

Three build shapes are supported:

| Shape | Configure flags | Produces |
| --- | --- | --- |
| Portable core | `-DNS9_CORE_ONLY=ON -DBUILD_TESTING=ON` | resolver libraries and offline core tests; fastest loop |
| Full app | (defaults) | `build/9ns` desktop app and `build/9nsd` daemon |
| Package | `-DNS9_FORMAT=DEB` or `-DNS9_FORMAT=RPM` | CPack artifact |

`NS9_CORE_ONLY` is sticky in `CMakeCache.txt`; use a fresh build directory or
reset it explicitly when switching shapes. A core-only tree does not register
the Linux socket, TLS or HTTPS cases, so a green core run says nothing about
`test_socketdeadline`, `test_linuxtrust` or `test_linuxhttp`.

These commands package the Qt desktop application. The server-only preset
(`NINE_BUILD_SERVER=ON`, `NS9_BUILD_DESKTOP=OFF`) has its own CPack settings
in `cmake/Packaging.cmake`; build those packages with `cpack -G DEB` /
`cpack -G RPM` from `build/gcc16-cxx26` as described in
[docs/dnsserver/RELEASE.md](docs/dnsserver/RELEASE.md).

Build packages one format at a time and inspect the result, not the filename:

```bash
cmake -S . -B build -DNS9_FORMAT=DEB -DNS9_CONTACT='Name <email>' -DNS9_RELEASE=1
cpack --config build/CPackConfig.cmake -G DEB -B build/dist-deb
cmake -S . -B build -DNS9_FORMAT=RPM -DNS9_CONTACT='Name <email>' -DNS9_RELEASE=1
cpack --config build/CPackConfig.cmake -G RPM -B build/dist-rpm
```

`NS9_CONTACT` is the package maintainer identity and must come from the project
owner. `NS9_RELEASE` is the package revision appended to `VERSION`. RPM output
is checked with `rpm -qip` and `rpm -qlp`; on a non-Debian host a `.deb` has no
`dpkg-deb`, so open it with `ar x` and inspect `./control` and the data tarball.

Packaging rules: systemd units are installed but never enabled or started by a
scriptlet; the sample profile goes to `/usr/share/9ns`, never `/etc`; and the
toolchain is a build-time requirement only.

### Linux-to-Windows cross-compilation

On Linux, `scripts/setup-mxe-cross.sh` builds the MXE Qt 6 and project
dependencies, cross-compiles the application and tests, then runs CTest under
Wine. The first MXE build can take hours and requires the host packages listed
at [MXE's requirements](https://mxe.cc/#requirements). Run the script once
without options to build MXE; use `--skip-mxe-build` to reuse a populated tree.
`MXE_DIR`, `MXE_TARGET`, `MXE_JOBS`, `BUILD_DIR`, `WINE_BIN` and `WINEPREFIX`
can be set to customize the build and test environment.

### Offline regression tests

An opt-in test suite covers configuration parsing/validation, draft and
persistence semantics, query-log model behavior, background resolver jobs and
native Qt page interactions (including `SelectableTable`, `ServerDialog`, and
shared dialog helpers). Additional offline regressions cover DoQ stream
framing with fake I/O, hosts/domain blocklists, public-resolver imports and
cache failure handling, and restriction-preserving rule editing. They do not
establish live protocol interoperability or validate the deferred DNSSEC,
adapter, installer, or driver behavior. The widget suites (`test_querypage` and
`test_settingspages`) use Qt's offscreen platform, without constructing
MainWindow or the DNS engine. They exercise filters, inspection snapshots,
sorting, settings round-trips and signal-only page actions; offscreen rendering
is a smoke check, not full Windows DPI/high-contrast visual QA.
The suite does not touch ProgramData, real adapters, the registry or Windows
services. `test_plainupstreamproxy` uses fake TCP proxy and UDP DNS peers bound
only to IPv4 loopback; it verifies SOCKS5/HTTP CONNECT routes and that no DNS
query leaks to the UDP peer. It makes no external network requests. Configure
with `-DBUILD_TESTING=ON` and run the suite with CTest:

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")" -DBUILD_TESTING=ON
cmake --build build-win
ctest --test-dir build-win --output-on-failure
```

For native UCRT64 build changes, also configure with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` and run `python tests/check_compile_mode.py build-win/compile_commands.json`. The checker verifies C++26 for both application and test commands, and verifies that `ProxyProtocol.cpp`, `DnsMessage.cpp`, `Config.cpp`, and `Stamp.cpp` are each compiled only once. Link the shared CMake targets instead of listing these sources again in an executable.

Add a regression test alongside any behavior fix. Resolver import changes belong
with the `PublicResolversLoader`/`PublicResolverImport` tests. Preserve coverage
for Markdown, CSV, and TXT parsing, including BOM and extension normalization,
CSV header aliases, quoted and multiline fields, comments and named TXT entries,
malformed stamps, size limits, and stable `ListErrorCode` results. Keep test
fixtures deterministic and offline; do not use public resolvers in parser tests.
Installer regressions include command-line/license handling, recovery-manifest
merging, allow-ACE screening, and interrupted file placement under `QTemporaryDir`.
They never run setup or access real services, adapters or the registry. Native
wizard visual/accessibility checks, actual elevated installation/upgrade,
`/uninstall` (GUI and silent, with both keep-data choices), `/repair`, DNS restoration
and driver-store cleanup still require a disposable Windows VM. Other forwarding-proxy
framing and settings tests are socket-free; full SOCKS5/SOCKS4a/HTTP CONNECT
interoperability, authentication, rule enforcement and shutdown with live clients
require separate manual verification. Keep network fixtures confined to loopback
and do not use public endpoints in the offline suite.
The release workflow runs the offline suites before building distribution packages.

### Internationalization

The app uses Qt Linguist catalogs in `translations/9ns_<locale>.ts` for German
(`de`), Arabic (`ar`), Persian (`fa`), Simplified Chinese (`zh_CN`), Korean
(`ko`), Japanese (`ja`), Spanish (`es`), Russian (`ru`), Hindi (`hi`), Malay
(`ms`), Armenian (`hy`), Turkish (`tr`) and French (`fr`). English (`en`) is
the source-language default and fallback. The Windows package includes compiled
catalogs as application resources; no separate translation files need to be
installed. The language preference is stored in the current user's Qt settings,
independently of `config.json`. Restart 9NS after changing the language.

Qt LinguistTools (`qt6-tools` and `qt6-declarative` in MSYS2; `qt6-qttools` in MXE) is required for
catalog extraction and compilation. After adding or changing user-facing `tr()`
strings, refresh the source entries from the MSYS2 UCRT64 shell:

```bash
cmake --build build-win --target update_translations
```

Translate the new entries in each `.ts` catalog, then build normally; CMake's
`9ns_lrelease` target compiles and embeds the `.qm` resources. With
`-DBUILD_TESTING=ON`, run `test_settingspages` to verify that every catalog
loads, the language selector persists its choice, English remains the fallback,
and Arabic/Persian select right-to-left layout. `test_technicalinputs` verifies
that server, wizard and rule address/hostname/path fields remain left-to-right
under RTL. The settings-page suite also exercises Qt singular/plural selection
and validator fixtures for source-inventory omissions, locale metadata, plural
form counts and contents, and rich-text tag nesting. The validator extracts the
source inventory with `lupdate` by default and checks placeholder and line-break
preservation; Qt LinguistTools must therefore be available in `PATH` or through
Qt's configured tool paths.

```bash
python scripts/validate_translations.py
cmake --build build-win --target test_settingspages test_technicalinputs
ctest --test-dir build-win -R '^(test_settingspages|test_technicalinputs)$' --output-on-failure
```

### Windows service, Query Inspector and packet-loss validation

The Windows CI workflow builds and runs the fake-SCM service-install tests and
the offscreen `QueryDetailsDialog` widget test. The Inspector test covers
separate packet views, decoded CNAME/MX/SRV data (including compressed names),
malformed RDATA bounds, and live decoded-field/hex-dump filtering, including
a 65,535-byte packet stress case. To build those tests and the local-only
deterministic fake-upstream benchmark in an MSYS2 UCRT64 shell:

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")" -DBUILD_TESTING=ON
cmake --build build-win --target test_windowsserviceinstall test_querydetails benchmark_resolver_packetloss
ctest --test-dir build-win -R '^(test_windowsserviceinstall|test_querydetails)$' --output-on-failure
```

Then run the matrix from PowerShell (or invoke it with Python from another shell):

```powershell
py scripts/benchmark_resolver_packetloss.py `
  --exe build-win/benchmark_resolver_packetloss.exe `
  --output build-win/packet-loss-fake-upstream.csv
py scripts/analyze_packetloss_benchmark.py `
  build-win/packet-loss-fake-upstream.csv `
  --output build-win/packet-loss-fake-upstream-review.md
```

The SCM tests use injected fakes and do not contact the real Service Control
Manager. The benchmark uses deterministic fake upstreams and synthetic sleeps;
`legacy` is a disposition simulation using the current DNS path, not a historical
binary comparison. Its timings are not real packet-loss or Winsock measurements.

Run the live protocol verification suite against public resolvers before
submitting protocol or networking changes:

```bash
python scripts/live_test.py
```

Kernel driver (requires the WDK):

```cmd
src\driver\build.cmd
```

Full packaging (portable zip, MSI, and setup installer; includes the driver):

```bash
python scripts/package_windows.py
python scripts/create_setup.py
python scripts/create_msi.py
```

Linux packages (`rpm`, `deb`, AppImage) are built with CPack and
`scripts/create-appimage.sh`. Continuous integration runs the same steps on
every push to `master`; tag releases with `v*` to publish a GitHub Release.

## Code style

Please match the surrounding code:

- PascalCase types and files, camelCase functions and locals, trailing
  underscore for members (`s_`, `logger_`), `k`-prefixed constants.
- UTF-8 `std::string` internally; Win32 APIs get `std::wstring` via
  `widen()`/`narrow()` from `Text.h` at the boundary.
- Errors: throw `std::runtime_error` naming the offending value; state
  threading contracts and preconditions in header comments.
- RAII for handles; owners delete copy ctor/assignment.
- Includes: system/Win32 first, then Qt, then project headers; `#pragma once`
  in every header.
- Every new `.cpp` must be listed in `CMakeLists.txt` or it will not build.

## DNS server (`src/dnsserver/`)

Thanks for working on the server side too. The short version: build with the
checked-in server-only presets at the repository root, keep the layering rules
intact, run the tests, and update the docs in the same change. All paths below
are relative to the repository root.

### Server prerequisites

- Linux, **GCC 16.2+ (GNU only)**, CMake 3.25+, Ninja, OpenSSL 3.5+ dev,
  Python 3.8+ (tests).
- The configure step rejects anything else on purpose — see
  [docs/dnsserver/DEVELOPMENT.md](docs/dnsserver/DEVELOPMENT.md#toolchain-non-negotiable).
  CI uses `gcc:16.2.0-trixie`; using that container locally is the fastest
  way to match CI.

### Server workflow

```sh
cmake --preset gcc16-cxx26
cmake --build --preset gcc16-cxx26
ctest --preset gcc16-cxx26 --output-on-failure
python3 scripts/check_whitespace.py
```

1. Branch from the current development branch; keep changes focused.
2. Implement in the lowest layer that can own it ([docs/dnsserver/ARCHITECTURE.md](docs/dnsserver/ARCHITECTURE.md#target-graph-enforced)
   — `cmake/ArchitectureChecks.cmake` will fail configure otherwise).
3. Register new sources in their CMake target (`src/dnsserver/CMakeLists.txt`)
   and new unit suites with `nine_add_test()` in the relevant
   `tests/unit/<component>/CMakeLists.txt`.
4. Add/adjust tests: transport-neutral handler calls and injected fakes
   first; real sockets in the integration smoke test. Run ASan+UBSan/TSan
   presets for memory/threading work.
5. Update docs in the same change: flags → `9ns --help` + CONFIGURATION,
   control operations → API, schema → example config + RELEASE checklist,
   behaviour → `CHANGELOG.md` (*Unreleased*).
6. No trailing whitespace anywhere (`scripts/check_whitespace.py` is a CI
   gate and runs first).

### Server compatibility rules

- The server has one CLI (`src/dnsserver/app/main.cpp`); update the option
  table, usage text, and `docs/dnsserver/CONFIGURATION.md` together.
- `kLastSchemaVersion` has one canonical definition in `config/schema.hpp`
  (`nine::configmgr`) — update it, the example config, CONFIGURATION.md and
  CHANGELOG.md together.
- The control protocol (`core/service/ctlsvc.cpp`) is the server's only
  management interface: update the desktop client
  (`src/ui/personal/Remote.cpp`) and its test (`tests/ui/test_personal.cpp`)
  in the same change.
- All 13 Qt translation catalogs include the desktop client's strings; run
  `python scripts/validate_translations.py` after changing a `tr()` literal.

Server contributions are licensed under the same
[GNU Affero General Public License v3.0](LICENSE).

## Commits and pull requests

- Commits are terse lowercase one-liners.
- Keep pull requests focused: one feature or fix per PR.
- Describe what changed and why, and how you tested it (including the live
  suite results for protocol work).
- Update `README.md` and the docs under `docs/` when behavior, config schema, or the
  build process changes.

## Reporting bugs

Open a GitHub issue with:

- 9NS version and Windows version for the desktop app
- The `config.json` (redact anything private) and relevant log lines from
  `%ProgramData%\9NS\9ns.log`
- Steps to reproduce and expected versus actual behavior

For the DNS server under `src/dnsserver/`, also include: `9ns --version` (and
`-v`), exact command line, `--check-config` output, relevant log lines
(`--verbose`), preset/compiler/OpenSSL versions for build failures, and a
minimal reproduction (config snippet with secrets removed). See
[docs/dnsserver/TROUBLESHOOTING.md](docs/dnsserver/TROUBLESHOOTING.md) first — several common
failures (port 53 privileges, default-shell upstream schemes, parsed-but-unused
flags) are documented there.

Security vulnerabilities: do **not** open a public issue — follow
[SECURITY.md](SECURITY.md).

## License

By contributing, you agree that your contributions are licensed under the
[GNU Affero General Public License v3.0](LICENSE).
