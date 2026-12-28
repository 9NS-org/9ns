# Installing 9ns on Linux

Build from source, install under a prefix of your choice, optionally run
under systemd. This is the document `cmake/Packaging.cmake` ships as
`share/doc/9ns/INSTALL_LINUX.md`.

> **Read first — the defaults are a private trial, not a LAN service.**
> `config/9ns.example.yaml` binds DNS to `127.0.0.1:15353` and the bundled
> systemd unit runs with an empty capability set. That is deliberate: review
> access controls and firewall rules before binding any non-loopback address or
> a privileged port.

## 1. Requirements

- **Linux only** — Debian-based or Fedora-based distributions (any other OS
  aborts CMake configure; no other OS is supported or planned). Prebuilt
  packages match the two families: `.deb` and `.rpm` — see
  [RELEASE.md](RELEASE.md#packages).
- GCC **16.2 or newer** — GNU compiler; CMake rejects older GCC and other
  compilers explicitly (Clang is accepted only for libFuzzer builds via
  `-DNINE_FUZZ_LIBFUZZER=ON`).
- CMake 3.25+, Ninja, Python 3.8+ (integration smoke and benchmark harness
  tests only).
- OpenSSL **3.5+** development files.

On Debian Trixie (what CI uses, `.github/workflows/linux.yml`):

```sh
apt-get update
apt-get install --yes --no-install-recommends \
  cmake ninja-build libssl-dev python3 pkg-config
# plus a GCC 16.2 toolchain (e.g. the gcc:16.2.0-trixie container image)
# plus dpkg-dev + file if you also want to build the .deb (cpack -G DEB)
```

For an automated Debian 13 (Trixie) setup (source build + `.deb` install,
prefix install, or prebuilt `.deb` install), see
`scripts/install-debian13.sh` (`--help` lists all options, `--dry-run`
previews every step). It preserves the same loopback-only defaults and does
not enable the systemd unit unless `--enable-service` is passed.

On a Fedora-based distro (CI uses the `fedora:rawhide` container, which is
the Fedora target carrying GCC 16.2+ / OpenSSL 3.5+):

```sh
dnf install gcc gcc-c++ cmake ninja-build openssl-devel \
  python3 pkgconf-pkg-config
# plus rpm-build if you also want to build the .rpm package (cpack -G RPM)
```

## 2. Build

```sh
git clone <this-repository> 9ns && cd 9ns
cmake --preset gcc16-cxx26                       # Release + Ninja, server-only → build/gcc16-cxx26/
cmake --build --preset gcc16-cxx26               # or: cmake --build build/gcc16-cxx26
ctest --preset gcc16-cxx26 --output-on-failure   # recommended before installing
```

Other presets: `gcc16-cxx26-debug`, `gcc16-cxx26-asan` (ASan+UBSan),
`gcc16-cxx26-tsan` (ThreadSanitizer) — see [TESTING.md](TESTING.md).

## 3. Install layout

```sh
cmake --install build/gcc16-cxx26 --prefix /usr/local   # or any prefix
```

Installs:

| Path (under prefix) | Contents |
| --- | --- |
| `bin/9ns` | the server and its `personal` control CLI |
| `share/9ns/9ns.example.yaml` | loopback-only example config |
| `share/9ns/BUILD-METADATA.txt` | version/channel/compiler/OpenSSL snapshot |
| `share/doc/9ns/README.md`, `INSTALL_LINUX.md` | project README and this guide |
| `lib/systemd/system/9ns.service` | hardened systemd unit (section 6) |
| `lib/sysusers.d/9ns.conf` | creates the `9ns` system user (packages apply it) |

Deliberately **not** installed: a writable config in a system directory, or
any data directory — creating `/var/lib/9ns/config.yaml` is a one-time admin
step (section 4/6), and the service is never auto-enabled. CPack outputs (all
under a `/usr` prefix) have the same contents:
`cmake --build build/gcc16-cxx26 --target package` →
`9ns-<version>-Linux-<arch>.tar.gz` + `.sha256`, plus
`cpack -G DEB` → `9ns_<version>_<arch>.deb` on Debian-based hosts and
`cpack -G RPM` → `9ns-<version>-1.<arch>.rpm` on Fedora-based hosts — see
[RELEASE.md](RELEASE.md#packages).

## 4. Configure

```sh
cp /usr/local/share/9ns/9ns.example.yaml /var/lib/9ns/config.yaml  # adjust owner/paths
/usr/local/bin/9ns --config /var/lib/9ns/config.yaml --check-config
echo "exit code: $?"   # 0 = valid; errors are printed otherwise
```

The config model, every field and the validation rules are in
[CONFIGURATION.md](CONFIGURATION.md). Do not skip `--check-config`: it is the
same validation the server performs at startup.

## 5. Run manually

```sh
/usr/local/bin/9ns --config /var/lib/9ns/config.yaml --work-dir /var/lib/9ns
```

- `--work-dir` is applied before any other path is read.
- `SIGTERM`/`SIGINT` shut down cleanly; `SIGHUP` reloads the configuration.
- The control socket is created at `/var/lib/9ns/control.sock` (the directory
  of `--config`), with mode `0600`.

## 6. Run under systemd

A hardened unit ships in every install flavour at
`lib/systemd/system/9ns.service` under the prefix (`/usr` for the
`.deb`/`.rpm` packages, where systemd finds it directly). The package
maintainer scripts also create the `9ns` system user from
`lib/sysusers.d/9ns.conf`. For a manual prefix install there is nothing to
apply the sysusers fragment for you — create the user and copy the unit:

```sh
id 9ns 2>/dev/null || useradd --system --no-create-home --shell /usr/sbin/nologin 9ns
install -d -m 0700 -o 9ns -g 9ns /var/lib/9ns
cp /usr/local/share/9ns/9ns.example.yaml /var/lib/9ns/config.yaml  # then edit it
chown 9ns:9ns /var/lib/9ns/config.yaml
cp /usr/local/lib/systemd/system/9ns.service /etc/systemd/system/
systemctl daemon-reload
systemctl enable --now 9ns
journalctl -u 9ns -f
```

With a package the remaining steps are just the config copy above plus
`systemctl enable --now 9ns` (`apt install ./9ns_*.deb` on Debian-based
distros, `dnf install ./9ns-*.rpm` on Fedora-based ones). The unit's
`ExecStart` uses the bare name `9ns`, resolved through systemd's `PATH`
(`/usr/bin` for packages, `/usr/local/bin` for a prefix install) — pin an
absolute path with a drop-in if your prefix is unusual.

Unit properties to know before editing:

- `User=9ns`, `StateDirectory=9ns` (mode `0700`), `WorkingDirectory=/var/lib/9ns`,
  `UMask=0077`, `NoNewPrivileges=yes`, `ProtectSystem=strict`,
  `ProtectHome=yes`, empty `CapabilityBoundingSet=`.
- Because the capability set is empty, the unit **cannot bind ports < 1024**.
  The example port (`15353`) is chosen accordingly. To serve DNS on port 53
  you must deliberately decide how privileges are granted (e.g.
  `AmbientCapabilities=CAP_NET_BIND_SERVICE` in a drop-in, or a
  socket-activation/fronting setup) — see
  [TROUBLESHOOTING.md](TROUBLESHOOTING.md#cannot-bind-port-53-permission-denied).

## 7. Verify

Run the control commands as the service user or root. The following examples
assume the loopback configuration and a `/usr/local` install. `personal health`
checks only the control socket. Check DNS over both UDP and TCP with `dig`;
look for a successful status and an answer, not just a zero exit code.

```sh
/usr/local/bin/9ns --config /var/lib/9ns/config.yaml personal health
# → {"ok":true}
/usr/local/bin/9ns --config /var/lib/9ns/config.yaml personal info
# → {"arch":"amd64","channel":"development","os":"linux","start":...,"version":"v..."}
dig @127.0.0.1 -p 15353 example.com A
dig @127.0.0.1 -p 15353 example.com A +tcp
/usr/local/bin/9ns --version                        # or -v for the verbose block
```

## 8. Upgrade / rollback

1. Stop the service (`systemctl stop 9ns`) or the manual process.
2. Back up the config file (`config.yaml`).
3. `--check-config` the backed-up file with the new binary before starting.
4. Install the new build over the prefix; restart; repeat step 7. Rollback =
   reinstall the previous tarball (keep its `.sha256`) and restore the backed-up
   config.

## 9. Uninstall

For a package install, remove the package instead (`apt remove 9ns` /
`dnf remove 9ns`); the `9ns` user is deliberately left behind. For a manual
install, remove the prefix contents (`bin/9ns`, `share/9ns`, `share/doc/9ns`,
`lib/systemd/system/9ns.service`, `lib/sysusers.d/9ns.conf`) and, if you
installed it, the copied systemd unit and `/var/lib/9ns`.
