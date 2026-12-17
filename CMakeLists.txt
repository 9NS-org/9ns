cmake_minimum_required(VERSION 3.21)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NS9_VERSION LIMIT_COUNT 1)
string(STRIP "${NS9_VERSION}" NS9_VERSION)
# Re-run CMake when VERSION changes; file(STRINGS) alone records no dependency.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
if(NOT NS9_VERSION)
    message(FATAL_ERROR "VERSION is missing or empty at ${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
endif()

project(9ns VERSION ${NS9_VERSION} LANGUAGES CXX)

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

add_library(ns9_proxy_protocol STATIC src/core/ProxyProtocol.cpp)
target_include_directories(ns9_proxy_protocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_library(ns9_dns_wire STATIC src/core/DnsMessage.cpp)
target_include_directories(ns9_dns_wire PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(WIN32)
    target_compile_definitions(ns9_dns_wire PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(ns9_dns_wire PRIVATE ws2_32)
endif()

add_library(ns9_config STATIC
    src/core/Config.cpp
    src/transports/Stamp.cpp
)
target_include_directories(ns9_config PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ns9_config PRIVATE nlohmann_json::nlohmann_json)

qt_standard_project_setup()

if(NS9_CORE_ONLY)
    if(BUILD_TESTING)
        include(CTest)
        add_subdirectory(tests)
    endif()
    return()
endif()

set(NS9_ENGINE_SOURCES
    src/core/Cache.cpp
    src/core/DnsPolicyGuard.cpp
    src/core/DnsSec.cpp
    src/core/Engine.cpp
    src/core/ForwardProxy.cpp
    src/core/Logger.cpp
    src/core/NetworkDns.cpp
    src/core/Pool.cpp
    src/core/Proxy.cpp
    src/core/Resolver.cpp
    src/core/Rules.cpp
    src/transports/DnsCryptUpstream.cpp
    src/transports/DoqUpstream.cpp
    src/transports/DotUpstream.cpp
    src/transports/OdohUpstream.cpp
    src/transports/PlainUpstream.cpp
    src/transports/ProxyTunnel.cpp
    src/transports/Upstream.cpp
    src/transports/UpstreamPing.cpp
    src/web/PublicResolversLoader.cpp
)

set(NS9_UI_SOURCES
    src/ui/ConfigSession.cpp
    src/ui/Donate.cpp
    src/ui/ForwardProxyStatusWidget.cpp
    src/ui/MainWindow.cpp
    src/ui/PoolDialog.cpp
    src/ui/PublicResolverImport.cpp
    src/ui/PublicResolversDialog.cpp
    src/ui/PublicResolversProduction.cpp
    src/ui/QueryDetailsDialog.cpp
    src/ui/QueryLogModel.cpp
    src/ui/QueryLogFilterProxyModel.cpp
    src/ui/Localization.cpp
    src/ui/ResolverJobs.cpp
    src/ui/RuleDialog.cpp
    src/ui/SelectableTable.cpp
    src/ui/ServerDialog.cpp
    src/ui/StatusMetricsWidget.cpp
    src/ui/Theme.cpp
    src/ui/WizardDialog.cpp
    src/ui/pages/QueryLogPage.cpp
    src/ui/pages/RulesPage.cpp
    src/ui/pages/ServersPoolsPage.cpp
    src/ui/pages/SettingsPage.cpp
    src/ui/pages/SystemLogPage.cpp
)

set(NS9_TRANSLATION_TS_FILES
    translations/9ns_de.ts
    translations/9ns_ar.ts
    translations/9ns_fa.ts
    translations/9ns_zh_CN.ts
    translations/9ns_ko.ts
    translations/9ns_ja.ts
    translations/9ns_es.ts
    translations/9ns_ru.ts
    translations/9ns_hi.ts
    translations/9ns_ms.ts
    translations/9ns_hy.ts
    translations/9ns_tr.ts
    translations/9ns_fr.ts
)
if(WIN32)
    qt_add_executable(9ns WIN32
        ${NS9_ENGINE_SOURCES}
        ${NS9_UI_SOURCES}
        src/core/ProtectedDirectory.cpp
        src/core/RuntimeError.cpp
        src/core/SystemDns.cpp
        src/core/WindowsService.cpp
        src/core/WindowsServiceInstall.cpp
        src/main.cpp
        src/resources/resources.qrc
    )
    qt_add_translations(9ns TS_FILES ${NS9_TRANSLATION_TS_FILES})

    target_include_directories(9ns PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

    # The manifest asks for administrator rights (port 53 and adapter DNS need them).
    # MSVC merges a .manifest source itself, and a second copy from an .rc file would
    # fail with a duplicate-resource error. MinGW needs the .rc file.
    if(MSVC)
        target_sources(9ns PRIVATE src/resources/app.manifest)
    else()
        target_sources(9ns PRIVATE src/resources/app.rc)
    endif()

    target_compile_definitions(9ns PRIVATE UNICODE _UNICODE NOMINMAX)

    target_link_libraries(9ns PRIVATE
        ns9_proxy_protocol
        ns9_dns_wire
        ns9_config
        Qt6::Widgets
        Qt6::Svg
        ${NS9_SODIUM_TARGET}
        OpenSSL::SSL
        OpenSSL::Crypto
        nlohmann_json::nlohmann_json
        ws2_32
        winhttp
        advapi32
        iphlpapi
        fwpuclnt
        shell32
        crypt32
        secur32
    )
else()
    # Portable resolver engine shared by the desktop preview and 9nsd.
    add_library(ns9_engine STATIC
        ${NS9_ENGINE_SOURCES}
        src/linux/SystemDnsStub.cpp
    )
    target_include_directories(ns9_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ns9_engine PUBLIC
        ns9_proxy_protocol
        ns9_dns_wire
        ns9_config
        Qt6::Network
        ${NS9_SODIUM_TARGET}
        OpenSSL::SSL
        OpenSSL::Crypto
        nlohmann_json::nlohmann_json
        PkgConfig::CURL9
        Threads::Threads
    )

    qt_add_executable(9ns
        ${NS9_UI_SOURCES}
        src/linux/Main.cpp
        src/resources/resources.qrc
    )
    qt_add_translations(9ns TS_FILES ${NS9_TRANSLATION_TS_FILES})
    target_include_directories(9ns PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(9ns PRIVATE ns9_engine Qt6::Widgets Qt6::Svg)

    add_executable(9nsd src/linux/Daemon.cpp)
    target_include_directories(9nsd PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(9nsd PRIVATE ns9_engine PkgConfig::SD9)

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
