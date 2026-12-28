# Troubleshooting

Symptom → likely cause → fix. Build problems first, then runtime.

## Build

### "9ns requires GCC 16.2+ (found …)" / "requires GCC 16.2, found Clang"

`cmake/ProjectOptions.cmake` rejects GCC < 16.2 and non-GNU compilers by design
(C++26 features are used throughout); Clang is accepted only with
`-DNINE_FUZZ_LIBFUZZER=ON`. Install GCC 16.2+ (CI uses the
`gcc:16.2.0-trixie` container) and reconfigure with
`-DCMAKE_CXX_COMPILER=g++`. Do not patch the check out.

### OpenSSL 3.5 not found

The configure floor is OpenSSL 3.5. Install the OpenSSL ≥ 3.5 development
files; verify with `openssl version` and `pkg-config --modversion openssl`.

### Configure fails on a non-Linux host

Expected: `9ns is Linux-only (Debian-based .deb and Fedora-based .rpm
targets); no other OS is supported or planned`. Build inside a Linux
container/VM. The same goes for packaging: build the `.deb` on a
Debian-based host (`cpack -G DEB`, needs `dpkg-dev` + `file`) and the `.rpm` on a
Fedora-based host (`cpack -G RPM`, needs `rpm-build`) — see
[RELEASE.md](RELEASE.md#packages).

### Architecture violation at configure time

`cmake/ArchitectureChecks.cmake` found a forbidden link/include (usually a
`nine_dns` source including a config/service header, or a library linking
upward). Move the code to the correct layer (see
[ARCHITECTURE.md](ARCHITECTURE.md#target-graph-enforced)) instead of
weakening the check.

`no target compiles these sources` means a `.cpp` under `src/dnsserver/` is
missing from `src/dnsserver/CMakeLists.txt`; add it to the target that owns
it.

### My new test isn't built

Unit suites register with `nine_add_test()` in the relevant
`tests/unit/<component>/CMakeLists.txt`; optional suites are wired from
`tests/CMakeLists.txt`. Unregistered test files are silently ignored.

### Whitespace CI failure

Run `python3 scripts/check_whitespace.py` locally; it prints
`file:line: trailing whitespace`. Fix and re-run.

### Sanitizer preset fails where Release passes

ASan/UBSan preset uses `-fno-sanitize-recover=all`: any UB aborts.
Reproduce with `gcc16-cxx26-asan`, fix the UB (common: narrowing conversions
from `-Wconversion`, signed overflow, use-after-move). TSan failures mean a
real data race; see the failing stack in `Testing/Temporary/LastTest.log`.

## Configuration

### `--check-config` prints errors and exits 1

Errors are field-prefixed (e.g. `dns.upstream_dns: "…": unsupported upstream
scheme …`). Common causes:

- An encrypted upstream (`tls://`, `https://`, `quic://`, `sdns://`,
  `h3://`): only plain addresses, `udp://`, `dns://` and `tcp://` are accepted.
- Missing `dns` or `log` section, bad `upstream_mode`, non-positive
  `upstream_timeout`.
- A `bootstrap_dns` entry that is neither an IP nor IP:port.

### `http` section in an old config

The server has no HTTP service. The `http` section written by older desktop
app versions is ignored on read and dropped the next time settings are saved.
It does not cause an error.

### Server starts but nothing resolves

- Check the client port: the example serves DNS on `127.0.0.1:15353`, **not**
  53.
- `--work-dir` confusion: relative `--config` paths resolve after the
  working-directory change. Pass absolute paths when debugging.
- Upstream hostname cannot be bootstrapped: set `dns.bootstrap_dns` to an
  IP/IP:port and check `log.verbose` output.
- The example binds IPv4 loopback only. `dig @127.0.0.1 -p 15353` separates
  "server broken" from "network path broken".

### Config changes via the control socket don't survive restart

Rewrites serialise the typed model back to the file — comments and unknown
keys are dropped. If your hand-edited extra keys vanished, they were never
part of the model (check [CONFIGURATION.md](CONFIGURATION.md)). Run the file
through `--check-config` after manual edits.

## Control socket / `personal` CLI

### `personal` command fails with "connecting to control socket …"

- Verify the config path matches the daemon: the client looks for
  `<directory of --config>/control.sock` (for the desktop deployment:
  `/var/lib/9ns-personal/config.yaml` → `/var/lib/9ns-personal/control.sock`;
  for the packaged unit: `/var/lib/9ns/control.sock`).
- Check the service is running: `systemctl status 9ns-personal.service` (or
  `9ns.service`), and look at `journalctl -u <unit>`.
- Check the socket exists and has mode `0600`:
  `ls -l /var/lib/9ns-personal/`.
- The CLI exits `1` for socket/transport errors and `2` for usage errors or
  invalid JSON request bodies. Server-side rejections are printed as JSON
  (exit `0`) as `{"code":"","msg":"..."}`.
- Only the service user or root can connect. Root SSH is expected for the
  desktop app's deployment.

### "control socket already in use" / "exists and is not a socket"

- A live server already owns the socket path. Do not run two daemons with the
  same `--config` directory.
- If the path is a regular file or directory, remove it or choose another
  config directory. A stale socket left after a crash is removed
  automatically on the next start.
- In a crash, a stale socket is harmless; `SIGTERM`/`SIGINT` removes the
  socket cleanly.

### Settings patch is rejected

The response `msg` names the failing field, for example
`validating: upstream_servers: "tls://1.1.1.1": unsupported upstream scheme
"tls://" (supported: plain address, udp://, dns://, tcp://)`. Validate the
same values with `--check-config` on a copy of the config file.

## Reload and settings failures

- `reload failed; previous services restored` means the old DNS and control
  services restarted. The edited file is still on disk. Correct it and run
  `--check-config` with the same `--config` path before sending `SIGHUP` again.
- `rollback failed` or `DNS rollback failed` means the previous service could
  not restart. Check the original error and the rollback error in the journal
  or CLI response. Verify that the configured addresses are available and the
  service user can write to the config directory before restarting the unit.
- A successful `personal health` only checks the control socket. On the remote
  host, test the default personal DNS listener separately with
  `dig @127.0.0.1 -p 15353 example.org A` and repeat with `+tcp`. For a custom
  deployment, substitute the address and port from `dns.addresses`.

## Runtime / systemd

### Cannot bind port 53: permission denied

The bundled unit has `CapabilityBoundingSet=` (empty) and runs as user
`9ns`, so privileged ports are unreachable — by design. Options, in order of
preference:

1. Keep unprivileged ports (example does this: 15353) and forward with your
   firewall/NAT if needed.
2. Add a deliberate drop-in: `AmbientCapabilities=CAP_NET_BIND_SERVICE`
   (plus `CapabilityBoundingSet=CAP_NET_BIND_SERVICE` if your systemd version
   requires it), accepting the wider attack surface — document it.
3. Socket activation / a privileged fronting proxy.

Never "fix" it by running the unit as root.

### DNSSEC: signed names return SERVFAIL

With `dns.dnssec: true`, check that every upstream returns signatures:
`dig @<upstream> +dnssec org. DNSKEY` must show `RRSIG` records. Also check
the system clock. `dig +cd` through 9ns shows the answer without validation,
and `log.verbose: true` logs each failure.

### Permission errors on state files

`StateDirectoryMode=0700` + `UMask=0077`: files are `9ns`-only. If you run
manually as another user, align ownership.

## Still stuck?

Capture: `9ns --version` (and `-v`), `--check-config` output, the first log
lines with `--verbose`, `ss -tulpn` for listeners, and the exact command line.
See [SECURITY.md](../../SECURITY.md) for reporting security issues privately
instead of in a public issue.
