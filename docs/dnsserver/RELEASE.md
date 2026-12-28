# Release & packaging

## Versioning

- Project version is defined once in the root `VERSION` file and read by
  `CMakeLists.txt` into `project(9ns VERSION ${NS9_VERSION} …)`. It feeds
  `NINE_VERSION` (`v<PROJECT_VERSION>` by default, overridable with
  `-DNINE_VERSION=…`) and the CPack package name.
- Channel is `NINE_CHANNEL` (default `development`, overridable at configure
  time) and is returned verbatim by `version::channel()` in
  `src/dnsserver/core/version.cpp`. Both version and channel are compiled into
  `nine_core` and printed by `--version` (`-v` adds schema version, compiler,
  C++ standard, OS/arch).
- The binary stamps `packaging/BUILD-METADATA.txt.in` →
  `BUILD-METADATA.txt` (product, version, channel, OS, arch, C++ standard,
  compiler, OpenSSL) into the install tree and tarball.

There is no tag-to-version automation checked in: bump the root `VERSION`
file (and/or pass `-DNINE_VERSION`/`-DNINE_CHANNEL` at configure time)
deliberately, and record it in `CHANGELOG.md`. Do not hardcode a version in
docs or code.

## Config schema versioning

The canonical `kLastSchemaVersion = 35` is in
`src/dnsserver/core/config/schema.hpp` (`nine::configmgr::kLastSchemaVersion`).
Bumping it requires, in one change:

1. the canonical constant;
2. `config/9ns.example.yaml`;
3. `docs/dnsserver/CONFIGURATION.md` and `CHANGELOG.md`.

The server does not migrate old config files at runtime; it ignores unknown
keys (including `http` from older desktop deployments) and rewrites only the
typed model when settings change.

## Packages

9ns is Linux only, in two distro families: **Debian-based** (`.deb`) and
**Fedora-based** (`.rpm`), plus a relocatable tarball. All three are CPack
formats configured in `cmake/Packaging.cmake`
(`CPACK_PACKAGE_CHECKSUM=SHA256`, stripped binaries, `/usr` install prefix):

```sh
cmake --preset gcc16-cxx26
cmake --build --preset gcc16-cxx26 --target package
# → build/gcc16-cxx26/9ns-v<VERSION>-Linux-<arch>.tar.gz (+ .sha256)

# Debian-based package — build on a Debian host (dpkg-deb + dpkg-dev):
(cd build/gcc16-cxx26 && cpack -G DEB)
# → build/gcc16-cxx26/9ns_<VERSION>_<arch>.deb   (amd64/arm64 mapped)

# Fedora-based package — build on a Fedora host (rpm-build):
(cd build/gcc16-cxx26 && cpack -G RPM)
# → build/gcc16-cxx26/9ns-<VERSION>-1.<arch>.rpm
```

Package contents (same as `cmake --install` under `/usr`): `bin/9ns`,
`share/9ns/9ns.example.yaml`, `share/9ns/BUILD-METADATA.txt`,
`share/doc/9ns/{README.md,INSTALL_LINUX.md}`,
`lib/systemd/system/9ns.service`, `lib/sysusers.d/9ns.conf`. Maintainer
scripts (`packaging/debian/postinst`, `packaging/rpm/postinst`) create the
`9ns` system user and reload systemd (best-effort, container-safe). No
writable config is created and the service is not enabled — see
[INSTALL_LINUX.md](INSTALL_LINUX.md). These are early, unsigned packages:
**not** signed and with no repository signing. Say so in any announcement.

## Pre-release checklist

- [ ] Full CTest on `gcc16-cxx26`, plus ASan+UBSan and TSan presets green
      (mirrors CI's default/asan/tsan jobs; CI also builds with
      `-DNINE_ENABLE_GCC_ANALYZER=ON -DNINE_WARNINGS_AS_ERRORS=ON`).
- [ ] `python3 scripts/check_whitespace.py` clean.
- [ ] `--check-config` passes on `config/9ns.example.yaml`; example is still
      loopback-only (unprivileged ports).
- [ ] Install smoke test: fresh prefix → `bin/9ns --version`,
      `--check-config` on installed example, tarball + `.sha256` exist;
      `.deb` and `.rpm` build and their extracted `/usr/bin/9ns` passes the
      same `--version`/`--check-config` smoke test.
- [ ] Integration smoke (`nine_integration_smoke`) green.
- [ ] `CHANGELOG.md` has an entry for the version; version/channel stamps
      match (`--version`, `-v`, `BUILD-METADATA.txt`, tarball name).
- [ ] Schema version (if changed) done per section above.
- [ ] Known-limitation docs still accurate
      ([ARCHITECTURE.md](ARCHITECTURE.md#known-limitations)).
- [ ] Translation check: `python scripts/validate_translations.py` (the
      desktop catalogs include the server binary's UI strings).

## CI

`.github/workflows/linux.yml` on every push/PR/manual dispatch, six jobs:
`linux-gcc-cxx26` (whitespace → deps → clang-format → configure →
`scripts/ci_build.py` → CTest → end-to-end diagnostics → package + install
smoke → `.deb` build + contents smoke), `linux-coverage`, `linux-clang-tidy`,
`linux-asan`, `linux-tsan`, and `linux-rpm-fedora` (Release preset on the
`fedora:rawhide` container — the Fedora target carrying the required GCC
16.2+ / OpenSSL 3.5+ toolchain — building and smoke-testing the `.rpm`).
Manual runs: `gh workflow run linux.yml` or `workflow_dispatch` in the
Actions UI.
