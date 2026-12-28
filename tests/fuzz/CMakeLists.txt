# Fuzz targets.
set(NINE_FUZZ_TARGETS dns config json)

if(NINE_FUZZ_LIBFUZZER)
  set(_fuzz_engine "${NINE_FUZZ_ENGINE}")
  if(NOT _fuzz_engine AND DEFINED ENV{LIB_FUZZING_ENGINE})
    set(_fuzz_engine "$ENV{LIB_FUZZING_ENGINE}")
  endif()

  foreach(_target IN LISTS NINE_FUZZ_TARGETS)
    add_executable(nine_fuzz_${_target} fuzz_targets.cpp)
    target_link_libraries(nine_fuzz_${_target} PRIVATE nine_core nine_test_warnings)
    target_compile_definitions(nine_fuzz_${_target} PRIVATE
      NINE_FUZZ_LIBFUZZER=1
      NINE_FUZZ_TARGET="${_target}")
    if(_fuzz_engine)
      target_link_libraries(nine_fuzz_${_target} PRIVATE "${_fuzz_engine}")
    else()
      target_compile_options(nine_fuzz_${_target} PRIVATE -fsanitize=fuzzer,address)
      target_link_options(nine_fuzz_${_target} PRIVATE -fsanitize=fuzzer,address)
    endif()
    set(_corpus_dir "${CMAKE_CURRENT_BINARY_DIR}/corpus/${_target}")
    file(MAKE_DIRECTORY "${_corpus_dir}")
    file(GLOB _seeds CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/tests/corpus/${_target}/*")
    if(_seeds)
      file(COPY ${_seeds} DESTINATION "${_corpus_dir}")
    endif()
    add_test(NAME nine_fuzz_${_target}_smoke
      COMMAND nine_fuzz_${_target} "${_corpus_dir}" -runs=512)
    set_tests_properties(nine_fuzz_${_target}_smoke PROPERTIES
      LABELS fuzz TIMEOUT 120)
  endforeach()
else()
  nine_add_test(nine_fuzz_tests fuzz_targets.cpp
    LINK nine_core
    SOURCE_DIR
    ARGS -n 200
    LABELS fuzz-smoke)
endif()
