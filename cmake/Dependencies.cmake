# External dependencies.
find_package(OpenSSL 3.5 REQUIRED)
find_package(Threads REQUIRED)
if(NINE_BUILD_INTEGRATION_TESTS)
  find_package(Python3 3.8 COMPONENTS Interpreter REQUIRED)
endif()
