#!/usr/bin/env bash
# Install 9ns on Debian 13 (Trixie).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

METHOD="deb"
PREFIX="/usr/local"
DEB_PATH=""
CXX_OVERRIDE="${CXX:-}"
BUILD_DIR="${REPO_ROOT}/build/gcc16-cxx26"
CONFIG_TEMPLATE="example"
CONFIG_PATH="/var/lib/9ns/config.yaml"
STATE_DIR="/var/lib/9ns"
JOBS=""
RUN_TESTS=0
ENABLE_PORT53=0
ENABLE_SERVICE=0
SKIP_DEPS=0
SKIP_OS_CHECK=0
DRY_RUN=0
USE_PRESET=1

usage() {
  cat <<'EOF'
Usage: install-debian13.sh [OPTIONS]

Build and/or install 9ns on Debian 13 (Trixie).

Options:
  --method <deb|prefix>         Install method when building from source
                                (default: deb). Ignored when --deb is set.
  --prefix <path>               Install prefix for --method prefix
                                (default: /usr/local).
  --deb <path>                  Install a prebuilt .deb instead of building
                                from source (no GCC 16.2+ required on host).
  --cxx <compiler>              Path or name of a GCC >= 16.2 g++ compiler
                                (defaults to $CXX or auto-detected g++).
  --build-dir <path>            CMake build directory (default:
                                <repo>/build/gcc16-cxx26).
  --jobs <n>                    Parallel build jobs (default: nproc).
  --config-template <mode>      Initial config written if config.yaml does not
                                exist: example (loopback-only, default) or
                                server (0.0.0.0:53 DNS).
  --run-tests                   Run ctest before installing (source builds).
  --enable-port53               Add a systemd drop-in granting
                                CAP_NET_BIND_SERVICE so 9ns can bind port 53.
  --enable-service              Enable and start 9ns.service via systemctl
                                after config validation passes.
  --skip-deps                   Skip apt-get update / install steps.
  --skip-os-check               Allow running on non-Debian-13 hosts.
  --dry-run                     Print commands without modifying the system.
  -h, --help                    Show this help and exit.

Examples:
  # Build from source, package as .deb, install, and validate loopback config:
  sudo ./scripts/install-debian13.sh

  # Same, using a custom GCC 16.2 compiler path and starting the service:
  sudo ./scripts/install-debian13.sh --cxx /usr/local/bin/g++ --enable-service

  # Install a prebuilt .deb (no compiler required):
  sudo ./scripts/install-debian13.sh --deb ./9ns_<version>_amd64.deb

  # Preview every step without making changes:
  ./scripts/install-debian13.sh --dry-run
EOF
}

log() {
  printf '[install-debian13] %s\n' "$*"
}

warn() {
  printf '[install-debian13] WARNING: %s\n' "$*" >&2
}

die() {
  printf '[install-debian13] ERROR: %s\n' "$*" >&2
  exit 1
}

run_cmd() {
  if [[ "$DRY_RUN" -eq 1 ]]; then
    printf '+'
    printf ' %q' "$@"
    printf '\n'
    return 0
  fi
  "$@"
}

run_in_dir() {
  local dir="$1"
  shift
  if [[ "$DRY_RUN" -eq 1 ]]; then
    printf '+ (cd %q &&' "$dir"
    printf ' %q' "$@"
    printf ')\n'
    return 0
  fi
  (cd "$dir" && "$@")
}

write_file() {
  local dest="$1"
  local content="$2"
  if [[ "$DRY_RUN" -eq 1 ]]; then
    printf '+ write %q\n' "$dest"
    return 0
  fi
  install -d -m 0755 "$(dirname "$dest")"
  printf '%s' "$content" > "$dest"
  chmod 0644 "$dest"
}

