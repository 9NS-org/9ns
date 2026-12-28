# Regression tests for the build system itself.
add_test(NAME nine_architecture_checks
  COMMAND "${CMAKE_COMMAND}"
          "-DNINE_ARCHITECTURE_CHECKS=${PROJECT_SOURCE_DIR}/cmake/ArchitectureChecks.cmake"
          "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/architecture"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/architecture/test_architecture.cmake")
set_tests_properties(nine_architecture_checks PROPERTIES TIMEOUT 60 LABELS unit)

add_test(NAME nine_server_boundary
  COMMAND "${CMAKE_COMMAND}" "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/server-boundary"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/test_server_boundary.cmake")
get_target_property(nine_actual_roots nine_headers INTERFACE_INCLUDE_DIRECTORIES)
add_test(NAME nine_server_roots
  COMMAND "${CMAKE_COMMAND}" "-DSRC_ROOT=${PROJECT_SOURCE_DIR}/src"
          "-DACTUAL_ROOTS=${nine_actual_roots}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/check_server_roots.cmake")
add_test(NAME nine_server_layering
  COMMAND "${CMAKE_COMMAND}" "-DSRC_ROOT=${PROJECT_SOURCE_DIR}/src"
          -DSERVER_ONLY=ON -P "${PROJECT_SOURCE_DIR}/tests/check_layering.cmake")
set_tests_properties(nine_server_boundary nine_server_roots nine_server_layering
  PROPERTIES TIMEOUT 30 LABELS unit)
