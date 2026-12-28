# 9NS Feature Reference

**English** · [العربية](features.ar.md) · [Deutsch](features.de.md) · [Español](features.es.md) · [فارسی](features.fa.md) · [Français](features.fr.md) · [हिन्दी](features.hi.md) · [Հայերեն](features.hy.md) · [日本語](features.ja.md) · [한국어](features.ko.md) · [Bahasa Melayu](features.ms.md) · [Русский](features.ru.md) · [Türkçe](features.tr.md) · [简体中文](features.zh_CN.md)

9NS is a system DNS client, proxy, and routing engine for Windows and Linux. It listens for system DNS traffic on local port 53 and routes requests through configured upstreams, pools, rules, and optional security integrations. This page describes the application’s main capabilities; see [README.md](../../README.md) for the project overview and [install.md](../install/install.md) for installation, repair, and removal instructions.

## DNS protocols and resolver stamps

9NS supports these upstream protocols:

- **Plain DNS:** Traditional UDP and TCP on port 53, with fallback and timeout controls.
- **DNS over HTTPS (DoH):** Encrypted DNS over HTTP/2. Configurable bootstrap IPs can avoid a DNS bootstrap dependency when reaching a resolver by hostname.
- **DNS over HTTPS 3 (DoH3):** DoH over HTTP/3. The `doh3` type is validated and saved, but reports "not implemented in this build" until an HTTP/3 client ships; use `doh` or `doq` until then.
- **DNS over TLS (DoT):** TLS on TCP port 853, with Server Name Indication (SNI) and platform trust-store verification.
- **DNSCrypt v2:** Authenticated, encrypted DNS using DNSCrypt v2.
- **Anonymized DNSCrypt:** Two-hop DNSCrypt routing through relays. DNS stamps use protocol identifier `0x81`.
- **Oblivious DoH (ODoH):** HPKE-encrypted queries sent through ODoH relays so the target and relay divide knowledge of the client and query. Stamps use identifier `0x85`; direct-to-target operation is also supported where configured.
- **DNS over QUIC (DoQ):** QUIC streams over UDP port 853, using TLS 1.3 and ALPN `doq`.

DNS stamps (`sdns://`) can be imported and decoded across supported encrypted protocols. Resolver protocol information is derived from the stamp.

## Upstreams, pools, and balancing

Configure individual upstream servers, group them into pools, and choose a default target. Pool strategies include:

- **Failover:** Try servers in priority order, moving to another server when one fails.
- **Fastest:** Prefer the server with the lowest measured round-trip latency.
- **Round robin:** Distribute requests evenly across healthy members.
- **Random:** Select among active pool members randomly.

The DNS Servers and Pools tabs support inline upstream tests and pool management. Both tables share a checkbox column with a tri-state select-all header, typed sorting, and resizable columns whose widths and order persist. Selection is bound to stable business ids, so it survives sorting and rebuilds. Bulk **Delete** (with confirmation, a dependent-aware skip list, and a result report) is available on both tables. Bulk **Test** is available on the DNS Servers table (per-row progress, kept selection, and a summary naming every failure). Manual tests here, in the server editor, and in the Public Resolvers browser send an A query for **Test hostname**. Set it in **Settings → DNS → Validation & Diagnostics** (`test_hostname`; default `example.com`). Use a public DNS name without a trailing dot. **Concurrent server checks** (`concurrent_server_checks`) limits how many browser checks run at once: 10 by default, configurable from 1 to 64. Extra checks queue rather than being skipped. Save settings before testing. Automatic **Fastest** pool checks still use `example.com` and do not use the manual concurrency limit.

### Per-upstream EDNS options

Each DNS server can carry its own EDNS settings (JSON key `edns`):

- **Enable EDNS options** (`enabled`) — turns the block on for that upstream.
- **UDP payload size** (`payload_size`) — 512–4096, default 1232.
- **Client subnet (ECS)** (`client_subnet`) — with IPv4 prefix length 0–32 (default 24) and IPv6 prefix length 0–128 (default 56).
- **NSID** (`nsid`) — requests the server identity option.
- **Cookies** (`cookies`) — enables DNS cookies.
- **Custom options** (`options`) — a list of `{ "code": 1–65535, "hex": "..." }` entries.

