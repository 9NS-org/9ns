# Desktop resolver feature inventory

## 1. Persisted configuration

This inventory describes the JSON written by the desktop [configuration serializer](../../src/core/config/Config.cpp), not the standalone DNS server's YAML. The [parity test](../../tests/core/test_featureparity.cpp) compares these tables with a saved profile that exercises the optional settings. Preserve the IDs, section headings and exact key spellings when updating the tables.

### Root keys

| ID | JSON key | Meaning |
| --- | --- | --- |
| CFG-01 | `test_hostname` | Hostname used to check resolvers. |
| CFG-02 | `concurrent_server_checks` | Number of simultaneous resolver checks. |
| CFG-03 | `listen_port` | Local DNS listener port. |
| CFG-04 | `cache_entries` | DNS cache entry limit. |
| CFG-05 | `min_ttl` | Minimum cache lifetime in seconds. |
| CFG-06 | `max_ttl` | Maximum cache lifetime in seconds. |
| CFG-07 | `negative_ttl` | Negative answer lifetime in seconds. |
| CFG-08 | `system_dns` | Use the local resolver for system DNS. |
| CFG-09 | `ipv6_loopback` | Enable IPv6 loopback. |
| CFG-10 | `prevent_dns_leaks` | Request DNS leak prevention. |
| CFG-11 | `clear_dns_cache_on_change` | Flush the DNS cache on changes. |
| CFG-12 | `intercept_injected_dns` | Intercept injected DNS traffic. |
| CFG-13 | `block_system_dns_tcp` | Block system DNS over TCP. |
| CFG-14 | `captive_portal_and_local_bypass` | Allow captive portal and local exceptions. |
| CFG-15 | `dnssec_validation` | Enable DNSSEC validation. |
| CFG-16 | `dnssec_root_ds` | Root DS trust anchors. |
| CFG-17 | `autostart` | Start the application automatically. |
| CFG-18 | `close_to_tray` | Keep the application in the tray on close. |
| CFG-19 | `default_target` | Default routing target. |
| CFG-20 | `default_upstream` | Compatibility alias written from the same default target. |
| CFG-21 | `upstreams` | Resolver definitions. |
| CFG-22 | `pools` | Named groups of resolvers and selection strategies. |
| CFG-23 | `rules` | Ordered routing and filtering rules. |
| CFG-24 | `log_file` | Log destination. |
| CFG-25 | `log_level` | Logging verbosity. |
| CFG-26 | `First start wizard` | First-run wizard flag; written only when true. |
| CFG-27 | `forward_proxy` | Optional client-facing proxy settings. |
| CFG-28 | `upstream_proxy` | Optional outbound proxy settings. |

### 5. Forward proxy

The serializer omits each field at its default and omits the object when empty.

| ID | JSON key | Meaning (default) |
| --- | --- | --- |
| CFG-27a | `enabled` | Enable the listener (false). |
| CFG-27b | `port` | Listener port (1080). |
| CFG-27c | `username` | Client authentication username (empty). |
| CFG-27d | `password` | Client authentication password (empty). |
| CFG-27e | `max_clients` | Concurrent client limit (128). |
| CFG-27f | `idle_timeout_s` | Idle timeout in seconds (120). |
| CFG-27g | `allow_plain_http` | Allow plain HTTP (true). |

### 6. Upstream proxy

The same omission rule applies to the outbound proxy.

| ID | JSON key | Meaning (default) |
| --- | --- | --- |
| CFG-28a | `enabled` | Enable outbound proxying (false). |
| CFG-28b | `type` | Proxy protocol (socks5). |
| CFG-28c | `address` | Proxy host (empty). |
| CFG-28d | `port` | Proxy port (0). |
| CFG-28e | `username` | Proxy authentication username (empty). |
| CFG-28f | `password` | Proxy authentication password (empty). |

## 2. Scope

The tables describe persistence, not platform support. Protect saved profiles containing proxy credentials. Do not copy real credentials into examples or test fixtures.
