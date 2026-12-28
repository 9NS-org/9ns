# 9ns DNS server

> Server headers and implementations live under [`src/dnsserver/`](../../src/dnsserver/).
> The second include root is `src/dnsserver/core/`. Shared build files are at
> the repository root. All paths below are relative to the repository root;
> the consolidated server documentation lives in `docs/dnsserver/`.

`9ns` is the Linux-only companion DNS server used by the desktop app's
Personal DNS Servers feature. It is a single shell:

- Plain DNS over UDP and TCP on the configured addresses, with upstream
  forwarding, optional response cache, rate limiting, queue limiting, DNSSEC
  validation and DNS64.
- A local Unix-domain control socket for health/info/settings, driven by
  `9ns ... personal <command>`.
- **No HTTP listener, web UI, DoH endpoint, DHCP server, query log,
  statistics, TUI, updater or legacy shell.**

> **Status:** development / private-trial quality. The checked-in example
> configuration binds **loopback only** and is explicitly *not* a LAN-wide
> resolver configuration. Read [INSTALL_LINUX.md](INSTALL_LINUX.md) before
> exposing any listener.

## Features

- **DNS forwarding resolver** (`dnssvc`): plain DNS over UDP/TCP, upstream
  modes (`fastest`, `load_balancing`, `parallel`), `upstream_timeout`,
  ANY refusal, DNS64 synthesis, response cache with byte budget and per-client
  rate limiting.
- **Upstream transports**: plain addresses, `udp://`, `dns://` and `tcp://`.
  Encrypted schemes (`tls://`, `https://`, `quic://`, `sdns://`, `h3://`)
  are rejected at validation time. See [CONFIGURATION.md](CONFIGURATION.md).
- **DNSSEC validation** (`nine::dnssec`): DS/DNSKEY chain validation from
  configured trust anchors (or built-in root anchors) and NSEC/NSEC3
  denial-of-existence proofs.
- **Control socket** (`ctlsvc`): `health`, `info`, `settings.get`,
  `settings.patch_dns` over `<config dir>/control.sock` (mode `0600`).
  See [API.md](API.md).
- **Structured logging**: `stdout`, `stderr`, `syslog` or a file.
- **Atomic configuration writes** via `nine::renameio`.

