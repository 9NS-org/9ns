# Feature inventory — the parity contract

Prompt: **P14**, artefact 3. This file is the data source for the **P15** parity suite.
Rule: a row may be added, never silently removed. Deleting a row without deleting the feature *and*
saying so is the failure mode this file exists to prevent.

Every row names the file that implements it, so a parity test can assert against the code rather
than against prose. IDs are stable; a test should report the ID it failed on.

---

## 1. Configuration schema (CFG)

Serializer: `src/core/Config.cpp` (`toJson`, `loadConfig`), struct: `src/core/Config.h`.
Load accepts a missing file (defaults), rejects invalid JSON, and rejects values that fail
`validateConfig()` with a message naming the field.

### Root keys

| ID | Key | Default | Notes |
|---|---|---|---|
| CFG-01 | `test_hostname` | `example.com` | validated as a host name |
| CFG-02 | `concurrent_server_checks` | `10` | 1 … `Config::maxConcurrentChecks` (64) |
| CFG-03 | `listen_port` | `53` | 1 … 65535 |
| CFG-04 | `cache_entries` | `4096` | `0` disables the cache |
| CFG-05 | `min_ttl` | `0` | 0 keeps upstream TTL |
| CFG-06 | `max_ttl` | `86400` | caps upstream TTL |
| CFG-07 | `negative_ttl` | `60` | negative caching TTL |
| CFG-08 | `system_dns` | `false` | points adapter DNS at the engine |
| CFG-09 | `ipv6_loopback` | `true` | binds `::1` listeners when available |
| CFG-10 | `prevent_dns_leaks` | `true` | |
| CFG-11 | `clear_dns_cache_on_change` | `false` | flush cache when config changes |
| CFG-12 | `intercept_injected_dns` | `false` | `DnsPolicyGuard` |
| CFG-13 | `block_system_dns_tcp` | `false` | `DnsPolicyGuard` |
| CFG-14 | `captive_portal_and_local_bypass` | `false` | routes captive/local names to adapter DNS |
| CFG-15 | `dnssec_validation` | `true` | |
| CFG-16 | `dnssec_root_ds` | 3 root DS records | list of strings |
| CFG-17 | `autostart` | `false` | |
| CFG-18 | `close_to_tray` | `true` | |
| CFG-19 | `default_target` | empty | upstream or pool name; validated to exist |
| CFG-20 | `default_upstream` | empty | **legacy alias**, always written, `default_target` wins on load |
| CFG-21 | `upstreams` | `[]` | array, see §2 |
| CFG-22 | `pools` | `[]` | array, see §3 |
| CFG-23 | `rules` | `[]` | array, see §4 |
| CFG-24 | `log_file` | empty | file name inside the data folder; empty disables |
| CFG-25 | `log_level` | `info` | `error`, `info`, `debug` |
| CFG-26 | `First start wizard` | absent / `false` | **spelled with spaces and a capital F**; only written when true |
| CFG-27 | `forward_proxy` | object | see §5 |
| CFG-28 | `upstream_proxy` | object | see §6 |

Validation messages are part of the contract: each names the offending field and its allowed range.

### 5. `forward_proxy` (CFG-27)

| ID | Key | Default | Omission rule |
|---|---|---|---|
| CFG-27a | `enabled` | `false` | written only when true |
| CFG-27b | `port` | `1080` | written when not 1080 |
| CFG-27c | `username` | empty | written when non-empty |
| CFG-27d | `password` | empty | written when non-empty |
| CFG-27e | `max_clients` | `128` | 1 … 1024 |
| CFG-27f | `idle_timeout_s` | `120` | written when not 120 |
| CFG-27g | `allow_plain_http` | `true` | written only when false |

### 6. `upstream_proxy` (CFG-28)

| ID | Key | Default | Notes |
|---|---|---|---|
| CFG-28a | `enabled` | `false` | |
| CFG-28b | `type` | `socks5` | SOCKS5 and HTTP CONNECT |
| CFG-28c | `address` | empty | |
| CFG-28d | `port` | `0` | |
| CFG-28e | `username` | empty | |
| CFG-28f | `password` | empty | |

---

## 2. Upstreams (UP)

