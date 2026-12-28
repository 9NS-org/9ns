# Project-wide build settings

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "9ns is Linux-only (Debian-based .deb and Fedora-based .rpm targets); no other OS is supported or planned")
endif()

set(NINE_VERSION "v${PROJECT_VERSION}" CACHE STRING "Version string embedded in the executable/package")
set(NINE_CHANNEL "development" CACHE STRING "Release channel embedded in the executable")
option(NINE_FUZZ_LIBFUZZER "Build libFuzzer fuzz targets instead of the standalone fuzz driver (Clang; see tests/fuzz/CMakeLists.txt)" OFF)
set(NINE_FUZZ_ENGINE "" CACHE FILEPATH "libFuzzer engine archive to link fuzz targets against (empty: $LIB_FUZZING_ENGINE, else -fsanitize=fuzzer)")
option(NINE_ENABLE_COVERAGE "Build with gcov coverage instrumentation (--coverage -O0 -g)" OFF)
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  if(NOT (NINE_FUZZ_LIBFUZZER AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
    message(FATAL_ERROR "9ns requires GCC 16.2 (found ${CMAKE_CXX_COMPILER_ID}); Clang is supported only for libFuzzer builds (-DNINE_FUZZ_LIBFUZZER=ON)")
  endif()
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16.2)
  message(FATAL_ERROR "9ns requires GCC 16.2+, found ${CMAKE_CXX_COMPILER_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

option(NINE_BUILD_BENCHMARKS "Build microbenchmark executable (not part of CTest)" OFF)
option(NINE_ENABLE_GCC_ANALYZER "Enable GCC -fanalyzer diagnostics" OFF)
option(NINE_BUILD_FUZZ_SMOKE "Build deterministic fuzz smoke test" ON)
option(NINE_BUILD_INTEGRATION_TESTS "Register local server integration tests" ON)
option(NINE_ENABLE_UNITY_BUILD "Compile production targets as CMake unity batches" OFF)
option(NINE_WARNINGS_AS_ERRORS "Fail the build on any compiler warning in the production targets (src/)" OFF)
if(NINE_ENABLE_GCC_ANALYZER)
  add_compile_options(-fanalyzer)
endif()
if(NINE_ENABLE_COVERAGE)
  add_compile_options(--coverage -O0 -g)
  add_link_options(--coverage)
endif()
add_library(nine_headers INTERFACE)
target_include_directories(nine_headers INTERFACE
  "${PROJECT_SOURCE_DIR}/src/dnsserver"
  "${PROJECT_SOURCE_DIR}/src/dnsserver/core"
)
add_library(nine_warnings INTERFACE)
target_compile_options(nine_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow
)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options(nine_warnings INTERFACE -fdiagnostics-color=always)
endif()
add_library(nine_test_warnings INTERFACE)
target_compile_options(nine_test_warnings INTERFACE -Wall -Wextra -Wpedantic)
add_library(nine_test_strict_warnings INTERFACE)
target_compile_options(nine_test_strict_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow
)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options(nine_test_strict_warnings INTERFACE -fdiagnostics-color=always)
endif()