Validation rejects payload sizes outside 512–4096, prefix lengths outside their ranges, option codes outside 1–65535, duplicate option codes, and custom codes that collide with the dedicated NSID (3), ECS (8), or cookie (10) toggles. EDNS payload size and options participate in the reply-cache key.

## Rules, hosts files, and filtering

The rules engine evaluates rules in order, using the first matching rule. Patterns support wildcards such as `*.example.com`, `*`, and `ad*.domain.org`; in the rule editor, separate hostnames with semicolons or newlines.

Rules can be constrained by DNS query type (such as A, AAAA, PTR, or ANY). Interface-bound rules are not supported by the loopback proxy. Actions include:

- **Process:** Route the query to a chosen upstream or pool.
- **Block:** Return NXDOMAIN, a null IP (`0.0.0.0` or `::`), REFUSED, or silently drop the request.
- **Bypass:** Resolve directly through the system network adapter rather than the configured proxy path.
- **Local:** Return a configured static IPv4 or IPv6 address.

Hosts-formatted files and blocklists can be imported into the rules workflow.

Finishing the first-start wizard creates a **Default** rule at the bottom. It initially matches `*` and uses the global default server or pool. You can edit the rule and choose an explicit target, but you cannot delete or move it in the Rules UI. New rules, including those created from the Query Log, are inserted above it. In JSON, the wizard stores `"First start wizard": true` and marks the final rule with `"is_default_rule": true`. For a completed configuration missing a marked rule, 9NS adds one when it loads the file.

## DNSSEC validation

For supported secure upstream responses, 9NS validates the Authenticated Data (AD) bit and checks RRSIG validity against inception and expiration times. Results are reported as **Secure**, **Insecure**, **Bogus**, or **Indeterminate**. Bogus replies are returned as SERVFAIL to avoid accepting responses that fail validation.

## Privacy, adapter DNS, and recovery

9NS configures dual-stack loopback DNS addresses (`127.0.0.1` and `::1`) on active network adapters and mitigates Windows multi-homed DNS leaks by managing the `DisableSmartNameResolution` policy.

An isolated crash-recovery watchdog monitors the main proxy and can restore original adapter DNS settings after an unexpected termination. The application also provides an explicit DNS restoration command, `9ns.exe --restore-dns`.

## DNS policy options

**Settings → DNS → DNS Protection** holds four opt-in settings (all default to `false`). The first is a cache behavior; the other three are Windows-only policy options:

- **Clear DNS cache when the configuration is saved** (`clear_dns_cache_on_change`) — flushes the running desktop resolver's reply cache and attempts to clear the Windows DNS client cache after a changed configuration is saved, imported, or reloaded.
- **Intercept DNS packets injected by third-party filters** (`intercept_injected_dns`) — forces UDP port 53 through 9NS so filters cannot inject DNS toward remote resolvers. Enforced by the optional NineNsFlt kernel DNS guard driver.
- **Block plain DNS over TCP from the system resolver** (`block_system_dns_tcp`) — blocks TCP port 53 to non-loopback destinations (loopback is excluded so 9NS itself keeps working). Also enforced by the NineNsFlt driver.
- **Detect captive portals and bypass local DNS** (`captive_portal_and_local_bypass`) — local names and, during portal sign-in, other DNS queries go to the active adapter’s DNS server (unencrypted) for up to five minutes per portal session, without touching configured upstreams or the reply cache.

## Interface and diagnostics

Primary navigation is a collapsible sidebar with three destinations: **Logs**, **DNS**, and **Settings**. The toggle switches between icon+title and icons only and is remembered across sessions. Each destination groups related work behind form tabs. Keyboard shortcuts jump straight to a tab (`Ctrl+1`–`Ctrl+6`):

| Shortcut | Destination | Tab |
| --- | --- | --- |
| `Ctrl+1` | Logs | Query Log |
| `Ctrl+2` | DNS | DNS Servers |
| `Ctrl+3` | DNS | Pools |
| `Ctrl+4` | DNS | Rules |
| `Ctrl+5` | Settings | (current Settings tab) |
| `Ctrl+6` | Logs | System Log |

