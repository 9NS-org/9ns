# Fixture for cmake/ArchitectureChecks.cmake: stub targets with the production
# names, so each guardrail can be shown to accept a clean tree and to reject a
# violation.  test_architecture.cmake configures it once per case.
cmake_minimum_required(VERSION 3.25)
project(architecture_fixture LANGUAGES NONE)

set(_sources dns.cpp)
if(NOT CASE STREQUAL "unregistered_source")
  list(APPEND _sources extra.cpp)
endif()
if(CASE STREQUAL "forbidden_include")
  list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/upward.cpp")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/upward.cpp" "#include \"config/config.hpp\"\n")
endif()

add_library(nine_dns INTERFACE ${_sources})
foreach(_target IN ITEMS nine_core nine_server)
  add_library(${_target} INTERFACE)
endforeach()
# The guardrails read LINK_LIBRARIES and SOURCES, as set by the real targets.
if(CASE STREQUAL "forbidden_link")
  set_property(TARGET nine_core PROPERTY LINK_LIBRARIES nine_server)
endif()

if(CASE STREQUAL "duplicate_source")
  set_property(TARGET nine_core APPEND PROPERTY SOURCES "./extra.cpp")
endif()

include("${NINE_ARCHITECTURE_CHECKS}")
message(STATUS "architecture fixture accepted")
