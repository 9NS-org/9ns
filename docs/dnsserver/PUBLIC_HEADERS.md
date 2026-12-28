# Server headers (`src/dnsserver/`)

Server headers live with their modules. The `nine_headers` CMake target
publishes two include roots in order:

1. `src/dnsserver/` for `dns/` (the leaf library).
2. `src/dnsserver/core/` for `config/`, `net/`, `service/` and `util/`.

Use the logical key, for example `config/schema.hpp` or
`service/ctlsvc.hpp`, not a path relative to the including file. Each key must
resolve under exactly one root.

Namespace names do not always match the file or directory name
(`config/` declares `nine::configmgr`; `service/` declares `nine::dnssvc` and
`nine::ctlsvc`; `core/net.hpp` holds the address types in `nine`).

## Layout

| Area | Headers | Owning target(s) | Contents |
| --- | --- | --- | --- |
| `core/` | `service`, `log`, `net`, `json`, `json_codec`, `version` | shared by all | Base vocabulary: `Result<T>`/`Service`, logging, IP/MAC/address types, JSON codec, version strings |
| `util/` | `byte_lru`, `guard`, `renameio`, `stringutil` | `nine_core` | Response-cache byte accounting, guarded execution helper, atomic file replacement, string helpers |
| `dns/` | `dns`, `dnssec`, `net` | `nine_dns` (leaf) | DNS wire codec, DNSSEC validation, network address types |
| `config/` | `config`, `configmgr`, `schema` | `nine_core` | Typed config model, config/service manager, canonical schema version (`35`) |
| `net/` | `dnsserve` | `nine_core` | Shared UDP/TCP listener runtime |
| `service/` | `dnssvc`, `ctlsvc` | `nine_core` | DNS forwarding service and Unix-socket control service |

Header-only files: `core/net.hpp`, `core/service.hpp`, `core/json_codec.hpp`,
`core/util/byte_lru.hpp`, `core/util/guard.hpp`, `core/util/stringutil.hpp`.

## Rules for headers in this tree

1. **Leaf rule.** `nine_dns` sources (`src/dnsserver/dns/`) may include only
   `core/{net,service}.hpp` and `dns/{dns,dnssec}.hpp`. This is enforced at
   configure time by `cmake/ArchitectureChecks.cmake`
   (`nine_assert_source_includes`); never pull config or service headers into
   the leaf.
2. **Self-contained.** Every header must compile on its own: include the
   standard headers for the `std::` names it uses directly.
3. **Include order.** Standard headers first (alphabetical), then a blank
   line, then project headers (`<area>/<name>.hpp`, alphabetical). System
   headers (`<sys/…>`) follow the standard block. `#pragma once` only.
4. **Single registration.** Every `.cpp` under `src/dnsserver/` must appear
   exactly once in `src/dnsserver/CMakeLists.txt`; configure fails otherwise.