| ID | Feature | Detail | Evidence |
|---|---|---|---|
| UP-01 | Transport `plain` | UDP/TCP to address:port | `transports/PlainUpstream.cpp` |
| UP-02 | Transport `doh` | HTTPS DNS message, bootstrap IPs | `transports/DohUpstream` |
| UP-03 | Transport `dot` | TLS stream, port 853 default | `transports/DotUpstream.cpp` |
| UP-04 | Transport `doq` | QUIC stream framing | `transports/DoqUpstream.cpp` |
| UP-05 | Transport `dnscrypt` | via stamp | `transports/DnsCryptUpstream.cpp` |
| UP-06 | Transport `odoh` | Oblivious DoH with relay in `proxy` | `transports/OdohUpstream.cpp` |
| UP-07 | Transport `doh3` | **validated and saved, then refused at runtime** with "not implemented in this build" | `transports/Upstream.cpp` |
| UP-08 | `nextdns` rejection | must keep rejecting with the removal message | `transports/Upstream.cpp` |
| UP-09 | DNS stamp expansion | DoH/ODoH/DoQ/DNSCrypt stamps resolve into a transport; relay stamp in a server field is an error | `transports/Stamp.cpp` |
| UP-10 | Per-upstream keys | `name`, `type`, `address`, `port`, `sni`, `tls_verify`, `proxy`, `bootstrap_ips`, `stamp`, `edns` | `Config.cpp` |
| UP-11 | Public presets | Cloudflare, Google, Quad9 (DoH+DoT) and AdGuard DoH | `Config.cpp::publicDnsPresets` |
| UP-12 | Reachability test | RTT per upstream with `test_hostname`, concurrency bounded | `transports/UpstreamPing.cpp`, `ui/ResolverJobs.cpp` |
| UP-13 | Channel trust | `tls_verify=false` is *not* authenticated; plain and ODoH relay are not authenticated | `Upstream::isAuthenticatedChannel` |

---

## 3. Pools (POOL)

| ID | Feature | Detail |
|---|---|---|
| POOL-01 | Strategies | `failover`, `round_robin`, `fastest`, `random` — all four must stay selectable |
| POOL-02 | Membership | `servers` holds upstream names; unknown names are a validation error |
| POOL-03 | Fastest | measured latencies, refreshed on an interval |
| POOL-04 | Failover reporting | the answering server's name reaches the query log (`usedServer`) |

---

## 4. Rules (RUL)

| ID | Feature | Detail |
|---|---|---|
| RUL-01 | Actions | `process`, `block`, `bypass`, `local` |
| RUL-02 | Block modes | `nxdomain`, `null_ip`, `refused`, `drop` |
| RUL-03 | Masks | `*`, `*.example.com`, plain names; `hostnames` list plus legacy `pattern` |
| RUL-04 | DNSSEC modes | `default`, `force`, `ignore` |
| RUL-05 | Query-type filter | e.g. `A`, `AAAA`, `PTR` |
| RUL-06 | Hosts file | per-rule `hosts_file` path |
| RUL-07 | Local answer | `local_ip` returned for `local` |
| RUL-08 | Precedence | first match wins; the last rule is the protected default rule (`is_default_rule`) |
| RUL-09 | Interface binding | `interface_guid` is parsed and **rejected by validation** as unsupported |
| RUL-10 | Legacy field | `upstream` maps to `target` |

---

## 5. EDNS (ED)

| ID | Feature | Detail |
|---|---|---|
| ED-01 | `enabled`, `payload_size` (512…4096, default 1232) |
| ED-02 | `client_subnet` with `client_subnet_v4` (24) and `client_subnet_v6` (56) prefixes |
| ED-03 | `nsid` |
| ED-04 | `cookies` |
| ED-05 | Custom `options`: code 1…65535, even-length hex value ≤ 4096 chars |

---

## 6. Wire and resolver behaviour (WIRE)

| ID | Behaviour |
|---|---|
| WIRE-01 | Query parse requires exactly one question; malformed packets get no reply (dropped) |
| WIRE-02 | Response acceptance checks id **and** echoed question |
| WIRE-03 | UDP replies honour the client's EDNS size clamped to 512…4096; larger answers are sent truncated with TC, and the client retries over TCP |
| WIRE-04 | TCP framing is a 2-byte length prefix; one query per connection, then close |
| WIRE-05 | Error responses carry the query id and question |
| WIRE-06 | `null_ip` returns `0.0.0.0`/`::` with NOERROR; `refused` sets rcode 5; `drop` answers nothing |
| WIRE-07 | TTL rewrite: min/max clamps, age subtraction on cache hits, negative TTL for NXDOMAIN |
| WIRE-08 | DNSSEC: validated verdicts `Secure`/`Bogus`/`Indeterminate`, `force`/`ignore` overrides, root DS set |
| WIRE-09 | Cache partitions on CD/DO flags, EDNS payload size and an OPT-options hash, so contexts never mix |
| WIRE-10 | Bogus replies are never cached; provenance is re-evaluated at retrieval |
| WIRE-11 | Captive-portal/local bypass routes certain names to adapter DNS and records the target as "Adapter DNS" |
| WIRE-12 | Lookup verdicts for the forwarding proxy: `Allowed`, `PartialAllowed`, `Blocked`, `NotFound`, `Failed`, with IPv4 before IPv6 ordering |

