#!/usr/bin/env bash
#   scripts/perf/run-pure-core.sh
#
# Builds and runs the pure-core microbenchmarks (tools/perf/pure_core_bench.cpp).
#
# These measure the parts of the hot path that need neither Qt nor the network: wire encode/decode,
# cache-key construction, the reply cache and rule matching. They therefore run on any stock g++,
# which is why they exist: the full application harness (prompt P14) needs the pinned toolchain
# (GCC 16.2.x + Qt 6.12.1), and this keeps the CPU/memory work measurable meanwhile.
#
# The numbers are a lower bound on application cost. Do not compare them with wall-clock latency of a
# running resolver: there is no socket, no scheduler and no Qt here.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
out="${root}/build/perf"
inc="${out}/inc"
bin="${out}/pure_core_bench"
json_version="3.11.3"

cxx="${CXX:-g++}"
if ! command -v "${cxx}" >/dev/null 2>&1; then
    echo "error: ${cxx} not found" >&2
    exit 1
fi

mkdir -p "${inc}/nlohmann" "${out}/obj"

# nlohmann-json is header-only. Use an installed copy when one is visible, otherwise fetch the
# single header from the official release tarball into the build directory (never into the tree).
if [ -n "${JSON_INC:-}" ]; then
    inc="${JSON_INC}"
elif [ -f "${inc}/nlohmann/json.hpp" ]; then
    :
elif [ -f /usr/include/nlohmann/json.hpp ]; then
    inc="/usr/include"
else
    echo "Fetching nlohmann/json ${json_version} single header into ${inc}"
    work="$(mktemp -d)"
    trap 'rm -rf "${work}"' EXIT
    curl -fsSL "https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v${json_version}" \
        -o "${work}/json.tar.gz"
    tar -xzf "${work}/json.tar.gz" -C "${inc}/nlohmann" --strip-components=3 \
        "json-${json_version}/single_include/nlohmann/json.hpp"
fi

# Sources that need no Qt. Keep this list in sync with the microbenchmark's includes.
sources=(
    src/core/DnsMessage.cpp
    src/core/Config.cpp
    src/transports/Stamp.cpp
    src/core/Rules.cpp
    src/core/Cache.cpp
    src/core/DnsSec.cpp
)

flags=(-std=c++23 -O2 -Isrc -I"${inc}" -Wno-mismatched-new-delete)

echo "Compiling (${cxx}, -O2)"
for source in "${sources[@]}"; do
    obj="${out}/obj/$(basename "${source}" .cpp).o"
    ( cd "${root}" && "${cxx}" "${flags[@]}" -c "${source}" -o "${obj}" )
done

( cd "${root}" && "${cxx}" "${flags[@]}" tools/perf/pure_core_bench.cpp \
    "${out}"/obj/*.o -o "${bin}" )

echo "Running ${bin}"
exec "${bin}"