- **[Personal DNS Servers](../dnsserver/SERVER.md):** Deploy and manage a Linux resolver over SSH.
- **DNS Checker:** Enter a URL or hostname while the 9NS engine is running. Export answers to CSV. PTR lookups use the addresses returned by A and AAAA queries.
- **Logs → Query Log:** Bounded query history with domain search (`Ctrl+F`), status filtering, numeric latency sorting, and right-click actions to block, bypass, or inspect. The log display and its default status filter can be changed in **Settings → General → Query Log**.
- **Logs → System Log:** Search the latest 5,000 diagnostic messages with Ctrl+F, filter by level, and copy matching entries. Scroll up to pause automatic scrolling or select **Latest** to resume. **Clear Log** clears the in-memory history only.
- **DNS → DNS Servers:** Upstream resolvers, default target, and inline latency tests. Checkbox selection with a tri-state select-all header, bulk delete (both tables) and bulk test (servers) with per-row results, and per-server EDNS and DoH3 options. **Public Resolvers** opens the browser for search, benchmark, and import.
- **DNS → Pools:** Groups of DNS servers with failover, fastest-server, round-robin, or random strategies. Search pool members by name or protocol and select or clear all members at once.
- **DNS → Rules:** First-match routing and blocking rules, with keyboard reordering.
- **Settings:** Four tabs — *General* (language, background operation, logging, Query Log display), *DNS* (grouped as *Listener & Cache*, *System Integration*, *DNS Protection*, and *Validation & Diagnostics*), *Proxies* (inbound local forwarding and outbound DNS proxy), and *Windows Service*.

The status bar shows live query totals, blocked queries, queries per second, and the cache hit rate.

The DNS Query Inspector separates the event summary, request, and response. It shows decoded fields—including CNAME targets, MX preference and exchange, and SRV priority, weight, port, and target—alongside raw hexadecimal data. Missing and malformed packet sections are identified explicitly. Users can search decoded fields and filter packet hex, ASCII, and offset lines; hex filtering is debounced and highlights the first match on each visible line.

## Public resolver and relay browser

