<div align="center">

<img src="src/resources/9ns-mark.svg" alt="9NS Logo" width="128" height="128">

# 9NS

**Advanced System DNS Client for Windows and Linux**

**English** · [العربية](docs/readme/README.ar.md) · [Deutsch](docs/readme/README.de.md) · [Español](docs/readme/README.es.md) · [فارسی](docs/readme/README.fa.md) · [Français](docs/readme/README.fr.md) · [हिन्दी](docs/readme/README.hi.md) · [Հայերեն](docs/readme/README.hy.md) · [日本語](docs/readme/README.ja.md) · [한국어](docs/readme/README.ko.md) · [Bahasa Melayu](docs/readme/README.ms.md) · [Русский](docs/readme/README.ru.md) · [Türkçe](docs/readme/README.tr.md) · [简体中文](docs/readme/README.zh_CN.md)

[![Platform](https://img.shields.io/badge/Platform-Windows%20%7C%20Linux%20(x64)-blue.svg)](#requirements)
[![C++](https://img.shields.io/badge/C%2B%2B-26-00599C.svg?logo=c%2B%2B)](#build)
[![Qt](https://img.shields.io/badge/Qt-6.12.1-41CD52.svg?logo=qt)](#build)
[![Protocols](https://img.shields.io/badge/Protocols-DoH%20%7C%20DoH3%20%7C%20DoT%20%7C%20DoQ%20%7C%20ODoH%20%7C%20DNSCrypt-purple.svg)](#features)
[![License](https://img.shields.io/badge/License-AGPL%20v3-blue.svg)](LICENSE)

</div>

<div align="center">
  <img src="docs/Main.png" alt="9NS main window with the Logs, DNS, and Settings sidebar and the DNS Servers table" width="900">
</div>

## Overview

**9NS** is a DNS client, proxy, and routing engine for Windows 10 and 11 (x64) and Linux (x86_64). It handles system DNS requests on local port 53 and routes them through configurable upstreams, encrypted transports, server pools, and filtering rules.

For installation, upgrades, unattended setup, repair, and removal, see the **[Installation and Uninstallation Guide](docs/install/install.md)**.

The repository also contains the Linux-only companion DNS server under `src/dnsserver/`, a standalone C++26 build of the `9ns` server used by Personal DNS Servers. It provides plain UDP/TCP DNS forwarding, DNSSEC validation, caching, rate limiting, DNS64, and a local Unix-socket control CLI (`9ns personal ...`); it has no HTTP or web interface. Its reference is in [docs/dnsserver/SERVER.md](docs/dnsserver/SERVER.md), with supporting guides for [Linux installation](docs/dnsserver/INSTALL_LINUX.md), [configuration](docs/dnsserver/CONFIGURATION.md), [control protocol](docs/dnsserver/API.md), [architecture](docs/dnsserver/ARCHITECTURE.md), [public headers](docs/dnsserver/PUBLIC_HEADERS.md), [development](docs/dnsserver/DEVELOPMENT.md), [testing](docs/dnsserver/TESTING.md), [benchmarks](docs/dnsserver/BENCHMARKS.md), [OSS-Fuzz](docs/dnsserver/OSS_FUZZ.md), [troubleshooting](docs/dnsserver/TROUBLESHOOTING.md), and [release/packaging](docs/dnsserver/RELEASE.md).

## Features

- **Headless DNS server backend (`src/dnsserver/`):** The Linux-only `9ns` server is the companion server for Personal DNS Servers. It provides plain UDP/TCP DNS forwarding, DNSSEC validation, response caching, rate limiting, queue limiting, DNS64, and a local Unix-socket control CLI (`9ns personal ...`) over a typed YAML config (`schema_version: 35`). It has no HTTP API, web UI, DHCP server, query log, statistics, or TUI. See [docs/dnsserver/SERVER.md](docs/dnsserver/SERVER.md).
- **Personal DNS Servers:** Press Ctrl+2 and choose **Set up personal server…** to add a Linux resolver. Manage it under **Personal DNS Servers**. Windows desktop builds require libssh. Linux builds include this feature when libssh is installed at build time. Deployment requires root SSH access, systemd, a trusted Linux server executable and its SHA-256 digest. Linux users can save passwords with systemd-creds. An optional domain must resolve to the saved server IP. The private resolver uses a loopback tunnel while the desktop client is connected. Disconnecting or exiting the app leaves saved upstream entries unavailable until you reconnect.

- **Encrypted DNS:** DNS over HTTPS (DoH), DoH over HTTP/3 (DoH3 type is saved but not yet implemented), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt, and Oblivious DoH (ODoH); plain DNS is also available.
- **Resolver selection:** Configure upstream servers and pools using failover, fastest-server, round-robin, or random selection. Per-upstream EDNS options cover payload size, client subnet prefixes, NSID, cookies, and custom options.
- **Rules and filtering:** Route or block domains by pattern and query type; import hosts-formatted files and blocklists.
- **DNSSEC:** Validate secure upstream responses and report secure, insecure, bogus, or indeterminate results.
- **Privacy controls:** Dual-stack loopback, multi-homed leak mitigation, and a watchdog that can restore adapter DNS after an unexpected shutdown. Optional DNS policy controls intercept injected DNS, block system TCP DNS, and bypass local DNS during captive-portal sign-in.
- **Query tools:** Browse live query history, inspect decoded and raw packet details, search and filter results, review latency, and right-click a query to add its domain to the current saved rule.
- **Resolver browser:** Search public resolvers and relays, benchmark latency, sort and filter entries, and import Markdown, CSV, or TXT lists. Web refresh runs in the background with a progress indicator and stays safe when closed mid-refresh.
- **Server health visibility:** Unresponsive DNS servers are shown in red in the DNS Servers table, pools containing them are highlighted in red, and failed query-log results are shown in red.
- **Optional integrations:** Run a Windows background service or Linux systemd resolver with live service state in the footer, enable the kernel DNS guard driver, or provide a loopback-only SOCKS/HTTP CONNECT forwarding proxy.

### New in 1.5.5

- Standardized SVG help buttons across Settings, DNS Servers & Pools, Rules, Pool, Rule, and setup wizard dialogs.
- Added **Add to current saved rule** to the Query Log context menu.
- Added a collapsible icon-only sidebar and a **Select Rule** submenu to the tray icon menu that remembers the selected rule.
- Added service status to the application footer, with clear start/stop/autostart feedback and an explanation when the desktop engine cannot run while the background service is active.
- Fixed the Public Resolvers & Relays browser refresh so downloads run off the UI thread with an indeterminate progress bar and safe cancellation.
- Improved Windows icon quality with multi-resolution artwork (16–256 px) and pool selection checkmarks.
- Unsupported protocols and configuration keys now report plain `unsupported` errors.

See [features.md](docs/features/features.md) for the full feature reference, including protocol details, interface tools, resolver imports, and proxy limitations.

## Requirements

### Windows

- Windows 10 or 11, 64-bit x64.
- Administrator rights to run the application because it manages local DNS and adapter settings.
- The optional kernel driver requires the Windows Driver Kit and a trusted signing certificate or test-signing configuration.

### Linux

- An x86_64 distribution with systemd (Debian, Ubuntu, Fedora and RHEL are the qualified targets).
- Qt 6.12.1, OpenSSL 3 with QUIC and HPKE, libsodium, libssh, libcurl and libsystemd.
- For the `src/dnsserver/` backend: GCC 16.2+ (GNU only), CMake 3.25+, Ninja, OpenSSL 3.5+ development files, and Python 3.8+ for integration tests.
- Administrator rights to run the packaged `9ns.service` on port 53. The desktop app runs as a normal user and previews on port 1053.

## Build

Build from an MSYS2 UCRT64 shell with CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, libssh, and nlohmann-json:

```bash
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(cygpath -m "$MSYSTEM_PREFIX")"
cmake --build build-win
```

On Linux, build natively with CMake, Ninja and the same pinned toolchain:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The standalone server/resolver can be built separately from the repository root with its checked-in server-only presets: `cmake --preset gcc16-cxx26`, then `cmake --build --preset gcc16-cxx26`, then `ctest --preset gcc16-cxx26 --output-on-failure`. See [docs/dnsserver/SERVER.md](docs/dnsserver/SERVER.md#quick-start) for the quick start and example configuration.

The full desktop build can produce `9ns_1.5.5_amd64.deb` or `9ns-1.5.5-1.x86_64.rpm` with `-DNS9_FORMAT=DEB` or `-DNS9_FORMAT=RPM` and `cpack`. The server-only preset builds its packages separately with `(cd build/gcc16-cxx26 && cpack -G DEB)` or `cpack -G RPM`; see [docs/dnsserver/RELEASE.md](docs/dnsserver/RELEASE.md) for server package contents and [CONTRIBUTING.md](CONTRIBUTING.md) for the desktop toolchain pin and packaging rules.

On Linux, [`scripts/setup-mxe-cross.sh`](scripts/setup-mxe-cross.sh) is no longer required for a native build; it remains for cross-building the Windows binary from Linux. See [CONTRIBUTING.md](CONTRIBUTING.md) for build, test, and packaging details.

## Configuration

On Windows, the application configuration is stored at `%ProgramData%\9NS\config.json`. On Linux, the service profile is `/etc/9ns/config.json` and the desktop preview is `~/.config/9ns/config.json`. Optional proxy settings and a complete example are documented in [`src/config/config.example.json`](src/config/config.example.json).

### First start and DNS settings

Finish the first-start wizard to save `"First start wizard": true` in `config.json`. Cancel leaves the file unchanged and the wizard returns on the next launch. If you already have a configuration without this marker, 9NS asks before replacing it. Saving and starting the engine are separate choices. The wizard adds an editable **Default** rule that starts as a catch-all (`*`) and uses the current default server or pool. It stays last and cannot be deleted in the Rules UI; new rules go above it.

In **Settings → DNS → Validation & Diagnostics**, **Test hostname** (`test_hostname`) defaults to `example.com`. The servers you test receive this name, so choose a public hostname. **Concurrent server checks** (`concurrent_server_checks`) defaults to 10 (range 1–64). In the Public Resolvers browser, checks above that limit wait for a free slot. Save before starting new manual tests; these settings do not control automatic Fastest-pool checks.

The **DNS Protection** group holds four opt-in settings (all default to `false`):

- `clear_dns_cache_on_change` clears the running desktop resolver's reply cache and attempts to clear the Windows DNS client cache after a changed configuration is saved, imported, or reloaded. Draft edits, failed writes, and saves that change nothing do not clear either cache. The Windows service has its own cache and reads saved settings on restart.
- `intercept_injected_dns` forces UDP port 53 through 9NS so third-party filters cannot inject DNS toward remote resolvers. Enforced by the optional NineNsFlt kernel DNS guard.
- `block_system_dns_tcp` blocks plain DNS over TCP from the system resolver to non-loopback destinations. Loopback stays allowed. Also enforced by the NineNsFlt driver.
- `captive_portal_and_local_bypass` detects captive portals and routes local names (and portal sign-in traffic) to the adapter's DNS for up to five minutes per portal session.

**Settings → General → Query Log** holds per-user display preferences (show/hide the Query Log and a default status filter). They are stored in user settings, not in `config.json`.

The resolver browser synchronizes with the official [DNSCrypt public resolvers and relays repository](https://github.com/DNSCrypt/dnscrypt-resolvers). User imports accept Markdown (`.md`/`.markdown`), CSV, and TXT files, up to 8 MiB; each record must include a valid `sdns://` stamp.

## Installation and removal

On Windows, the native setup wizard (`9NS-Setup-1.5.5.exe`) and the MSI package (`9NS-Setup-1.5.5.msi`) support installation, upgrades, repair, and uninstall. A portable ZIP is also published.

On Linux, install the distribution package with `sudo apt install ./9ns_1.5.5_amd64.deb` or `sudo dnf install ./9ns-1.5.5-1.x86_64.rpm` (an AppImage is available for other distributions). The package ships the desktop app (`/usr/bin/9ns`), the headless resolver (`/usr/libexec/9ns/9nsd`), and two systemd units. Nothing is enabled or started at install time: create `/etc/9ns/config.json` from the sample in `/usr/share/9ns/config.json`, then `sudo systemctl enable --now 9ns.service`. The separate `9ns-dns.service` is opt-in and points host DNS at the resolver.

For prerequisites, command-line options, data-retention behavior, and recovery notes, consult [install.md](docs/install/install.md).

## Donate

9NS is free, open-source software. If it has earned a place on your machine, a Bitcoin
donation keeps it maintained.

**BTC (Native SegWit / bech32):**

```
bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u
```

The same address is reachable in the app under **About 9NS** and from the **Donate**
button in the Public Resolvers browser.

---
## License

9NS is licensed under the GNU Affero General Public License v3.0. See [LICENSE](LICENSE) for details.