resolve_abs_path() {
  local path="$1"
  if command -v realpath >/dev/null 2>&1; then
    realpath -m "$path"
  elif command -v python3 >/dev/null 2>&1; then
    python3 -c 'import os, sys; print(os.path.abspath(sys.argv[1]))' "$path"
  elif [[ "$path" = /* ]]; then
    printf '%s\n' "$path"
  else
    printf '%s/%s\n' "$PWD" "$path"
  fi
}

version_ge() {
  local have="$1"
  local need="$2"
  local lowest
  lowest="$(printf '%s\n%s\n' "$need" "$have" | sort -V | head -n1)"
  [[ "$lowest" == "$need" ]]
}

check_gcc_candidate() {
  local candidate="$1"
  local resolved version banner
  resolved="$(command -v "$candidate" 2>/dev/null || true)"
  if [[ -z "$resolved" || ! -x "$resolved" ]]; then
    return 1
  fi
  banner="$("$resolved" --version 2>/dev/null | head -n1 || true)"
  if [[ "$banner" != *"(GCC)"* && "$banner" != *"Free Software Foundation"* && "$banner" != *"g++"* ]]; then
    # Still reject clang masquerading as g++.
    if [[ "$banner" == *"clang"* || "$banner" == *"Clang"* ]]; then
      return 1
    fi
  fi
  if [[ "$banner" == *"clang"* || "$banner" == *"Clang"* ]]; then
    return 1
  fi
  version="$("$resolved" -dumpfullversion -dumpversion 2>/dev/null || true)"
  if [[ ! "$version" =~ ^[0-9]+(\.[0-9]+)*$ ]]; then
    return 1
  fi
  if version_ge "$version" "16.2"; then
    DETECTED_CXX="$resolved"
    DETECTED_CXX_VER="$version"
    return 0
  fi
  if [[ -z "${OLD_CXX_FOUND:-}" ]]; then
    OLD_CXX_FOUND="${resolved} (${version})"
  fi
  return 1
}

detect_gcc16() {
  DETECTED_CXX=""
  DETECTED_CXX_VER=""
  OLD_CXX_FOUND=""

  if [[ -n "$CXX_OVERRIDE" ]]; then
    if check_gcc_candidate "$CXX_OVERRIDE"; then
      return 0
    fi
    if [[ -z "$OLD_CXX_FOUND" ]]; then
      OLD_CXX_FOUND="${CXX_OVERRIDE} not found or not a GNU g++ compiler"
    fi
    return 1
  fi

  local candidate
  for candidate in \
    g++-16 \
    /usr/local/bin/g++ \
    /usr/bin/g++-16 \
    g++ \
    /opt/gcc-16*/bin/g++
  do
    if check_gcc_candidate "$candidate"; then
      return 0
    fi
  done
  return 1
}

parse_args() {
  while [[ $# -gt 0 ]]; do
    case "$1" in
      --method)
        [[ $# -ge 2 ]] || die "--method requires an argument (deb or prefix)"
        METHOD="$2"
        shift 2
        ;;
      --method=*)
        METHOD="${1#*=}"
        shift
        ;;
      --prefix)
        [[ $# -ge 2 ]] || die "--prefix requires a path"
        PREFIX="$2"
        shift 2
        ;;
      --prefix=*)
        PREFIX="${1#*=}"
        shift
        ;;
      --deb)
        [[ $# -ge 2 ]] || die "--deb requires a path to a .deb file"
        DEB_PATH="$2"
        shift 2
        ;;
      --deb=*)
        DEB_PATH="${1#*=}"
        shift
        ;;
      --cxx)
        [[ $# -ge 2 ]] || die "--cxx requires a compiler path or name"
        CXX_OVERRIDE="$2"
        shift 2
        ;;
      --cxx=*)
        CXX_OVERRIDE="${1#*=}"
        shift
        ;;
      --build-dir)
        [[ $# -ge 2 ]] || die "--build-dir requires a path"
        BUILD_DIR="$2"
        USE_PRESET=0
        shift 2
        ;;
      --build-dir=*)
        BUILD_DIR="${1#*=}"
        USE_PRESET=0
        shift
        ;;
      --jobs)
        [[ $# -ge 2 ]] || die "--jobs requires a positive integer"
        JOBS="$2"
        shift 2
        ;;
      --jobs=*)
        JOBS="${1#*=}"
        shift
        ;;
      --config-template)
        [[ $# -ge 2 ]] || die "--config-template requires 'example' or 'server'"
        CONFIG_TEMPLATE="$2"
        shift 2
        ;;
      --config-template=*)
        CONFIG_TEMPLATE="${1#*=}"
        shift
        ;;
      --run-tests)
        RUN_TESTS=1
        shift
        ;;
      --enable-port53)
        ENABLE_PORT53=1
        shift
        ;;
      --enable-service)
        ENABLE_SERVICE=1
        shift
        ;;
      --skip-deps)
        SKIP_DEPS=1
        shift
        ;;
      --skip-os-check)
        SKIP_OS_CHECK=1
        shift
        ;;
      --dry-run)
        DRY_RUN=1
        shift
        ;;
      -h|--help)
        usage
        exit 0
        ;;
      *)
        die "Unknown option: $1 (see --help)"
        ;;
    esac
  done

  case "$METHOD" in
    deb|prefix) ;;
    *) die "Invalid --method '$METHOD'; expected 'deb' or 'prefix'" ;;
  esac

  case "$CONFIG_TEMPLATE" in
    example|server) ;;
    *) die "Invalid --config-template '$CONFIG_TEMPLATE'; expected 'example' or 'server'" ;;
  esac

  if [[ -n "$JOBS" && ! "$JOBS" =~ ^[1-9][0-9]*$ ]]; then
    die "Invalid --jobs '$JOBS'; expected a positive integer"
  fi

  if [[ "$PREFIX" != /* ]]; then
    die "--prefix must be an absolute path (got '$PREFIX')"
  fi
  PREFIX="${PREFIX%/}"
  if [[ -z "$PREFIX" ]]; then
    die "--prefix cannot be '/'"
  fi

  BUILD_DIR="$(resolve_abs_path "$BUILD_DIR")"
  if [[ "$BUILD_DIR" == "${REPO_ROOT}/build/gcc16-cxx26" ]]; then
    USE_PRESET=1
  else
    USE_PRESET=0
  fi

  if [[ -n "$DEB_PATH" ]]; then
    DEB_PATH="$(resolve_abs_path "$DEB_PATH")"
  fi
}

check_os() {
  if [[ ! -r /etc/os-release ]]; then
    if [[ "$SKIP_OS_CHECK" -eq 1 ]]; then
      warn "/etc/os-release not found; continuing due to --skip-os-check"
      return 0
    fi
    die "Cannot read /etc/os-release. This script targets Debian 13 (Trixie)."
  fi

  local os_id="" version_id="" codename="" pretty_name=""
  # shellcheck disable=SC1091
  os_id="$(. /etc/os-release && printf '%s' "${ID:-}")"
  # shellcheck disable=SC1091
  version_id="$(. /etc/os-release && printf '%s' "${VERSION_ID:-}")"
  # shellcheck disable=SC1091
  codename="$(. /etc/os-release && printf '%s' "${VERSION_CODENAME:-}")"
  # shellcheck disable=SC1091
  pretty_name="$(. /etc/os-release && printf '%s' "${PRETTY_NAME:-unknown}")"

  if [[ "$os_id" == "debian" && ( "$version_id" == "13" || "$codename" == "trixie" ) ]]; then
    log "Detected ${pretty_name}"
    return 0
  fi

  if [[ "$SKIP_OS_CHECK" -eq 1 ]]; then
    warn "Detected '${pretty_name}', expected Debian 13 (Trixie); continuing due to --skip-os-check"
    return 0
  fi

  die "Detected '${pretty_name}'. This script targets Debian 13 (Trixie); re-run with --skip-os-check to override."
}

check_root() {
  if [[ "$DRY_RUN" -eq 1 ]]; then
    return 0
  fi
  if [[ "$(id -u)" -ne 0 ]]; then
    die "Root privileges are required (re-run with sudo, or use --dry-run to preview)."
  fi
}

install_build_deps() {
  if [[ "$SKIP_DEPS" -eq 1 ]]; then
    log "Skipping apt dependency installation (--skip-deps)"
    return 0
  fi

  command -v apt-get >/dev/null 2>&1 || die "apt-get not found"

  local -a pkgs=(
    ca-certificates
    cmake
    ninja-build
    libssl-dev
    pkg-config
    python3
  )
  if [[ "$METHOD" == "deb" ]]; then
    pkgs+=(dpkg-dev file)
  fi

  log "Installing Debian 13 build dependencies..."
  run_cmd env DEBIAN_FRONTEND=noninteractive apt-get update
  run_cmd env DEBIAN_FRONTEND=noninteractive apt-get install --yes --no-install-recommends "${pkgs[@]}"
  if ! detect_gcc16; then
    if [[ "$DRY_RUN" -eq 0 ]] && command -v apt-cache >/dev/null 2>&1; then
      local candidate
      candidate="$(apt-cache policy g++-16 2>/dev/null | awk '/Candidate:/ {print $2}' || true)"
      if [[ -n "$candidate" && "$candidate" != "(none)" ]]; then
        log "Installing g++-16 from configured apt repositories..."
        run_cmd env DEBIAN_FRONTEND=noninteractive apt-get install --yes --no-install-recommends g++-16
      fi
    fi
  fi
}

verify_toolchain() {
  if detect_gcc16; then
    log "Using GCC compiler: ${DETECTED_CXX} (${DETECTED_CXX_VER})"
  elif [[ "$DRY_RUN" -eq 1 ]]; then
    warn "No GCC >= 16.2 compiler currently detected (continuing dry-run with '${CXX_OVERRIDE:-g++}')."
    if [[ -n "$OLD_CXX_FOUND" ]]; then
      warn "Found older compiler: ${OLD_CXX_FOUND}"
    fi
    DETECTED_CXX="${CXX_OVERRIDE:-g++}"
  else
    local details=""
    if [[ -n "$OLD_CXX_FOUND" ]]; then
      details=" (found ${OLD_CXX_FOUND})"
    fi
    cat >&2 <<EOF
[install-debian13] ERROR: 9ns requires GCC 16.2+ (GNU g++)${details}.
Debian 13 (Trixie) default repositories ship GCC 14, not GCC 16.2+.

Options:
  1. Pass an installed GCC 16.2+ compiler: --cxx /path/to/g++
  2. Build inside the CI container image (gcc:16.2.0-trixie) and produce a .deb
  3. Install a prebuilt .deb package directly (no compiler needed):
       sudo $0 --deb /path/to/9ns_<version>_<arch>.deb
EOF
    exit 1
  fi

  if [[ "$DRY_RUN" -eq 0 ]]; then
    if ! command -v cmake >/dev/null 2>&1; then
      die "cmake not found (remove --skip-deps or install cmake >= 3.25)"
    fi
    local cmake_ver
    cmake_ver="$(cmake --version | awk 'NR==1 {print $3}')"
    if ! version_ge "$cmake_ver" "3.25"; then
      die "CMake 3.25+ is required (found ${cmake_ver})"
    fi

    command -v ninja >/dev/null 2>&1 || die "ninja not found (remove --skip-deps or install ninja-build)"

    if ! command -v pkg-config >/dev/null 2>&1; then
      die "pkg-config not found (remove --skip-deps or install pkg-config)"
    fi
    if ! pkg-config --exists openssl; then
      die "OpenSSL development files not found (install libssl-dev)"
    fi
    local openssl_ver
    openssl_ver="$(pkg-config --modversion openssl)"
    if ! version_ge "$openssl_ver" "3.5"; then
      die "OpenSSL 3.5+ is required (found ${openssl_ver}). Debian 13 (Trixie) ships OpenSSL 3.5+."
    fi
    log "Detected CMake ${cmake_ver}, OpenSSL ${openssl_ver}"
  fi
}

build_from_source() {
  if [[ ! -f "${REPO_ROOT}/CMakeLists.txt" ]]; then
    die "CMakeLists.txt not found at ${REPO_ROOT}. Run this script from a 9ns checkout or pass --deb."
  fi

  local jobs="$JOBS"
  if [[ -z "$jobs" ]]; then
    jobs="$(nproc 2>/dev/null || printf '2')"
  fi

  log "Configuring 9ns (Release, Ninja, compiler: ${DETECTED_CXX})..."
  if [[ "$USE_PRESET" -eq 1 ]]; then
    run_in_dir "$REPO_ROOT" cmake --preset gcc16-cxx26 -DCMAKE_CXX_COMPILER="$DETECTED_CXX"
    log "Building 9ns with ${jobs} parallel job(s)..."
    run_in_dir "$REPO_ROOT" cmake --build --preset gcc16-cxx26 --parallel "$jobs"
    if [[ "$RUN_TESTS" -eq 1 ]]; then
      log "Running CTest suite..."
      run_in_dir "$REPO_ROOT" ctest --preset gcc16-cxx26 --output-on-failure
    fi
  else
    run_cmd cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER="$DETECTED_CXX" \
      -DNINE_BUILD_SERVER=ON -DNS9_BUILD_DESKTOP=OFF -DBUILD_TESTING=ON
    log "Building 9ns with ${jobs} parallel job(s)..."
    run_cmd cmake --build "$BUILD_DIR" --parallel "$jobs"
    if [[ "$RUN_TESTS" -eq 1 ]]; then
      log "Running CTest suite..."
      run_cmd ctest --test-dir "$BUILD_DIR" --output-on-failure
    fi
  fi
}

install_deb_file() {
  local deb="$1"
  local refresh_apt="${2:-1}"
  if [[ "$DRY_RUN" -eq 0 && ! -f "$deb" ]]; then
    die ".deb package not found: ${deb}"
  fi
  if [[ "$refresh_apt" -eq 1 && "$SKIP_DEPS" -eq 0 ]]; then
    command -v apt-get >/dev/null 2>&1 || die "apt-get not found"
    run_cmd env DEBIAN_FRONTEND=noninteractive apt-get update
  fi
  log "Installing package: ${deb}"
  # Path is already absolute, so apt-get treats it as a local package file
  # and automatically resolves shared-library dependencies.
  run_cmd env DEBIAN_FRONTEND=noninteractive apt-get install --yes --no-install-recommends "$deb"
}

package_and_install_deb() {
  log "Packaging .deb via CPack..."
  run_in_dir "$BUILD_DIR" cpack -G DEB

  local deb=""
  if [[ "$DRY_RUN" -eq 1 ]]; then
    deb="${BUILD_DIR}/9ns_<version>_<arch>.deb"
  else
    deb="$(find "$BUILD_DIR" -maxdepth 1 -type f -name '9ns_*.deb' -printf '%T@ %p\n' | sort -nr | head -n1 | cut -d' ' -f2-)"
    if [[ -z "$deb" || ! -f "$deb" ]]; then
      die "CPack did not produce a 9ns_*.deb file in ${BUILD_DIR}"
    fi
  fi

  install_deb_file "$deb" 0
  INSTALLED_BIN="/usr/bin/9ns"
  INSTALLED_EXAMPLE_CFG="/usr/share/9ns/9ns.example.yaml"
}

ensure_system_user() {
  if [[ "$DRY_RUN" -eq 0 ]] && id 9ns >/dev/null 2>&1; then
    return 0
  fi

  local sysusers_file="${PREFIX}/lib/sysusers.d/9ns.conf"
  if command -v systemd-sysusers >/dev/null 2>&1 && { [[ "$DRY_RUN" -eq 1 ]] || [[ -f "$sysusers_file" ]]; }; then
    run_cmd systemd-sysusers "$sysusers_file"
  fi
  if [[ "$DRY_RUN" -eq 1 ]] || ! id 9ns >/dev/null 2>&1; then
    run_cmd useradd --system --no-create-home --home-dir "$STATE_DIR" --shell /usr/sbin/nologin 9ns
  fi
}

install_prefix() {
  log "Installing 9ns into ${PREFIX}..."
  run_cmd cmake --install "$BUILD_DIR" --prefix "$PREFIX"
  INSTALLED_BIN="${PREFIX}/bin/9ns"
  INSTALLED_EXAMPLE_CFG="${PREFIX}/share/9ns/9ns.example.yaml"

  ensure_system_user

  local src_unit="${PREFIX}/lib/systemd/system/9ns.service"
  local dst_unit="/etc/systemd/system/9ns.service"
  if [[ "$PREFIX" != "/usr" ]]; then
    log "Installing systemd unit to ${dst_unit}..."
    run_cmd install -d -m 0755 /etc/systemd/system
    run_cmd install -m 0644 "$src_unit" "$dst_unit"

    # systemd's default PATH includes /usr/bin and /usr/local/bin; pin an
    # absolute ExecStart path when installing under any other prefix.
    if [[ "$PREFIX" != "/usr/local" ]]; then
      local dropin="/etc/systemd/system/9ns.service.d/execstart.conf"
      log "Pinning ExecStart=${INSTALLED_BIN} in ${dropin}..."
      write_file "$dropin" "[Service]
ExecStart=
ExecStart=${INSTALLED_BIN} --config=${CONFIG_PATH} --work-dir=${STATE_DIR}
"
    fi
  fi

  if command -v systemctl >/dev/null 2>&1 && [[ -d /run/systemd/system ]]; then
    run_cmd systemctl daemon-reload
  fi
}

configure_state_and_yaml() {
  log "Ensuring state directory ${STATE_DIR} (0700, 9ns:9ns)..."
  run_cmd install -d -m 0700 -o 9ns -g 9ns "$STATE_DIR"

  local template_src=""
  if [[ "$CONFIG_TEMPLATE" == "server" ]]; then
    template_src="${REPO_ROOT}/config/9ns.server.yaml"
    if [[ ! -f "$template_src" ]]; then
      die "Server config template not found at ${template_src} (available from a repository checkout)."
    fi
  else
    if [[ -f "$INSTALLED_EXAMPLE_CFG" ]]; then
      template_src="$INSTALLED_EXAMPLE_CFG"
    elif [[ -f "${REPO_ROOT}/config/9ns.example.yaml" ]]; then
      template_src="${REPO_ROOT}/config/9ns.example.yaml"
    elif [[ "$DRY_RUN" -eq 1 ]]; then
      template_src="$INSTALLED_EXAMPLE_CFG"
    else
      die "Example config not found at ${INSTALLED_EXAMPLE_CFG}"
    fi
  fi

  if [[ "$DRY_RUN" -eq 0 && -e "$CONFIG_PATH" ]]; then
    log "Keeping existing configuration: ${CONFIG_PATH}"
  else
    log "Installing initial '${CONFIG_TEMPLATE}' config to ${CONFIG_PATH}..."
    run_cmd install -m 0600 -o 9ns -g 9ns "$template_src" "$CONFIG_PATH"
  fi

  if [[ "$CONFIG_TEMPLATE" == "server" && "$ENABLE_PORT53" -eq 0 ]]; then
    warn "config/9ns.server.yaml binds 0.0.0.0:53. Under the hardened systemd unit"
    warn "(empty CapabilityBoundingSet), port 53 requires --enable-port53 or firewall NAT."
  fi

  log "Validating configuration..."
  run_cmd "$INSTALLED_BIN" --config "$CONFIG_PATH" --check-config
}

configure_port53_dropin() {
  if [[ "$ENABLE_PORT53" -ne 1 ]]; then
    return 0
  fi
  local dropin="/etc/systemd/system/9ns.service.d/port53.conf"
  log "Granting CAP_NET_BIND_SERVICE via ${dropin}..."
  warn "Port 53 drop-in widens the service's capability set (CAP_NET_BIND_SERVICE)."
  write_file "$dropin" "[Service]
CapabilityBoundingSet=CAP_NET_BIND_SERVICE
AmbientCapabilities=CAP_NET_BIND_SERVICE
"
  if command -v systemctl >/dev/null 2>&1 && [[ -d /run/systemd/system ]]; then
    run_cmd systemctl daemon-reload
  fi
}

handle_systemd_service() {
  if [[ "$ENABLE_SERVICE" -ne 1 ]]; then
    return 0
  fi

  if ! command -v systemctl >/dev/null 2>&1 || [[ ! -d /run/systemd/system ]]; then
    warn "systemd is not active in this environment; skipping systemctl enable --now 9ns"
    return 0
  fi

  log "Enabling and starting 9ns.service..."
  run_cmd systemctl enable --now 9ns
}

print_summary() {
  log "Verifying installed binary..."
  run_cmd "$INSTALLED_BIN" --version

  cat <<EOF

9ns installation complete.

  Binary:  ${INSTALLED_BIN}
  Config:  ${CONFIG_PATH}
  State:   ${STATE_DIR}
  Unit:    9ns.service

Next steps:
  1. Review ${CONFIG_PATH} before exposing any non-loopback address.
  2. Validate edits with:
       ${INSTALLED_BIN} --config ${CONFIG_PATH} --check-config
EOF

  if [[ "$ENABLE_SERVICE" -eq 0 ]]; then
    cat <<'EOF'
  3. Enable and start the service (not auto-enabled by default):
       sudo systemctl enable --now 9ns
       sudo journalctl -u 9ns -f
EOF
  else
    cat <<'EOF'
  3. Inspect service status and logs:
       sudo systemctl status 9ns
       sudo journalctl -u 9ns -f
EOF
  fi

  if [[ "$CONFIG_TEMPLATE" == "server" ]]; then
    cat <<EOF
  4. Verify (server config binds DNS 0.0.0.0:53):
       ${INSTALLED_BIN} --config ${CONFIG_PATH} personal health
       dig @127.0.0.1 example.com
EOF
  else
    cat <<EOF
  4. Verify (example loopback config binds DNS 127.0.0.1:15353):
       ${INSTALLED_BIN} --config ${CONFIG_PATH} personal health
       dig @127.0.0.1 -p 15353 example.com
EOF
  fi

  cat <<'EOF'

Uninstall:
EOF
  if [[ -n "$DEB_PATH" || "$METHOD" == "deb" ]]; then
    printf '  sudo apt remove 9ns\n'
  else
    printf '  sudo systemctl disable --now 9ns\n'
    printf '  sudo rm -f /etc/systemd/system/9ns.service\n'
    printf '  sudo rm -rf /etc/systemd/system/9ns.service.d\n'
    printf '  sudo rm -rf %q %q %q %q %q\n' \
      "${PREFIX}/bin/9ns" \
      "${PREFIX}/share/9ns" \
      "${PREFIX}/share/doc/9ns" \
      "${PREFIX}/lib/systemd/system/9ns.service" \
      "${PREFIX}/lib/sysusers.d/9ns.conf"
    printf '  sudo systemctl daemon-reload\n'
  fi
}

main() {
  parse_args "$@"
  check_os
  check_root

  INSTALLED_BIN="/usr/bin/9ns"
  INSTALLED_EXAMPLE_CFG="/usr/share/9ns/9ns.example.yaml"

  if [[ -n "$DEB_PATH" ]]; then
    install_deb_file "$DEB_PATH"
    INSTALLED_BIN="/usr/bin/9ns"
    INSTALLED_EXAMPLE_CFG="/usr/share/9ns/9ns.example.yaml"
  elif [[ "$METHOD" == "deb" ]]; then
    install_build_deps
    verify_toolchain
    build_from_source
    package_and_install_deb
  else
    install_build_deps
    verify_toolchain
    build_from_source
    install_prefix
  fi

  configure_state_and_yaml
  configure_port53_dropin
  handle_systemd_service
  print_summary
}

main "$@"