The browser synchronizes with the official [DNSCrypt resolvers repository](https://github.com/DNSCrypt/dnscrypt-resolvers), including public resolvers, relays, ODoH servers, and ODoH relays. It supports search by name, country, and protocol; capability filters for DNSSEC, no logs, and no filter; and live RTT benchmarking. Click a row or its checkbox to select it, or use Ctrl/Shift-click to select multiple rows. Latency sorts numerically by default and is indicated with threshold-based colors.

Users can import resolver or relay lists from Markdown (`.md` or `.markdown`), CSV, and TXT files up to 8 MiB. Imports replace the currently displayed catalog; **Refresh from Web** restores the built-in repository list. Items with malformed stamps are marked **Invalid** in the browser, and importing an invalid stamp into the resolver configuration is rejected. Relay stamps are not accepted as standalone resolver upstreams. The browser also supports one-click server import and server-pool generation.

The importer accepts case-insensitive extensions, with or without a leading dot, and strips a leading UTF-8 byte-order mark. Markdown entries use `##` headings and a stamp on its own line. CSV recognizes normalized header names (case, spaces, underscores, and hyphens are ignored), including `stamp` and aliases such as `sdns` or `resolverstamp`; headerless rows are also accepted when a field begins with `sdns://`. Quoted CSV fields can contain commas, doubled quotes, and line breaks. Optional capability fields and descriptions can provide DNSSEC, no-log, and non-filtering flags. TXT files ignore blank lines and lines beginning with `#` or `//`; a stamp may appear by itself or after an entry name. A TXT file containing Markdown `##` headings is parsed as Markdown.

Read and parse failures use stable `ListErrorCode` values rather than requiring the UI to match English diagnostic text. The codes distinguish the 8 MiB size limit, empty input, read failure, a read that makes no progress, an unterminated quoted CSV field, no entries, and an unsupported extension. The UI localizes these known conditions and retains OS-provided read detail as supplemental text. File-open failures from `QFile::open()` still display Qt's `errorString()` directly; they are not yet classified through this enum.

## Windows background service

9NS can run as a Windows background service when no user is logged in. Service commands include:

```cmd
9ns.exe --install-service
9ns.exe --uninstall-service
9ns.exe --start-service
9ns.exe --stop-service
9ns.exe --enable-service-autostart
9ns.exe --disable-service-autostart
9ns.exe --service
```

Disabling automatic startup changes the service to Manual; it does not stop an already running service or prevent a later explicit start. Start and stop commands wait for the Service Control Manager to confirm the requested state. For installation component choices and service upgrade behavior, see [install.md](../install/install.md).

## Linux resolver daemon and systemd units

On Linux the packaged payload includes a headless resolver (`9nsd`) and two systemd units. Nothing is enabled or started by package installation.

- **`9ns.service`** runs `9nsd` as a dynamic unprivileged user with `CAP_NET_BIND_SERVICE` and reads `/etc/9ns/config.json` through a systemd credential. Validate a profile with `9nsd --check /etc/9ns/config.json`.
- **`9ns-dns.service`** is opt-in and points host DNS at the resolver by writing `/etc/9ns/dns-override.conf`. It refuses to touch any file it did not create; stop it to restore previous resolver behaviour.

The desktop application writes its own preview configuration to `~/.config/9ns/config.json` and listens on port 1053, so it never conflicts with the service. Only `system_dns: true` in the service profile requests system routing.

## Optional kernel DNS guard driver

The NineNsFlt Windows Filtering Platform callout driver blocks DNS traffic (UDP/TCP port 53) to non-loopback addresses, enforcing DNS resolution through 9NS at the kernel level. It is included in the portable package and native installer, but is optional. It installs as a kernel service that depends on the Base Filtering Engine (BFE).

The driver is test-signed by default. Use it only on a test machine with test-signing mode enabled and trust the certificate used to sign the package, or use a trusted code-signing certificate. While the guard is active, it also blocks 9NS’s own plain-DNS upstream traffic; use an encrypted upstream such as DoH, DoT, DoQ, ODoH, or DNSCrypt instead.

## Local forwarding proxy

The optional local forwarding proxy accepts **SOCKS5**, **SOCKS4/4a**, and **HTTP CONNECT** on one auto-detecting TCP port. It listens only on loopback (`127.0.0.1` and, when available, `::1`), is disabled by default, and works in GUI and service modes. The default port is `1080`; settings take effect on the next engine start. An occupied proxy port is logged without stopping DNS.

Use SOCKS5 remote hostname resolution (often called `socks5h`) or SOCKS4a to send hostnames through 9NS rather than having the client resolve them itself. These lookups follow the normal DNS rules, cache, pools, and DNSSEC pipeline and appear in the Query Log. Block rules refuse connections; Local rules use the configured static address. A Bypass rule does not bypass DNS resolution for forwarding targets, and numeric addresses cannot recover a hostname already resolved by the client.

Optional username/password authentication supports SOCKS5 and HTTP Basic; both credentials must be configured together. SOCKS4/4a is refused when authentication is enabled. Credentials are stored in the protected configuration file but are not encrypted separately. The proxy supports TCP CONNECT tunnels and, when **Also forward plain HTTP requests** is enabled (the default, `allow_plain_http`), absolute-form plain HTTP forwarding. It does not support SOCKS BIND or UDP ASSOCIATE. Connections are capped at 128 with a 120-second relay idle timeout.

## Outbound DNS upstream proxy

The separate `upstream_proxy` configuration block routes supported **DNS upstream transports** through an HTTP CONNECT or SOCKS5 proxy. It does not route application connections accepted by the local forwarding proxy through the outbound proxy.

Port `0` selects `1080` for SOCKS5 or `8080` for HTTP. DoH and ODoH use WinHTTP and require an HTTP proxy, not SOCKS5; bootstrap-IP pinning is skipped because the proxy reaches the destination. Plain DNS uses TCP when proxied, and DoT uses a tunnel. Unsupported combinations are rejected rather than silently falling back to direct DNS, and a DNS query failure does not trigger a direct-connection fallback. The proxy hostname itself may be resolved by the system outside the tunnel. DoQ and DNSCrypt upstreams are not supported with an upstream proxy.

## Configuration

On Windows, configuration is stored in `%ProgramData%\9NS\config.json`. On Linux, the service profile lives at `/etc/9ns/config.json` and the desktop preview at `~/.config/9ns/config.json`. The optional `forward_proxy` and `upstream_proxy` blocks are disabled by default; omitting them preserves DNS-only behavior. See [`src/config/config.example.json`](../../src/config/config.example.json) for a complete example.