---

## 7. User interface (UI)

| ID | Surface | Evidence |
|---|---|---|
| UI-01 | Pages: Overview, Query Log, Servers & Pools (servers + pools tabs), Rules, System Log, Settings | `ui/pages/*` |
| UI-02 | Page shortcuts: Ctrl+1 Query Log, Ctrl+2 Servers, Ctrl+3 Pools, Ctrl+4 Rules, Ctrl+6 System Log | `MainWindow.cpp` |
| UI-03 | File menu: Save (Ctrl+S), Import (Ctrl+O), Export, About, Reload, Exit (Ctrl+Q) | `MainWindow.cpp` |
| UI-04 | Config menu: Flush cache (Ctrl+Shift+F), Public resolvers (Ctrl+R), Wizard, Add server/pool/rule | `MainWindow.cpp` |
| UI-05 | Logs menu: view query/system log, clear query log, open logs & data folder | `MainWindow.cpp` |
| UI-06 | Service menu: install/uninstall service, enable/disable autostart, minimise to tray | `MainWindow.cpp` |
| UI-07 | Tray icon with restore/quit, close-to-tray behaviour | `MainWindow.cpp` |
| UI-08 | Footer metrics: refresh every 1000 ms (qps, cache hits, uptime …) | `MainWindow.cpp::metricsTimer_` |
| UI-09 | Footer messages auto-clear after 5000 ms | `MainWindow.cpp::footerMessageTimer_` |
| UI-10 | Query log columns, in order: Time, Client, Domain, Type, Target, Action, Rcode, Latency, DNSSEC | `ui/QueryLogModel.h` |
| UI-11 | Query log sorting by timestamp/latency metrics, not display strings; action filter role | `QueryLogModel::SortRole` |
| UI-12 | Query log retention: 5000 rows, oldest evicted | `QueryLogModel` constructor |
| UI-13 | Query log display preference: show/hide and default status filter, stored per user | `ui/QueryLogSettings.h` (`queryLog/enabled`, `queryLog/statusFilter`) |
| UI-14 | Query details dialog: record tree, hex pane, filter | `ui/QueryDetailsDialog.cpp` |
| UI-15 | Servers & Pools tables: tri-state select-all, id-bound selection surviving sort, typed sorting, resizable/persistent columns, bulk delete with confirmation and skip list, bulk test with per-row progress and summary | `ui/SelectableTable.cpp`, pages |
| UI-16 | Dialogs: server, pool, rule, wizard, public resolvers, donate, about | `ui/*.h` |
| UI-17 | Public resolver import: markdown/CSV/stamp parsing, 8 MiB cap, cache | `web/PublicResolversLoader.cpp`, `ui/PublicResolverImport.cpp` |
| UI-18 | Settings tabs: General, DNS, inbound proxy, outbound proxy, policy | `ui/pages/SettingsPage.cpp` |
| UI-19 | Config draft semantics: dirty tracking, load-error guard, import/export, reload | `ui/ConfigSession.cpp` |
| UI-20 | Themes and fonts per platform | `ui/Theme.cpp` |
| UI-21 | All 13 translations offered in Settings; language choice applies without restart | `ui/Localization.cpp`, `translations/*.ts` |

---

## 8. Logging (LOG)

| ID | Behaviour |
|---|---|
| LOG-01 | Levels `error`, `info`, `debug`; filtering by `log_level` |
| LOG-02 | Line format `YYYY-MM-DD HH:MM:SS [level] message`, control characters replaced by `?` so a crafted DNS name cannot forge a line |
| LOG-03 | File in the data folder, append mode, rotated to `<name>.1` at 5 MiB |
| LOG-04 | Sink receives each formatted line (used by the System Log page) |
| LOG-05 | Query log events carry action (`Resolved`, `Cached`, `Blocked`, `Local`, `Error`, `Bogus`), target, used server, rcode, latency, DNSSEC status, request and response payloads |

---

## 9. Command line (CLI)

