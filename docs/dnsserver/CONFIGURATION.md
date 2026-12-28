# Configuration reference

`9ns` uses a single typed configuration model, `nine::configmgr::Config`, in
`src/dnsserver/core/config/config.hpp`. Always validate before starting:

```sh
9ns --config=<file> --check-config
```

The checked-in [`config/9ns.example.yaml`](../../config/9ns.example.yaml) is
the loopback private-trial example (DNS on `127.0.0.1:15353`).
[`config/9ns.server.yaml`](../../config/9ns.server.yaml) is a server-oriented
example (DNS on `0.0.0.0:53`, `ratelimit: 50`, `cache_size: 67108864`,
`queue_limit: 1024`, `dnssec: true`).

## Full model (schema v35)

```yaml
dns:
  upstream_mode: parallel        # fastest | load_balancing | parallel
  addresses:                     # UDP/TCP listen addresses (host:port)
    - 127.0.0.1:15353
  bootstrap_dns: []              # IP or IP:port used to resolve upstream hostnames
  upstream_dns:
    - udp://1.1.1.1
  dns64_prefixes: []             # IPv6 prefixes for DNS64 synthesis
  upstream_timeout: 3s           # duration string; must be > 0
  ratelimit: 0                   # 0 = unlimited (per client IP)
  cache_size: 0                  # bytes; 0 = cache disabled
  queue_limit: 0                 # waiting requests; 0 = unlimited
  dnssec: false                  # validate upstream answers
  dnssec_trust_anchors: []       # [] = built-in root zone anchors
  bootstrap_prefer_ipv6: false
  refuse_any: true               # refuse ANY queries
  use_dns64: false
log:
  verbose: false
schema_version: 35
```

## Field rules

- `dns` and `log` sections are required. `schema_version` defaults to `0` when
  absent; new files should write `35`. There is no runtime migration.
- Unknown keys are ignored, including a top-level `http` section left in
  configs written by older desktop app versions. When settings are changed
  through the control socket, the file is rewritten from the typed model and
  `http` is not written back.
- `upstream_mode`: `fastest`, `load_balancing` or `parallel`; anything else is
  a validation error naming the bad value.
- Durations (`upstream_timeout`) accept Go-style strings with units `ns`,
  `us`/`µs`, `ms`, `s`, `m`, `h` and must be positive.
- `dns.addresses`: `host:port` list (IPv6 bracketed, e.g. `[::1]:15353`).
  Each address binds both UDP and TCP.
- `dns.bootstrap_dns`: every entry must parse as an IP address or `IP:port`.
- `dns.upstream_dns`: plain address (`1.1.1.1`, `1.1.1.1:53`, `[::1]:5353`, or
  a hostname) or schemes `udp://`, `dns://`, `tcp://`. Encrypted schemes
  (`tls://`, `https://`, `quic://`, `sdns://`, `h3://`) are rejected by
  `dnssvc::validate_upstream_address` with
  `unsupported upstream scheme "<scheme>://" (supported: plain address, udp://, dns://, tcp://)`.
- `dns.upstream_timeout`: whole upstream exchange timeout; must be positive.
- `dns.ratelimit`: `0` means unlimited. When set, requests are counted per
  client IP in a one-second fixed window and answered `REFUSED` above the limit.
- `dns.cache_size`: response cache budget in bytes; `> 0` enables the cache.
- `dns.queue_limit`: the most requests that may wait for a free worker,
  counted separately for UDP and TCP. Above it, UDP clients get `SERVFAIL` and
  TCP connections are closed. `0` means no limit.
- `dns.dnssec`: when `true`, every upstream answer is validated from the trust
  anchor down. Bogus answers and answers that cannot be checked become
  `SERVFAIL` (a client can set the `CD` bit to get them anyway); secure answers
  carry `AD` for clients that send `DO`; unsigned zones keep working.
- `dns.dnssec_trust_anchors`: `DS <owner> <key tag> <algorithm> <digest type>
  <hex digest>` or `DNSKEY <owner> <flags> <protocol> <algorithm> <base64>`
  lines. Empty uses the built-in root anchors.
- `dns.dns64_prefixes` + `dns.use_dns64`: synthesize `AAAA` answers from `A`
  records when the prefix list is non-empty.
- `dns.refuse_any`: reply `REFUSED` to `QTYPE=ANY`.
- `dns.bootstrap_prefer_ipv6`: prefer IPv6 when resolving upstream hostnames.

## Runtime settings changes

Use `personal settings get` to inspect the running configuration before
sending a JSON object to `personal settings patch-dns`. The JSON names
`upstream_servers` and `bootstrap_servers` correspond to `dns.upstream_dns`
and `dns.bootstrap_dns` in YAML. Omitted fields keep their live values.

A successful patch restarts DNS and atomically rewrites the file from the
running settings. Apply pending file edits first or the patch can overwrite
them. Rewritten files contain only `dns`, `log` and
`schema_version`; comments and unknown keys are dropped. See
[API.md](API.md).

## CLI options

| Flag | Short | Default | Meaning |
| --- | --- | --- | --- |
| `--config=path` | `-c` | `9ns.yaml` | Config file |
| `--logfile=path` | `-l` | `stdout` | Log destination: path, `stdout`, `stderr` or `syslog` |
| `--work-dir=path` | `-w` | | Applied before everything else; relative paths resolve against it |
| `--check-config` | | | Validate config, print errors, exit (`0` ok / `1` invalid) |
| `--verbose` | `-v` | | Debug logging; with `--version` prints the verbose version block |
| `--version` | | | Print version and exit |
| `--help` | `-h` | | Print usage and exit |
| `personal <command>` | | | Send `health`, `info`, `settings get` or `settings patch-dns` to the running server over `<config dir>/control.sock` |

Exit codes: `0` success/help/version/valid config, `1` runtime or validation
failure, `2` command-line or request-body error.

## Signals

- `SIGTERM` / `SIGINT`: shut down cleanly.
- `SIGHUP`: load the file before stopping DNS and control services. If either
  replacement fails to start, the daemon tries to restart both old services.
  It does not revert the file. See [reload failures](TROUBLESHOOTING.md#reload-and-settings-failures).

## Security guidance

- Keep DNS on loopback unless a non-loopback binding is a deliberate,
  reviewed decision. The example config binds `127.0.0.1:15353`.
- The control socket is created with mode `0600` inside the state directory
  (`0700` in the systemd units). Only root or the service user can reach it.
- Do not run the server as root outside a tested unit; the packaged units use a
  dedicated user or `DynamicUser=yes` and an empty capability set.
