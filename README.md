<div align="center">

<img src="src/resources/9ns-mark.svg" alt="9NS Logo" width="128" height="128">

# 9NS

**Advanced System DNS Client for Windows**

**English** · [العربية](docs/readme/README.ar.md) · [Deutsch](docs/readme/README.de.md) · [Español](docs/readme/README.es.md) · [فارسی](docs/readme/README.fa.md) · [Français](docs/readme/README.fr.md) · [हिन्दी](docs/readme/README.hi.md) · [Հայերեն](docs/readme/README.hy.md) · [日本語](docs/readme/README.ja.md) · [한국어](docs/readme/README.ko.md) · [Bahasa Melayu](docs/readme/README.ms.md) · [Русский](docs/readme/README.ru.md) · [Türkçe](docs/readme/README.tr.md) · [简体中文](docs/readme/README.zh_CN.md)

[![Platform](https://img.shields.io/badge/Platform-Windows%20%7C%20Linux%20(x64)-blue.svg)](#requirements)
[![C++](https://img.shields.io/badge/C%2B%2B-26-00599C.svg?logo=c%2B%2B)](#build)
[![Qt](https://img.shields.io/badge/Qt-6.12.1-41CD52.svg?logo=qt)](#build)
[![Protocols](https://img.shields.io/badge/Protocols-DoH%20%7C%20DoT%20%7C%20DoQ%20%7C%20ODoH%20%7C%20DNSCrypt-purple.svg)](#features)
[![License](https://img.shields.io/badge/License-AGPL%20v3-blue.svg)](LICENSE)

</div>

## Overview

**9NS** is a DNS client, proxy, and routing engine for Windows 10 and 11 (x64) and Linux (x86_64). It handles system DNS requests on local port 53 and routes them through configurable upstreams, encrypted transports, server pools, and filtering rules.

For installation, upgrades, unattended setup, repair, and removal, see the **[Installation and Uninstallation Guide](docs/install/install.md)**.

## Features

- **Encrypted DNS:** DNS over HTTPS (DoH), DNS over TLS (DoT), DNS over QUIC (DoQ), DNSCrypt, and Oblivious DoH (ODoH); plain DNS is also available.
- **Resolver selection:** Configure upstream servers and pools using failover, fastest-server, round-robin, or random selection.
- **Rules and filtering:** Route or block domains by pattern and query type; import hosts-formatted files and blocklists.
- **DNSSEC:** Validate secure upstream responses and report secure, insecure, bogus, or indeterminate results.
- **Privacy controls:** Dual-stack loopback, multi-homed leak mitigation, and a watchdog that can restore adapter DNS after an unexpected shutdown.
- **Query tools:** Browse live query history, inspect decoded and raw packet details, search and filter results, and review latency.
- **Resolver browser:** Search public resolvers and relays, benchmark latency, sort and filter entries, and import Markdown, CSV, or TXT lists. Imported lists replace the displayed catalog until refreshed from the web.
- **Optional integrations:** Run a Windows background service, enable the kernel DNS guard driver, or provide a loopback-only SOCKS/HTTP CONNECT forwarding proxy.

See [features.md](docs/features/features.md) for the full feature reference, including protocol details, interface tools, resolver imports, and proxy limitations.

## Requirements

### Windows

- Windows 10 or 11, 64-bit x64.
- Administrator rights to run the application because it manages local DNS and adapter settings.
- The optional kernel driver requires the Windows Driver Kit and a trusted signing certificate or test-signing configuration.

### Linux

- An x86_64 distribution with systemd (Debian, Ubuntu, Fedora and RHEL are the qualified targets).
- Qt 6.12.1, OpenSSL 3 with QUIC and HPKE, libsodium, libcurl and libsystemd.
- Administrator rights to run the packaged `9ns.service` on port 53. The desktop app runs as a normal user and previews on port 1053.

## Build

Build from an MSYS2 UCRT64 shell with CMake, Ninja, Qt 6.12.1, GCC 16.2.x, C++26, OpenSSL, libsodium, and nlohmann-json:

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

Build `9ns_1.5.1-1_amd64.deb` or `9ns-1.5.1-1.x86_64.rpm` with `-DNS9_FORMAT=DEB` or `-DNS9_FORMAT=RPM` and `cpack`. See [CONTRIBUTING.md](CONTRIBUTING.md) for the full toolchain pin and packaging rules.

On Linux, [`scripts/setup-mxe-cross.sh`](scripts/setup-mxe-cross.sh) is no longer required for a native build; it remains for cross-building the Windows binary from Linux. See [CONTRIBUTING.md](CONTRIBUTING.md) for build, test, and packaging details.

## Configuration

The application configuration is stored at `%ProgramData%\9NS\config.json`. Optional proxy settings and a complete example are documented in [`src/config/config.example.json`](src/config/config.example.json).

### First start and DNS settings

Finish the first-start wizard to save `"First start wizard": true` in `config.json`. Cancel leaves the file unchanged and the wizard returns on the next launch. If you already have a configuration without this marker, 9NS asks before replacing it. Saving and starting the engine are separate choices. The wizard adds an editable **Default** rule that starts as a catch-all (`*`) and uses the current default server or pool. It stays last and cannot be deleted in the Rules UI; new rules go above it.

In **Settings → DNS → Other config**, **Test hostname** (`test_hostname`) defaults to `example.com`. The servers you test receive this name, so choose a public hostname. **Concurrent server checks** (`concurrent_server_checks`) defaults to 10 (range 1–64). In the Public Resolvers browser, checks above that limit wait for a free slot. Save before starting new manual tests; these settings do not control automatic Fastest-pool checks.

This section also includes an opt-in DNS cache setting. The other three checkboxes are unavailable in this release; their existing values are preserved in `config.json`. All four values default to `false`:

- `clear_dns_cache_on_change` clears the running desktop resolver's reply cache and attempts to clear the Windows DNS client cache after a changed configuration is saved, imported, or reloaded. Draft edits, failed writes, and saves that change nothing do not clear either cache. The Windows service has its own cache and reads saved settings on restart.
- `intercept_injected_dns` is saved for future driver integration. It does not enable interception in this release.
- `block_system_dns_tcp` is saved for future Windows Filtering Platform integration. It does not enable TCP blocking or change existing guard behavior in this release.
- `captive_portal_and_local_bypass` is saved for future integration. The app does not detect captive portals or route local names to the network's DNS server through this setting in this release.

The resolver browser synchronizes with the official [DNSCrypt public resolvers and relays repository](https://github.com/DNSCrypt/dnscrypt-resolvers). User imports accept Markdown (`.md`/`.markdown`), CSV, and TXT files, up to 8 MiB; each record must include a valid `sdns://` stamp.

## Installation and removal

On Windows, the native setup wizard and command-line installer support installation, upgrades, repair, and uninstall.

On Linux, install the distribution package with `sudo apt install ./9ns_1.5.1-1_amd64.deb` or `sudo dnf install ./9ns-1.5.1-1.x86_64.rpm`. The package ships the desktop app (`/usr/bin/9ns`), the headless resolver (`/usr/libexec/9ns/9nsd`), and two systemd units. Nothing is enabled or started at install time: create `/etc/9ns/config.json` from the sample in `/usr/share/9ns/config.json`, then `sudo systemctl enable --now 9ns.service`. The separate `9ns-dns.service` is opt-in and points host DNS at the resolver.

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