| ID | Entry point | Switches |
|---|---|---|
| CLI-01 | `9ns` (Windows GUI/service host) | `--service`, `--quiet`, `--install-service`, `--uninstall-service`, `--start-service`, `--stop-service`, `--enable-service-autostart`, `--disable-service-autostart`, `--restore-dns`, `--dns-watchdog <pid> <started>` |
| CLI-02 | `9ns` (Linux GUI) | `--version` |
| CLI-03 | `9nsd` | `--check <config.json>`, `--serve <config.json>`, `--version`; usage text on stderr |
| CLI-04 | Installer | `/desktop`, `/startmenu`, `/service`, `/driver`, `/launch`, `/keepdata`, `/silent`, `/acceptlicense`, `/uninstall`, `/repair`, `/dir=`, `/log=`, `/help`, `/?`; duplicate and unknown options are errors |

---

## 10. Service and installer operations (SVC)

| ID | Operation |
|---|---|
| SVC-01 | Install/uninstall the Windows service, start/stop it, set or clear automatic start |
| SVC-02 | Service state is polled every 200 ms while an operation is in flight; operations time out at 60 s with a 30 s wait hint |
| SVC-03 | Adapter DNS is backed up to `dns-backup.json` and restored on stop, crash recovery or `--restore-dns` |
| SVC-04 | Installer modes: install, repair, uninstall, with keep-data |
| SVC-05 | Installer creates shortcuts, optional service, optional driver, optional launch, silent mode, licence acceptance |
| SVC-06 | The installer is elevated and validates destinations through the protected-path policy |

---

## 11. Packaging and on-disk state (PKG, DISK)

| ID | Item |
|---|---|
| PKG-01 | Linux: `9ns`, `9nsd` in `libexec/9ns`, systemd units `9ns.service` and `9ns-dns.service`, `9ns-dns` helper, desktop file, icon, `config.json` sample |
| PKG-02 | Windows: MSI and Inno Setup definitions, app manifest requiring elevation, driver package definitions |
| PKG-03 | `VERSION` drives the build version; the release workflow refuses a tag that disagrees with it |
| DISK-01 | Windows data folder `%ProgramData%\9NS`, fail-closed trust check before any file access |
| DISK-02 | `config.json` and `dns-backup.json` in the data folder; `9nsd` accepts only `--check`/`--serve` with a path ending in `config.json` |
| DISK-03 | Log file and its `.1` rotation |
| DISK-04 | Per-user QSettings under organisation `9NS`, application `9NS` |

---

## 12. Numbers that are features (NUM)

These are defaults users rely on and that a CPU- or memory-driven "tuning" must not silently change.

| ID | Constant | Value | Evidence |
|---|---|---|---|
| NUM-01 | Worker threads | 4 | `Proxy.cpp` |
| NUM-02 | Queue bound | 256 jobs, excess dropped and logged | `Proxy.cpp` |
| NUM-03 | Max UDP payload | 4096; accepted query ≤ 4096 | `Proxy.cpp` |
| NUM-04 | Max TCP message | 65535 | `Proxy.cpp` |
| NUM-05 | Cache default | 4096 entries | `Config.h` |
| NUM-06 | Query log retention | 5000 rows | `QueryLogModel` |
| NUM-07 | Forward proxy clients | 128 default, 1024 max | `Config.h` |
| NUM-08 | Forward proxy idle timeout | 120 s | `Config.h` |
| NUM-09 | Log rotation | 5 MiB | `Logger.cpp` |
| NUM-10 | Footer metrics cadence | 1000 ms | `MainWindow.cpp` |
| NUM-11 | Footer message lifetime | 5000 ms | `MainWindow.cpp` |
| NUM-12 | Service poll interval | 200 ms | `WindowsService.cpp` |
| NUM-13 | Service operation timeout | 60 s | `WindowsService.cpp` |
| NUM-14 | Public resolver list cap | 8 MiB, both network and cache | `PublicResolversLoader.h` |
| NUM-15 | Concurrent server checks | 10 default, 64 max | `Config.h` |

---

## 13. How the parity suite should consume this file

1. One test per section, each reporting the failed **ID**.
2. Config tests enumerate the key set from §1 and assert both directions: every key is read, and
   every read key is written back.
3. Transport tests construct each §2 row from configuration and complete one exchange against a
   fake loopback peer; §2 UP-07 and UP-08 assert the *error message*, not success.
4. Policy tests drive §4 and §6 tables over a fixed query corpus.
5. UI tests assert counts and labels from §7, especially column order (UI-10) and the shortcut table
   (UI-02 … UI-06).
6. §12 is asserted as constants, so a performance change that halves a buffer or shortens a timeout
   fails the suite instead of quietly shipping.
