#!/usr/bin/env bash

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
out="${root}/build/perf"
cxx="${CXX:-g++}"

mkdir -p "${out}"
"${cxx}" -std=c++23 -O2 -Wall -Wextra "${root}/tools/perf/matchpattern_oracle.cpp" \
    -o "${out}/matchpattern_oracle"
exec "${out}/matchpattern_oracle"
