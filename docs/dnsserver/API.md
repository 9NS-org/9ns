# Control protocol (`ctlsvc`)

The server has no HTTP API. Management uses a local Unix-domain socket
(`AF_UNIX`, `SOCK_STREAM`) at:

```text
<directory of --config>/control.sock
```

For the desktop app this is `/var/lib/9ns-personal/control.sock`; for the
packaged systemd unit it is `/var/lib/9ns/control.sock`. The daemon creates
the socket with mode `0600` (inside a `0700` state directory) and removes it on
shutdown. See `src/dnsserver/core/service/ctlsvc.cpp`.

## Client CLI

The daemon binary is also the client:

```sh
9ns --config=/var/lib/9ns-personal/config.yaml personal health
9ns --config=/var/lib/9ns-personal/config.yaml personal info
9ns --config=/var/lib/9ns-personal/config.yaml personal settings get
printf '%s' '{"ratelimit":12}' | 9ns --config=/var/lib/9ns-personal/config.yaml personal settings patch-dns
```

Exit codes: `0` means the daemon answered and the JSON response was printed;
`1` means the socket/transport failed; `2` means a usage error or invalid JSON
request body.

## Request and response

Open a new connection for each request. Send one newline-terminated JSON
object and read one response line. The server limits requests to 1 MiB and
the client limits responses to 4 MiB. Both set five-second send and receive
socket timeouts. These are not end-to-end DNS lookup deadlines.

`health` confirms that the control service can respond. It does not send a
DNS query or check upstream connectivity.

| Operation | Request | Success response |
| --- | --- | --- |
| Liveness | `{"op":"health"}` | `{"ok":true}` |
| Version/start info | `{"op":"info"}` | `{"arch":"amd64","channel":"development","os":"linux","start":<epoch-ms>,"version":"v..."}` |
| Read settings | `{"op":"settings.get"}` | `{"dns":{...}}` |
| Patch DNS settings | `{"op":"settings.patch_dns","value":{...}}` | `{"dns":{...}}` |

Errors are returned on stdout as `{"code":"","msg":"<reason>"}` with CLI exit
code `0`, so the desktop app can display the server's reason directly. For
example, an unsupported upstream scheme returns `msg` beginning with
`validating: upstream_servers: "tls://1.1.1.1": unsupported upstream scheme`.

### DNS settings object

`settings.get` and a successful `settings.patch_dns` return these fields under
`dns`:

| Field | Type | Meaning |
| --- | --- | --- |
| `upstream_mode` | string | `fastest`, `load_balancing` or `parallel` |
| `addresses` | string array | DNS UDP/TCP listen addresses (`host:port`) |
| `bootstrap_servers` | string array | IP or IP:port used to resolve upstream hostnames |
| `upstream_servers` | string array | Plain address or `udp://`, `dns://`, `tcp://` |
| `dns64_prefixes` | string array | IPv6 prefixes for DNS64 synthesis |
| `upstream_timeout` | number | Upstream timeout in milliseconds |
| `ratelimit` | integer | Per-client queries per second; `0` = unlimited |
| `queue_limit` | integer | Waiting requests; `0` = unlimited |
| `cache_size` | integer | Cache size in bytes; `> 0` enables the cache |
| `bootstrap_prefer_ipv6` | boolean | Prefer IPv6 for bootstrap resolution |
| `dnssec` | boolean | Validate upstream answers |
| `refuse_any` | boolean | Refuse `QTYPE=ANY` queries |
| `use_dns64` | boolean | Enable DNS64 synthesis |

`settings.patch_dns` fields are optional. `null` for `upstream_mode` is
rejected with `decoding: property cannot be removed`. `upstream_timeout` must
be positive and `queue_limit` must not be negative. `cache_size` also toggles
cache enablement (`cache_size > 0`). A patch validates the upstream and
bootstrap lists, restarts the live DNS service, persists the config file, and
attempts to restore the previous service if writing or starting fails. If the
error includes `DNS rollback failed`, follow the [recovery steps](TROUBLESHOOTING.md#reload-and-settings-failures).
