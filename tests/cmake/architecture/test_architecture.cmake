# Runs cmake/ArchitectureChecks.cmake over the fixture project next to this
# file:
#
#   cmake -DNINE_ARCHITECTURE_CHECKS=<module> -DWORK_DIR=<dir> -P test_architecture.cmake

function(expect case expected_result expected_output)
  set(_build "${WORK_DIR}/${case}")
  file(REMOVE_RECURSE "${_build}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${CMAKE_CURRENT_LIST_DIR}" -B "${_build}"
            "-DCASE=${case}" "-DNINE_ARCHITECTURE_CHECKS=${NINE_ARCHITECTURE_CHECKS}"
    RESULT_VARIABLE _result
    OUTPUT_VARIABLE _output
    ERROR_VARIABLE _output)
  # CMake wraps long messages, so compare with single spaces.
  string(REGEX REPLACE "[ \t\r\n]+" " " _flat "${_output}")
  string(FIND "${_flat}" "${expected_output}" _found)
  if((expected_result STREQUAL "pass" AND NOT _result EQUAL 0) OR
     (expected_result STREQUAL "fail" AND _result EQUAL 0) OR _found EQUAL -1)
    message(SEND_ERROR
      "case ${case}: expected to ${expected_result} with \"${expected_output}\", "
      "got exit code ${_result}:\n${_output}")
  endif()
endfunction()

expect(clean pass "architecture fixture accepted")
expect(unregistered_source fail "no target compiles these sources; add them to src/dnsserver/CMakeLists.txt: extra.cpp")
expect(forbidden_link fail "nine_core must not link to nine_server")
expect(forbidden_include fail "includes config/config.hpp")
expect(duplicate_source fail "duplicate source registration: extra.cpp")
