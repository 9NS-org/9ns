# Architecture

## Overview

`src/dnsserver` builds the Linux-only companion server used by the desktop
app's Personal DNS Servers feature. It is a small, loopback-friendly DNS
forwarder with a typed YAML configuration (`schema_version: 35`), a DNS
service (`dnssvc`) and a local Unix-socket control service (`ctlsvc`). There is
no HTTP listener, web UI, DHCP server, query log, or terminal dashboard.

The desktop app's headless local resolver is a different program: `9nsd`
(`src/linux/Daemon.cpp`, `src/linux/Main.cpp`). Do not confuse the two.

## Target graph (enforced)

```text
                 ┌─────────────────────────────────────────────┐
                 │ 9ns (nine_server, src/dnsserver/app/main.cpp) │
                 └──────────────────────▲──────────────────────┘
                                        │
                                    nine_core
                                        │
                                    nine_dns  (leaf)
```

| Target | Sources | Links | Role |
| --- | --- | --- | --- |
| `nine_dns` | `src/dnsserver/dns/{dns,dnssec,net}.cpp` | OpenSSL, Threads | Leaf primitives: IP/address types, DNS wire codec, DNSSEC validation. No config or service knowledge. |
| `nine_core` | `src/dnsserver/core/**/*.cpp` (see below) | `nine_dns`, OpenSSL, Threads | Typed config, config manager, DNS service, control socket, JSON/log/version helpers, atomic file writes. |
| `9ns` (`nine_server`) | `src/dnsserver/app/main.cpp` | `nine_core` | Composition root: CLI, daemon lifecycle, `SIGHUP` refresh, `personal` client. |
| `9nsd`/`9ns` desktop | `src/linux/`, `src/ui/` | Qt | Not part of `src/dnsserver`; the desktop app deploys the `9ns` binary from `src/dnsserver`. |

`cmake/ArchitectureChecks.cmake` fails configure if the link direction is
violated, and allow-lists the headers that `nine_dns` sources may include:
`core/net`, `core/service`, and `dns/{dns,dnssec}`. Register each `.cpp` below
`src/dnsserver/` exactly once; configuration rejects missing and duplicate
registrations.

Within `nine_core`, headers live in `config/`, `core/` (`json`, `log`,
`net`, `service`, `version`), `dns/` (none beyond the leaf) and
`util/`. The two public include roots are, in order:

1. `src/dnsserver/`
2. `src/dnsserver/core/`

Use logical includes such as `config/schema.hpp`, `service/ctlsvc.hpp` and
`net/dnsserve.hpp`. The same key must resolve under exactly one root. See
[PUBLIC_HEADERS.md](PUBLIC_HEADERS.md).

## Request flow

```text
main.cpp ──parse_options──► configmgr::Manager::create (read + validate YAML)
   │                              │
   │                              └─► dnssvc::Service (UDP/TCP listeners,
   │                                    upstream plain/udp/dns/tcp, cache,
   │                                    ratelimit, queue limit, DNSSEC, DNS64)
   │                              └─► ctlsvc::Service (<config dir>/control.sock)
   │                                     ├─ health / info
   │                                     ├─ settings.get
   │                                     └─ settings.patch_dns ─► Manager::restart_dns
   └─ sigwait(SIGINT/SIGTERM/SIGHUP) ─► shutdown (or refresh() on SIGHUP)
```

`configmgr::Manager` owns the DNS service, persists the typed config back to
YAML on updates through `renameio` (atomic rename, mode `0600`), and keeps the
control service in the same process. There are two update paths:

- On `SIGHUP`, `refresh()` builds a candidate manager before stopping either
  service. If candidate startup fails, it tries to restart both old services.
  This does not undo edits to the YAML file.
- For `settings.patch_dns`, `Manager::replace_dns` validates the merged config
  before stopping DNS. It starts the replacement before writing the file.
  If shutdown, startup or persistence fails, it restores the in-memory settings
  and tries to restart the old DNS service. The control socket stays available.

Both paths report the original error and any rollback failure.

## DNS service (`dnssvc`)

