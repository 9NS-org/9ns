add_test(NAME nine_integration_smoke
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/integration_smoke.py"
          "$<TARGET_FILE:nine_server>")
set_tests_properties(nine_integration_smoke PROPERTIES
  TIMEOUT 75 LABELS "integration;network-local")
add_test(NAME nine_benchmark_harness_tests
  COMMAND "${Python3_EXECUTABLE}" -m unittest discover
          -s "${PROJECT_SOURCE_DIR}/tests/bench" -p "test_*.py")
set_tests_properties(nine_benchmark_harness_tests PROPERTIES
  TIMEOUT 90 LABELS "unit;network-local")
