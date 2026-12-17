# Keep native Linux and UCRT64 builds on the same release toolchain.
set(_ns9_ucrt64_toolchain OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_ns9_ucrt64_toolchain ON)
elseif(NOT CMAKE_CROSSCOMPILING)
    if("$ENV{MSYSTEM}" STREQUAL "UCRT64")
        set(_ns9_ucrt64_toolchain ON)
    elseif(CMAKE_CXX_COMPILER MATCHES "[Uu]crt64")
        set(_ns9_ucrt64_toolchain ON)
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU"
           AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16.2
           AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16.3
           AND WIN32)
        set(_ns9_ucrt64_toolchain ON)
    endif()
endif()

if(_ns9_ucrt64_toolchain)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR
       CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16.2 OR
       CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16.3)
        message(FATAL_ERROR
            "9NS native Linux/UCRT64 requires GCC 16.2.x; got ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}. "
            "In Qt Creator pick the Local UCRT64 preset (or a kit whose compiler is …/ucrt64/bin/c++.exe).")
    endif()
    set(CMAKE_CXX_STANDARD 26)
    set(NS9_QT_REQUIREMENT 6.12.1 EXACT)
    set(NS9_TOOLCHAIN_MODE "native-ucrt64")
else()
    set(CMAKE_CXX_STANDARD 17)
    set(NS9_QT_REQUIREMENT 6.5)
    set(NS9_TOOLCHAIN_MODE "legacy-cross")
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
