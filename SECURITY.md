# Security policy

## Reporting a vulnerability

Please report suspected vulnerabilities **privately** to the repository
owner/maintainers (e.g. via GitHub private vulnerability reporting on the
GitHub repository if enabled, or direct contact with a maintainer) instead
of opening a public issue. Include:

- affected component(s) (server target, control operation, config field),
- version/channel (`9ns --version`, `-v` for schema/compiler detail),
- a minimal reproduction (config snippet with secrets removed),
- impact assessment and any suggested fix.

Do not include exploit code beyond a minimal proof-of-concept in the
initial report, and do not test against systems you do not own. We aim to
acknowledge reports promptly, confirm and fix, then disclose with credit
in `CHANGELOG.md` (under *Security*) once a fix is available.

There is no supported-release branch yet (channel `development`):
fixes land on the development branch and in the next tarball.

## Hardening guidance for deployments

These are properties of the shipped code/config — preserve them:

- **Loopback by default.** The example config binds DNS to `127.0.0.1:15353`
  only; there is no HTTP listener. Binding LAN/public interfaces or privileged
  ports is a deliberate, reviewed decision.
- **Control socket.** The server's only management interface is the Unix-domain
  socket at `<directory of --config>/control.sock`, created with mode `0600`
  inside the state directory (`StateDirectory=9ns-personal` /
  `StateDirectory=9ns`, both mode `0700`). Only the service user or root can
  connect. The packaged units run as a dedicated user or `DynamicUser=yes`
  with an empty `CapabilityBoundingSet`; root SSH is the expected caller for
  the desktop app's provisioning. Do not change the socket path to a
  world-accessible directory or loosen its permissions.
- **Systemd sandboxing** (`packaging/systemd/9ns.service`): dedicated
  `9ns` user/group, `StateDirectoryMode=0700`, `UMask=0077`,
  `NoNewPrivileges`, `ProtectSystem=strict`, `ProtectHome=yes`, empty
  `CapabilityBoundingSet`. Loosening any of these (especially running as
  root or granting `CAP_NET_BIND_SERVICE`) widens the attack surface.
- **Upstreams are plaintext**: only plain addresses and `udp://`, `dns://`,
  `tcp://` are supported. There is no TLS/DoH/DoQ/DNSCrypt transport and no
  TLS listener. Protect the DNS path with loopback binding or a trusted
  network/SSH tunnel.
- **No built-in authentication on the control socket beyond filesystem
  permissions**: keep the socket inside a `0700` directory and never expose it
  to untrusted local users.
- **Config files** are written atomically with mode `0600`
  (`renameio`). Keep them owner-only; the systemd units enforce this.

## Known sensitive areas

DNS wire parsing (`dns/dns`), DNSSEC validation (`dns/dnssec`), JSON parsing
and control request decoding (`core/json`, `core/service/ctlsvc`), config
parsing/validation (`core/config`), and the Unix-socket accept loop in
`core/service/ctlsvc.cpp` (size limits `kMaxRequestBytes` and
`kMaxResponseBytes`, socket permissions, stale-socket handling).