Known limitations are documented in
[ARCHITECTURE.md](ARCHITECTURE.md#known-limitations).

## Requirements

| Requirement | Minimum | Why |
| --- | --- | --- |
| Linux only | Debian-based or Fedora-based | `cmake/ProjectOptions.cmake` aborts configure on any other OS; no other OS is supported or planned. Packages: `.deb` and `.rpm` |
| GCC | **16.2+** (GNU only) | enforced in `cmake/ProjectOptions.cmake`; Clang is accepted only for libFuzzer builds (`-DNINE_FUZZ_LIBFUZZER=ON`) |
| C++ | **26** (`CMAKE_CXX_STANDARD 26`, extensions off) | `std::expected`, `std::format`, … |
| CMake | 3.25+ | presets v6 |
| Ninja | any recent | the checked-in presets use the Ninja generator |
| OpenSSL | **3.5+** | configure floor in `cmake/Dependencies.cmake` |
| Python 3 | 3.8+ | only for the integration smoke and benchmark harness tests (`NINE_BUILD_INTEGRATION_TESTS`) |

CI runs on Debian Trixie (`gcc:16.2.0-trixie`) — see
`.github/workflows/linux.yml`.

## Quick start

```sh
# 1. Configure (Release preset; see CMakePresets.json)
cmake --preset gcc16-cxx26

# 2. Build
cmake --build --preset gcc16-cxx26

# 3. Validate the bundled loopback-only example config
./build/gcc16-cxx26/9ns --config config/9ns.example.yaml --check-config

# 4. Run it (DNS on 127.0.0.1:15353, control socket at config/control.sock)
./build/gcc16-cxx26/9ns --config config/9ns.example.yaml

# 5. Smoke-test from another terminal
./build/gcc16-cxx26/9ns --config config/9ns.example.yaml personal health
# {"ok":true}
dig @127.0.0.1 -p 15353 example.com
```

Full instructions: [INSTALL_LINUX.md](INSTALL_LINUX.md) ·
[DEVELOPMENT.md](DEVELOPMENT.md) · [TESTING.md](TESTING.md)

## Command line

`9ns --help` is authoritative; the table below mirrors
`src/dnsserver/app/main.cpp`. Boolean flags accept `--flag` and
`--flag=true|false`. Short forms are available where defined.

| Flag | Short | Default | Meaning |
| --- | --- | --- | --- |
| `--config=path` | `-c` | `9ns.yaml` | Config file |
| `--logfile=path` | `-l` | `stdout` | Log destination: path, `stdout`, `stderr` or `syslog` |
| `--work-dir=path` | `-w` | | Applied **before** anything else is read; all relative paths are relative to it |
| `--check-config` | | | Validate config, print errors, exit (`0` ok / `1` invalid) |
| `--verbose` | `-v` | | Debug logging; with `--version` prints the verbose version block |
| `--version` | | | Print version (add `-v` for channel/compiler/schema detail) |
| `--help` | `-h` | | Print usage |
| `personal <command>` | | | Client: `health`, `info`, `settings get`, `settings patch-dns` (JSON on stdin) over `<config dir>/control.sock` |

Exit codes: `0` success/help/version/valid config, `1` runtime or validation
failure, `2` command-line or request-body error.

Signals: `SIGTERM`/`SIGINT` shut down cleanly; `SIGHUP` reloads configuration
from disk. If replacement services fail to start, the daemon attempts to
restore the previous services, not the file. See [reload failures](TROUBLESHOOTING.md#reload-and-settings-failures).

## Configuration

The single config model lives in `src/dnsserver/core/config/config.hpp`
(`schema_version: 35`). See [config/9ns.example.yaml](../../config/9ns.example.yaml)
for the loopback example and [config/9ns.server.yaml](../../config/9ns.server.yaml)
for a server-oriented example. `http` and other unknown keys in old configs are
ignored and dropped on the next settings write. Field reference:
[CONFIGURATION.md](CONFIGURATION.md).

## Control API

There is no HTTP API. See [API.md](API.md) for the Unix-socket protocol and the
`9ns personal ...` CLI equivalents.

Example:

```sh
9ns --config=/var/lib/9ns-personal/config.yaml personal health
9ns --config=/var/lib/9ns-personal/config.yaml personal info
9ns --config=/var/lib/9ns-personal/config.yaml personal settings get
printf '%s' '{"ratelimit":12,"cache_size":4096,"dnssec":true}' |
  9ns --config=/var/lib/9ns-personal/config.yaml personal settings patch-dns
```

## Building a package

9ns targets Linux only, in two distro families — **Debian-based** (`.deb`)
and **Fedora-based** (`.rpm`):

```sh
cmake --build --preset gcc16-cxx26 --target package
# produces build/gcc16-cxx26/9ns-v<VERSION>-Linux-<arch>.tar.gz (+ .sha256)

# Debian-based package (run on a Debian host with dpkg-deb + dpkg-dev + file):
(cd build/gcc16-cxx26 && cpack -G DEB)
# → build/gcc16-cxx26/9ns_<VERSION>_<arch>.deb

# Fedora-based package (run on a Fedora host with rpm-build):
(cd build/gcc16-cxx26 && cpack -G RPM)
# → build/gcc16-cxx26/9ns-<VERSION>-1.<arch>.rpm
```

All three formats install under `/usr` and contain the binary, the example
config, build metadata, `README.md` and `INSTALL_LINUX.md` under
`share/doc/9ns`, the hardened systemd unit (`lib/systemd/system/9ns.service`)
and its sysusers fragment. None creates a writable config or enables the
service. See [INSTALL_LINUX.md](INSTALL_LINUX.md) and
[RELEASE.md](RELEASE.md).

## Tests

```sh
ctest --preset gcc16-cxx26 --output-on-failure
ctest --preset gcc16-cxx26-asan --output-on-failure   # ASan+UBSan preset
ctest --preset gcc16-cxx26-tsan --output-on-failure   # TSan preset
```

14 CTest entries are registered by default in the server-only preset. Details:
[TESTING.md](TESTING.md).

## Documentation map

| Document | Contents |
| --- | --- |
| [INSTALL_LINUX.md](INSTALL_LINUX.md) | Build, install, systemd, upgrading |
| [CONFIGURATION.md](CONFIGURATION.md) | Config model, fields, validation, CLI |
| [API.md](API.md) | Control socket protocol and `personal` CLI |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Targets, layering rules, request flow, limitations |
| [PUBLIC_HEADERS.md](PUBLIC_HEADERS.md) | Server include roots and header ownership by area |
| [DEVELOPMENT.md](DEVELOPMENT.md) | Toolchain, presets, coding rules |
| [TESTING.md](TESTING.md) | Test suites, sanitizers, fuzzing, benchmarks, fixtures |
| [BENCHMARKS.md](BENCHMARKS.md) | Microbenchmark and load-probe runners, golden-response snapshots |
| [OSS_FUZZ.md](OSS_FUZZ.md) | ClusterFuzzLite status and OSS-Fuzz submission requirements |
| [TROUBLESHOOTING.md](TROUBLESHOOTING.md) | Build/runtime symptom → cause → fix |
| [RELEASE.md](RELEASE.md) | Versioning, `.tar.gz`/`.deb`/`.rpm` packaging, release checklist |
| [CONTRIBUTING.md](../../CONTRIBUTING.md) | Contribution workflow |
| [SECURITY.md](../../SECURITY.md) | Reporting vulnerabilities, hardening notes |
| [CHANGELOG.md](../../CHANGELOG.md) | Change history |

## License

The server is part of 9NS and is distributed under the GNU Affero General
Public License v3.0. See [LICENSE](../../LICENSE) for details.
