#!/usr/bin/env bash
#   scripts/perf/run-matchpattern-oracle.sh
#
# Differential oracle for Rules::matchPattern. The matcher's wildcard branch replaced two
# std::string temporaries with string_views; this proves the verdict is unchanged for every input the
# harness can generate. Run it after any edit to that function, before the change is proposed.
#
# Exits non-zero on the first corpus that disagrees, and prints the disagreeing input.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
out="${root}/build/perf"
cxx="${CXX:-g++}"

mkdir -p "${out}"
"${cxx}" -std=c++23 -O2 -Wall -Wextra "${root}/tools/perf/matchpattern_oracle.cpp" \
    -o "${out}/matchpattern_oracle"
exec "${out}/matchpattern_oracle"