`src/dnsserver/core/service/dnssvc.cpp` binds UDP and TCP sockets for each entry in `dns.addresses`
(`bind_socket`). Query handling (`handle_query`) does:

1. DNS wire validation, question parsing, `refuse_any` check and per-client
   rate limiting.
2. Cache lookup when `cache_enabled && cache_size > 0`.
3. Upstream selection (`fastest`, `load_balancing`, `parallel`) and forwarding
   over plain UDP/TCP. Upstream schemes are restricted to plain addresses,
   `udp://`, `dns://` and `tcp://` (`validate_upstream_address`).
4. Optional DNSSEC validation from configured or built-in root anchors.
5. Optional DNS64 synthesis for `AAAA` queries with `dns.addresses`/`dns.dns64_prefixes`.

There is no hosts-file override, nftables firewall integration, TLS listener,
or DoH/DoQ/DNSCrypt listener.

## Control service (`ctlsvc`)

`src/dnsserver/core/service/ctlsvc.cpp` owns a single-threaded accept loop on a
Unix-domain socket. It reads one newline-terminated JSON request (max
`kMaxRequestBytes` = 1 MiB), calls `handle_request`, and writes one JSON line
(max `kMaxResponseBytes` = 4 MiB). The socket path is derived as
`parent_path(config_file) / "control.sock"`; an existing stale socket is
removed, while a live socket or a non-socket path makes startup fail. On
shutdown the socket file is removed.

Allowed operations: `health`, `info`, `settings.get`, `settings.patch_dns`.
The client side is `9ns --config <file> personal ...` in `app/main.cpp`; it
runs before daemon startup and connects to the same derived socket path. The
protocol is documented in [API.md](API.md).

## Configuration model

`src/dnsserver/core/config/config.hpp` defines `Config`:

- `dns` (`DnsConfig`): `upstream_mode`, `addresses`, `bootstrap_dns`,
  `upstream_dns`, `dns64_prefixes`, `upstream_timeout`, `ratelimit`,
  `cache_size`, `queue_limit`, `dnssec`, `dnssec_trust_anchors`,
  `bootstrap_prefer_ipv6`, `refuse_any`, `use_dns64`.
- `log` (`LogConfig`): `verbose`.
- `schema_version` (int64, default 0).

The YAML parser is the subset parser in `core/config/config.cpp`; unknown keys
(including `http`, which old deployed configs contain) are ignored.
`config_from_json` requires `dns` and `log`. Writing settings emits only `dns`,
`log` and `schema_version`; `http` is dropped on the first settings write.
`schema_version` 35 is canonical in `src/dnsserver/core/config/schema.hpp`
(`nine::configmgr::kLastSchemaVersion`).

## Cross-cutting infrastructure

- **Errors:** `nine::Result<T>` = `std::expected<T, std::string>`.
- **JSON:** hand-written `nine::Json` value type (`core/json.hpp`,
  `core/json.cpp`) with depth/value limits (`kMaxDocumentDepth = 128`,
  `kMaxDocumentValues = 1'000'000`).
- **Logging:** `nine::Logger` (`core/log.hpp`/`core/log.cpp`) writing to
  `stdout`, `stderr`, `syslog` or a file via `Logger::create_for_destination`;
  child contexts with `.with("component")`, structured `{key,value}` fields.
- **Atomic file replacement:** `nine::renameio` (`core/util/renameio.cpp`),
  used by config writes.

## Tests and quality gates

The server-only preset registers 14 CTest entries: unit suites for the harness,
byte LRU cache, `dnssvc`, `dnsserve`, `ctlsvc`, DNS golden vectors and DNSSEC
denial vectors; four CMake architecture/include checks; deterministic fuzz
smoke; benchmark-harness tests; and the Python integration smoke test against
the real binary. Details: [TESTING.md](TESTING.md).

## Known limitations

1. Upstreams are limited to plain/`udp://`/`dns://`/`tcp://`; encrypted
   upstreams are not implemented.
2. The managed server exposes one management channel: the local Unix socket.
   Remote management is expected to be carried by the desktop app's SSH
   channel (`ssh.execute`).
3. Cache, DNSSEC and DNS64 are optional and disabled by default unless set in
   the config.
