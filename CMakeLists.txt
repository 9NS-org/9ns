cmake_minimum_required(VERSION 3.21)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NS9_VERSION LIMIT_COUNT 1)
string(STRIP "${NS9_VERSION}" NS9_VERSION)
# Re-run CMake when VERSION changes; file(STRINGS) alone records no dependency.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
if(NOT NS9_VERSION)
    message(FATAL_ERROR "VERSION is missing or empty at ${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
endif()

project(9ns VERSION ${NS9_VERSION} LANGUAGES CXX)
option(NINE_BUILD_SERVER "Build the Linux DNS server and filtering resolver" OFF)
option(NS9_BUILD_DESKTOP "Build the Qt desktop application" ON)
if(NINE_BUILD_SERVER AND NOT NS9_BUILD_DESKTOP)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
    option(BUILD_TESTING "Build the offline regression tests" ON)
    include(ProjectOptions)
    include(Dependencies)
    enable_testing()
    add_subdirectory(src/dnsserver)
    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()
    include(Packaging)
    return()
endif()

add_compile_definitions(NS9_VERSION="${NS9_VERSION}")

option(NS9_CORE_ONLY "Build portable resolver libraries and offline core tests only" OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(CMAKE_CROSSCOMPILING)
        message(FATAL_ERROR "Use a native Linux builder for 9NS")
    endif()
    set(NS9_LINUX ON)
elseif(NOT WIN32)
    message(FATAL_ERROR "9NS supports Windows and Linux only")
endif()

include(cmake/NativeToolchain.cmake)
set(CMAKE_AUTORCC ON)

option(BUILD_TESTING "Build the offline regression tests" OFF)
# Prefer an explicit Qt6_DIR (Qt Creator / presets) so MSYS2 UCRT64 is not
# rejected when a helper toolchain briefly probes the wrong package version.
if(DEFINED ENV{QT6_DIR} AND NOT Qt6_DIR)
    set(Qt6_DIR "$ENV{QT6_DIR}")
endif()
if(NS9_CORE_ONLY)
    find_package(Qt6 ${NS9_QT_REQUIREMENT} REQUIRED COMPONENTS Core)
else()
    find_package(Qt6 ${NS9_QT_REQUIREMENT} REQUIRED COMPONENTS Widgets Svg LinguistTools)
    find_package(OpenSSL REQUIRED)

    # Prefer the vcpkg target; MSYS2 ships just headers and an import library.
    find_package(unofficial-sodium CONFIG QUIET)
    if(TARGET unofficial-sodium::sodium)
        set(NS9_SODIUM_TARGET unofficial-sodium::sodium)
    else()
        find_path(SODIUM_INCLUDE_DIR sodium.h REQUIRED)
        find_library(SODIUM_LIBRARY NAMES sodium libsodium REQUIRED)
        add_library(9ns_sodium UNKNOWN IMPORTED)
        set_target_properties(9ns_sodium PROPERTIES
            IMPORTED_LOCATION "${SODIUM_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${SODIUM_INCLUDE_DIR}")
        set(NS9_SODIUM_TARGET 9ns_sodium)
    endif()

    if(NS9_LINUX)
        find_package(Qt6 ${NS9_QT_REQUIREMENT} REQUIRED COMPONENTS Network)
        find_package(Threads REQUIRED)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(CURL9 REQUIRED IMPORTED_TARGET libcurl>=7.85)
        pkg_check_modules(SD9 REQUIRED IMPORTED_TARGET libsystemd)
    endif()
endif()

# nlohmann_json is header-only. Use an installed copy if CMake can see one,
# otherwise download the official release archive at configure time.
if(NS9_CORE_ONLY)
    find_package(nlohmann_json CONFIG REQUIRED)
else()
    find_package(nlohmann_json CONFIG QUIET)
endif()
if(NOT TARGET nlohmann_json::nlohmann_json)
    include(FetchContent)
    FetchContent_Declare(nlohmann_json
        URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
        URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d)
    FetchContent_MakeAvailable(nlohmann_json)
endif()

add_subdirectory(src/core)
add_subdirectory(src/transports)

qt_standard_project_setup()

if(NS9_CORE_ONLY)
    if(BUILD_TESTING)
        include(CTest)
        add_subdirectory(tests)
    endif()
    return()
endif()

add_subdirectory(src/web)
add_subdirectory(src/linux)
add_subdirectory(src/ui)
qt_add_translations(9ns TS_FILES ${NS9_TRANSLATION_TS_FILES})

if(NINE_BUILD_SERVER)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "NINE_BUILD_SERVER is Linux-only")
    endif()
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
    include(ProjectOptions)
    include(Dependencies)
    add_subdirectory(src/dnsserver)
endif()

if(NS9_LINUX)
    install(TARGETS 9ns RUNTIME DESTINATION bin)
    install(TARGETS 9nsd RUNTIME DESTINATION libexec/9ns)
    install(FILES packaging/linux/9ns.service packaging/linux/9ns-dns.service
            DESTINATION lib/systemd/system)
    install(PROGRAMS packaging/linux/9ns-dns DESTINATION libexec/9ns)
    install(FILES packaging/linux/config.json DESTINATION share/9ns)
    install(FILES packaging/linux/9ns.desktop DESTINATION share/applications)
    install(FILES src/resources/9ns-mark.svg DESTINATION share/icons/hicolor/scalable/apps RENAME 9ns.svg)
    install(FILES LICENSE DESTINATION share/doc/9ns RENAME copyright)
endif()

set(NS9_TRANSLATION_QM_FILES)
foreach(translation_file IN LISTS NS9_TRANSLATION_TS_FILES)
    get_filename_component(translation_name "${translation_file}" NAME_WE)
    list(APPEND NS9_TRANSLATION_QM_FILES "${CMAKE_CURRENT_BINARY_DIR}/${translation_name}.qm")
endforeach()

if(NS9_LINUX)
    include(packaging/linux/packages.cmake)
endif()

# Opt-in offline regression tests. Release builds keep the dependency set above;
# Qt6::Test is only looked up by tests/CMakeLists.txt.
if(BUILD_TESTING)
    include(CTest)
    enable_testing()
    add_subdirectory(tests)
endif()

# P14: opt-in performance harness. Never part of the default offline suite; it
# measures the pure core and the resolver paths (no adapters, no services, no
# network beyond loopback) and writes nothing into the tree.
option(NS9_BUILD_PERF_HARNESS "Build the opt-in performance harness" OFF)
if(NS9_BUILD_PERF_HARNESS)
    add_executable(pure_core_bench tools/perf/pure_core_bench.cpp)
    target_include_directories(pure_core_bench PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(pure_core_bench PRIVATE ns9_core ns9_config nlohmann_json::nlohmann_json)

    add_executable(app_perf_harness
        tools/perf/app_perf_harness.cpp
        ${CMAKE_SOURCE_DIR}/src/core/net/ForwardProxy.cpp
        ${CMAKE_SOURCE_DIR}/src/ui/models/QueryLogModel.cpp
    )
    target_include_directories(app_perf_harness PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(app_perf_harness PRIVATE
        -Wl,--start-group ns9_transports ns9_core -Wl,--end-group
        ns9_config ns9_proxy_protocol Qt6::Core Qt6::Widgets ${NS9_SODIUM_TARGET})
    if(WIN32)
        target_compile_definitions(app_perf_harness PRIVATE UNICODE _UNICODE NOMINMAX)
        target_link_libraries(app_perf_harness PRIVATE
            OpenSSL::SSL OpenSSL::Crypto ws2_32 winhttp psapi crypt32)

        # GUI idle harness: the real window and the real engine sources, but the
        # engine is never started. Windows-only because the app target it mirrors
        # is the Windows one. It reuses the 9ns target's source list minus the
        # entry point, so it cannot drift from what the application builds.
        add_executable(app_perf_harness_gui tools/perf/app_perf_harness_gui.cpp)
        get_target_property(ns9_application_sources 9ns SOURCES)
        list(FILTER ns9_application_sources EXCLUDE REGEX "src/main\\.cpp$|app\\.rc$")
        target_sources(app_perf_harness_gui PRIVATE ${ns9_application_sources})
        target_include_directories(app_perf_harness_gui PRIVATE ${CMAKE_SOURCE_DIR}/src)
        target_compile_definitions(app_perf_harness_gui PRIVATE UNICODE _UNICODE NOMINMAX)
        target_link_libraries(app_perf_harness_gui PRIVATE
            ns9_proxy_protocol ns9_dns_wire ns9_config
            Qt6::Widgets Qt6::Svg ${NS9_SODIUM_TARGET}
            OpenSSL::SSL OpenSSL::Crypto nlohmann_json::nlohmann_json
            ws2_32 winhttp advapi32 iphlpapi fwpuclnt shell32 crypt32 secur32 psapi)
    endif()
endif()
