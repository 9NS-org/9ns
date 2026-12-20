#!/usr/bin/env bash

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

sources=(
    src/core/wire/DnsMessage.cpp
    src/core/config/Config.cpp
    src/core/config/Stamp.cpp
    src/core/resolver/Rules.cpp
    src/core/resolver/Cache.cpp
    src/core/wire/DnsSec.cpp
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
