# Production targets, defined bottom-up in dependency order:
#
#   nine_dns        leaf: DNS wire codec, DNSSEC, network address types
#   nine_core       config, config manager, DNS service, control socket, JSON/log/version
#   nine_server     executable (installed as `9ns`); composition root
#
# Each target owns exactly one source directory below src/dnsserver/:
#
#   dns/          nine_dns
#   core/         nine_core
#     core/<area>/               app/        nine_server (main.cpp)
#
# Link direction is enforced by cmake/ArchitectureChecks.cmake, included at
# the end of this file. New sources must be added to the target that owns
# them here; the configure step fails when one is missing.
#
# Preserve nine_core source order for unity batches; insert new core sources
# by basename. Other targets keep alphabetical source paths.

# Directory scope, so this covers every production target below and leaves the
# test suites alone.
if(NINE_WARNINGS_AS_ERRORS)
  set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
endif()

# Leaf domain library: DNS wire codec, DNSSEC primitives, and network address
# types.  It depends only on the C++ standard library and OpenSSL.
add_library(nine_dns STATIC
  dns/dns.cpp
  dns/dnssec.cpp
  dns/net.cpp
)
target_link_libraries(nine_dns
  PUBLIC nine_headers OpenSSL::SSL OpenSSL::Crypto Threads::Threads
  PRIVATE nine_warnings
)

# Server runtime: typed config, config manager, DNS service, control socket,
# JSON/log/version helpers.
add_library(nine_core STATIC
  core/config/config.cpp
  core/config/configmgr.cpp
  core/net/dnsserve.cpp
  core/service/ctlsvc.cpp
  core/service/dnssvc.cpp
  core/json.cpp
  core/log.cpp
  core/version.cpp
  core/util/renameio.cpp
)
target_compile_definitions(nine_core PRIVATE NINE_VERSION="${NINE_VERSION}" NINE_CHANNEL="${NINE_CHANNEL}")
target_link_libraries(nine_core
  PUBLIC nine_headers nine_dns Threads::Threads OpenSSL::SSL OpenSSL::Crypto
  PRIVATE nine_warnings
)

# Composition root.  The target is named nine_server so it can coexist with
# the desktop app's 9ns target; the installed binary is named 9ns.
add_executable(nine_server app/main.cpp)
set_target_properties(nine_server PROPERTIES OUTPUT_NAME 9ns)
if(NS9_BUILD_DESKTOP)
  set_target_properties(nine_server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/server")
endif()
target_link_libraries(nine_server PRIVATE nine_core nine_test_warnings)

# Optional CMake unity-build configuration for the production libraries.
if(NINE_ENABLE_UNITY_BUILD)
  foreach(_target IN ITEMS nine_dns nine_core)
    set_target_properties("${_target}" PROPERTIES
      UNITY_BUILD ON
      UNITY_BUILD_BATCH_SIZE 8)
  endforeach()
endif()

# Enforced layering (see the header of cmake/ArchitectureChecks.cmake).
# Must run last, after every production target above is defined.
include(ArchitectureChecks)
