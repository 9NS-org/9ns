# Shared registration helper for the DNS server test executables. Component
# suites are defined next to their sources under unit/; optional non-unit
# suites live in dedicated directories below.
#
# nine_add_test(<target> <source>
#               [LINK <library>...]     libraries to link (in addition to
#                                       nine_test_warnings)
#               [SOURCE_DIR]            define NINE_SOURCE_DIR=${PROJECT_SOURCE_DIR}
#               [STRICT_WARNINGS]       build this suite with
#                                       nine_test_strict_warnings
#                                       (-Wconversion -Wshadow) instead of
#                                       nine_test_warnings
#               [ARGS <arg>...]         arguments passed to the test command
#               [LABELS <label>...])    CTest labels; defaults to `unit`

if(NINE_BUILD_SERVER)
  function(nine_add_test target source)
    cmake_parse_arguments(NINE_TEST "SOURCE_DIR;STRICT_WARNINGS" "" "LINK;ARGS;LABELS" ${ARGN})
    add_executable(${target} "${source}")
    if(NINE_TEST_STRICT_WARNINGS)
      target_link_libraries(${target} PRIVATE ${NINE_TEST_LINK} nine_test_strict_warnings)
    else()
      target_link_libraries(${target} PRIVATE ${NINE_TEST_LINK} nine_test_warnings)
    endif()
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    if(NINE_TEST_SOURCE_DIR)
      target_compile_definitions(${target} PRIVATE NINE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    endif()
    add_test(NAME ${target} COMMAND ${target} ${NINE_TEST_ARGS})
    if(NINE_TEST_LABELS)
      set_tests_properties(${target} PROPERTIES LABELS "${NINE_TEST_LABELS}")
    else()
      set_tests_properties(${target} PROPERTIES LABELS unit)
    endif()
  endfunction()

  add_subdirectory(unit)
  add_subdirectory(cmake)

  # Fuzz targets: deterministic standalone driver (GCC smoke test), or
  # libFuzzer binaries when NINE_FUZZ_LIBFUZZER=ON (see docs/dnsserver/TESTING.md).
  if(NINE_BUILD_FUZZ_SMOKE OR NINE_FUZZ_LIBFUZZER)
    add_subdirectory(fuzz)
  endif()

  # Opt-in microbenchmarks; benchmarks are not correctness tests and are not
  # registered with CTest.
  if(NINE_BUILD_BENCHMARKS)
    add_subdirectory(bench)
  endif()

  # Local integration smoke test: the real 9ns binary against an in-process
  # fake upstream, loopback only.
  if(NINE_BUILD_INTEGRATION_TESTS)
    add_subdirectory(integration)
  endif()
endif()

if(NOT NS9_BUILD_DESKTOP)
  return()
endif()

# Offline regression tests. Linked only when BUILD_TESTING is ON.
# The tests directory stays an include root so fixture headers resolve unchanged.
# These tests must never touch ProgramData, real adapters, the registry, Windows
# services or external networks. Proxy integration tests bind fake peers to loopback.

find_package(Qt6 ${NS9_QT_REQUIREMENT} REQUIRED COMPONENTS Test)
include_directories(${CMAKE_CURRENT_SOURCE_DIR})

add_test(NAME test_native_toolchain
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_native_toolchain.cmake)

add_test(NAME test_layering
    COMMAND ${CMAKE_COMMAND} -DSRC_ROOT=${CMAKE_SOURCE_DIR}/src
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_layering.cmake)

# --- Config: parsing, validation, round-trip and legacy NextDNS rejection ---
add_executable(test_config ${CMAKE_CURRENT_SOURCE_DIR}/core/test_config.cpp)
target_compile_definitions(test_config PRIVATE NS9_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_config PRIVATE Qt6::Test ns9_config nlohmann_json::nlohmann_json)
add_test(NAME test_config COMMAND test_config)

# --- ProxyProtocol: SOCKS5/SOCKS4a/HTTP CONNECT framing, pure and socket-free ---
add_executable(test_proxyprotocol ${CMAKE_CURRENT_SOURCE_DIR}/core/test_proxyprotocol.cpp)
target_link_libraries(test_proxyprotocol PRIVATE Qt6::Test ns9_proxy_protocol)
add_test(NAME test_proxyprotocol COMMAND test_proxyprotocol)
set_tests_properties(test_proxyprotocol PROPERTIES TIMEOUT 30)

function(ns9_core_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Qt6::Test ns9_dns_wire)
    if(WIN32)
        target_compile_definitions(${name} PRIVATE UNICODE _UNICODE NOMINMAX)
    endif()
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 30)
endfunction()

ns9_core_test(test_resolver ${CMAKE_CURRENT_SOURCE_DIR}/core/test_resolver.cpp
)
target_link_libraries(test_resolver PRIVATE ns9_core)
ns9_core_test(test_doq ${CMAKE_CURRENT_SOURCE_DIR}/transports/test_doq.cpp)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    ns9_core_test(test_socketdeadline ${CMAKE_CURRENT_SOURCE_DIR}/platform/test_socketdeadline.cpp)
endif()
ns9_core_test(test_rules ${CMAKE_CURRENT_SOURCE_DIR}/core/test_rules.cpp)
ns9_core_test(test_dnsmessages ${CMAKE_CURRENT_SOURCE_DIR}/core/test_dnsmessages.cpp)
ns9_core_test(test_cache ${CMAKE_CURRENT_SOURCE_DIR}/core/test_cache.cpp)
# test_dnstrust supplies Upstream::ping, so no transport translation unit is linked.
ns9_core_test(test_dnstrust ${CMAKE_CURRENT_SOURCE_DIR}/core/test_dnstrust.cpp)
# P15 parity suite (first slice): configuration, numbers and wire parity,
# data-driven from docs/architecture/feature-inventory.md.
ns9_core_test(test_featureparity ${CMAKE_CURRENT_SOURCE_DIR}/core/test_featureparity.cpp)
target_compile_definitions(test_featureparity PRIVATE NS9_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_featureparity PRIVATE ns9_core ns9_config nlohmann_json::nlohmann_json)
target_link_libraries(test_dnsmessages PRIVATE ns9_transports)
target_link_libraries(test_dnstrust PRIVATE ns9_core)
target_link_libraries(test_cache PRIVATE ns9_core)
target_link_libraries(test_rules PRIVATE ns9_core)

if(NS9_CORE_ONLY)
    return()
endif()

if(TARGET ns9_personal)
    find_package(Qt6 ${NS9_QT_REQUIREMENT} REQUIRED COMPONENTS Network)
    add_executable(test_personal ui/test_personal.cpp fixtures/UpstreamCreateStub.cpp
        ${CMAKE_SOURCE_DIR}/src/resources/resources.qrc)
    target_include_directories(test_personal PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(test_personal PRIVATE ns9_ui_pages ns9_config ns9_dns_wire Qt6::Test Qt6::Network)
    if(WIN32)
        target_link_libraries(test_personal PRIVATE winhttp ws2_32)
    endif()
    add_test(NAME test_personal COMMAND test_personal)
    set_tests_properties(test_personal PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
endif()

if(NOT WIN32)
    # Linux regression set: portable logic plus the native socket and TLS seams.
    ns9_core_test(test_configsession ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_configsession.cpp ${CMAKE_SOURCE_DIR}/src/ui/models/ConfigSession.cpp)
    target_link_libraries(test_configsession PRIVATE ns9_config nlohmann_json::nlohmann_json)

    ns9_core_test(test_dialogs ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_dialogs.cpp)
    target_link_libraries(test_dialogs PRIVATE ns9_config nlohmann_json::nlohmann_json)

    ns9_core_test(test_linuxtrust ${CMAKE_CURRENT_SOURCE_DIR}/platform/test_linuxtrust.cpp)
    target_link_libraries(test_linuxtrust PRIVATE OpenSSL::SSL OpenSSL::Crypto)

    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME test_daemon_shutdown COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/platform/test_daemon_shutdown.py $<TARGET_FILE:9nsd>)
    set_tests_properties(test_daemon_shutdown PROPERTIES TIMEOUT 40)
    add_test(NAME test_linux_dns COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/platform/test_linux_dns.py -v)

    ns9_core_test(test_linuxhttp ${CMAKE_CURRENT_SOURCE_DIR}/platform/test_linuxhttp.cpp)
    target_link_libraries(test_linuxhttp PRIVATE Qt6::Network PkgConfig::CURL9)

    return()
endif()

add_executable(test_proxytunnel ${CMAKE_CURRENT_SOURCE_DIR}/transports/test_proxytunnel.cpp)
target_include_directories(test_proxytunnel PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_proxytunnel PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_proxytunnel PRIVATE Qt6::Test ns9_core ns9_proxy_protocol winhttp ws2_32)
add_test(NAME test_proxytunnel COMMAND test_proxytunnel)
set_tests_properties(test_proxytunnel PROPERTIES TIMEOUT 30)
add_executable(test_plainupstreamproxy
    ${CMAKE_CURRENT_SOURCE_DIR}/transports/test_plainupstreamproxy.cpp
)
target_include_directories(test_plainupstreamproxy PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_plainupstreamproxy PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_plainupstreamproxy PRIVATE Qt6::Test ns9_transport_plain ns9_core ns9_dns_wire ns9_proxy_protocol winhttp ws2_32)
add_test(NAME test_plainupstreamproxy COMMAND test_plainupstreamproxy)
set_tests_properties(test_plainupstreamproxy PROPERTIES TIMEOUT 30)

# --- ConfigSession: draft/saved/running semantics, dirty tracking ---
add_executable(test_configsession ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_configsession.cpp)
target_include_directories(test_configsession PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_configsession PRIVATE Qt6::Test nlohmann_json::nlohmann_json ns9_config ns9_ui_models)
add_test(NAME test_configsession COMMAND test_configsession)

# --- ResolverJobs: dispatcher lifetime, cancellation, result routing ---
add_executable(test_jobs ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_jobs.cpp)
target_include_directories(test_jobs PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_jobs PRIVATE Qt6::Test nlohmann_json::nlohmann_json ns9_config ns9_ui_models)
add_test(NAME test_jobs COMMAND test_jobs)

# --- QueryLogModel: timestamps, eviction, filters, snapshots ---
add_executable(test_querylog ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_querylog.cpp)
target_include_directories(test_querylog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_querylog PRIVATE Qt6::Test Qt6::Widgets nlohmann_json::nlohmann_json ns9_config ns9_ui_models)
add_test(NAME test_querylog COMMAND test_querylog)
add_dependencies(test_querylog 9ns_lrelease)
qt_add_resources(test_querylog test_querylog_translation
    PREFIX "/i18n"
    BASE "${CMAKE_BINARY_DIR}"
    FILES "${CMAKE_BINARY_DIR}/9ns_de.qm"
)

# --- Dialog ordering and candidate validation (pool/rule/server round-trip) ---
add_executable(test_dialogs ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_dialogs.cpp)
target_link_libraries(test_dialogs PRIVATE Qt6::Test nlohmann_json::nlohmann_json ns9_config ns9_ui_models)
add_test(NAME test_dialogs COMMAND test_dialogs)

# Native page interactions only: no Engine, MainWindow or system-operation sources.
add_executable(test_querypage
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_querypage.cpp
    ${CMAKE_SOURCE_DIR}/src/resources/resources.qrc
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/UpstreamCreateStub.cpp
)
target_include_directories(test_querypage PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_querypage PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_querypage PRIVATE Qt6::Test Qt6::Widgets ns9_dns_wire ns9_ui_dialogs ns9_ui_models ns9_ui_widgets ns9_ui_pages)
add_test(NAME test_querypage COMMAND test_querypage)
set_tests_properties(test_querypage PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_selectabletable ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_selectabletable.cpp)
target_include_directories(test_selectabletable PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_selectabletable PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_selectabletable PRIVATE Qt6::Test Qt6::Widgets ns9_ui_widgets)
add_test(NAME test_selectabletable COMMAND test_selectabletable)
set_tests_properties(test_selectabletable PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_btcaddress ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_btcaddress.cpp)
target_include_directories(test_btcaddress PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_btcaddress PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_btcaddress PRIVATE Qt6::Test Qt6::Widgets ns9_ui_widgets)
add_test(NAME test_btcaddress COMMAND test_btcaddress)
set_tests_properties(test_btcaddress PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_querydetails
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_querydetails.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/UpstreamCreateStub.cpp
)
target_include_directories(test_querydetails PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_querydetails PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_querydetails PRIVATE Qt6::Test Qt6::Widgets ns9_dns_wire ns9_ui_dialogs ws2_32)
add_test(NAME test_querydetails COMMAND test_querydetails)
set_tests_properties(test_querydetails PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

add_executable(test_settingspages
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_settingspages.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/UpstreamCreateStub.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/ServiceControlStub.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/shell/ConfigLoadSave.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/shell/WindowChrome.cpp
    ${CMAKE_SOURCE_DIR}/src/resources/resources.qrc
)
target_include_directories(test_settingspages PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_settingspages PRIVATE UNICODE _UNICODE NOMINMAX NS9_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_settingspages PRIVATE Qt6::Test Qt6::Widgets
    ns9_config ns9_dns_wire ns9_ui_pages nlohmann_json::nlohmann_json winhttp ws2_32)
add_dependencies(test_settingspages 9ns_lrelease)
qt_add_lrelease(test_settingspages
    TS_FILES ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/qt_numerus_fr.ts
    QM_FILES_OUTPUT_VARIABLE TEST_NUMERUS_QM_FILES
)
qt_add_resources(test_settingspages test_settingspage_translations
    PREFIX "/i18n"
    BASE "${CMAKE_BINARY_DIR}"
    FILES ${NS9_TRANSLATION_QM_FILES}
)
qt_add_resources(test_settingspages test_settingspage_numerus_translation
    PREFIX "/i18n"
    BASE "${CMAKE_CURRENT_BINARY_DIR}"
    FILES ${TEST_NUMERUS_QM_FILES}
)
add_test(NAME test_settingspages COMMAND test_settingspages)
set_tests_properties(test_settingspages PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_dnschecker
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_dnschecker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/UpstreamCreateStub.cpp
    ${CMAKE_SOURCE_DIR}/src/resources/resources.qrc
)
target_include_directories(test_dnschecker PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_dnschecker PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_dnschecker PRIVATE Qt6::Test Qt6::Widgets
    ns9_config ns9_dns_wire ns9_ui_models ns9_ui_pages nlohmann_json::nlohmann_json winhttp ws2_32)
add_test(NAME test_dnschecker COMMAND test_dnschecker)
set_tests_properties(test_dnschecker PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)

# Rule editor uses fixture interface data: no SystemDns implementation or adapter access.
add_executable(test_ruledialog
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_ruledialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/UpstreamCreateStub.cpp
)
target_include_directories(test_ruledialog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_ruledialog PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_ruledialog PRIVATE Qt6::Test Qt6::Widgets ns9_ui_dialogs)
add_test(NAME test_ruledialog COMMAND test_ruledialog)
set_tests_properties(test_ruledialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_technicalinputs ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_technicalinputs.cpp)
target_include_directories(test_technicalinputs PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_technicalinputs PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_technicalinputs PRIVATE Qt6::Test Qt6::Widgets nlohmann_json::nlohmann_json ns9_config ns9_core ns9_dns_wire ns9_upstream_base ns9_ui_dialogs ns9_ui_models ws2_32)
add_test(NAME test_technicalinputs COMMAND test_technicalinputs)
set_tests_properties(test_technicalinputs PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_serverdialog ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_serverdialog.cpp)
target_include_directories(test_serverdialog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_serverdialog PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_serverdialog PRIVATE Qt6::Test Qt6::Widgets nlohmann_json::nlohmann_json ns9_config ns9_core ns9_dns_wire ns9_upstream_base ns9_ui_dialogs ns9_ui_models ws2_32)
add_test(NAME test_serverdialog COMMAND test_serverdialog)
set_tests_properties(test_serverdialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

# Resolver list/download/cache/import seams use fake I/O and explicit temp paths.
add_executable(test_publicresolvers ${CMAKE_CURRENT_SOURCE_DIR}/web/test_publicresolvers.cpp)
target_include_directories(test_publicresolvers PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_publicresolvers PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_publicresolvers PRIVATE Qt6::Test nlohmann_json::nlohmann_json ns9_config ns9_web winhttp)
add_test(NAME test_publicresolvers COMMAND test_publicresolvers)
set_tests_properties(test_publicresolvers PROPERTIES TIMEOUT 30)

# Actual browser widgets, without production transports or the default loader path.
add_executable(test_publicresolversdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_publicresolversdialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/UpstreamCreateStub.cpp
)
target_include_directories(test_publicresolversdialog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_publicresolversdialog PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_publicresolversdialog PRIVATE Qt6::Test Qt6::Widgets nlohmann_json::nlohmann_json ns9_config ns9_core ns9_ui_dialogs ns9_ui_models ns9_ui_widgets ns9_web winhttp)
add_test(NAME test_publicresolversdialog COMMAND test_publicresolversdialog)
set_tests_properties(test_publicresolversdialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

# ODoH configuration snapshots: refresh publication vs per-exchange capture (SEC-11).
add_executable(test_odoh
    ${CMAKE_CURRENT_SOURCE_DIR}/transports/test_odoh.cpp
)
target_include_directories(test_odoh PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_odoh PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_odoh PRIVATE OpenSSL::Crypto OpenSSL::SSL Qt6::Test ns9_transport_odoh ns9_core ns9_dns_wire ns9_proxy_protocol winhttp ws2_32)
add_test(NAME test_odoh COMMAND test_odoh)
set_tests_properties(test_odoh PROPERTIES TIMEOUT 30)

# Rich-text escaping at the public-resolver browser tooltip/notice boundary (SEC-12).
add_executable(test_richtext
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/test_richtext.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/UpstreamCreateStub.cpp
)
target_include_directories(test_richtext PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_richtext PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_richtext PRIVATE Qt6::Test Qt6::Widgets nlohmann_json::nlohmann_json ns9_config ns9_core ns9_ui_dialogs ns9_ui_models ns9_ui_widgets ns9_web winhttp)
add_test(NAME test_richtext COMMAND test_richtext)
set_tests_properties(test_richtext PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

# Trusted path / manifest / staging policy: pure helpers, no side effects.
add_executable(test_protectedpaths ${CMAKE_CURRENT_SOURCE_DIR}/core/test_protectedpaths.cpp)
target_include_directories(test_protectedpaths PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_protectedpaths PRIVATE Qt6::Test ns9_config)
add_test(NAME test_protectedpaths COMMAND test_protectedpaths)

# Installer destination policy, manifest planning and uninstall-script generation.
add_executable(test_installerpolicy ${CMAKE_CURRENT_SOURCE_DIR}/installer/test_installerpolicy.cpp)
target_include_directories(test_installerpolicy PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_installerpolicy PRIVATE Qt6::Test ns9_config)
add_test(NAME test_installerpolicy COMMAND test_installerpolicy)

add_executable(test_setupoptions ${CMAKE_CURRENT_SOURCE_DIR}/installer/test_setupoptions.cpp)
target_include_directories(test_setupoptions PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_setupoptions PRIVATE Qt6::Test ns9_config)
add_test(NAME test_setupoptions COMMAND test_setupoptions)

# Allow-ACE screening uses constants only: no filesystem or ACL API calls.
add_executable(test_setupsecurity ${CMAKE_CURRENT_SOURCE_DIR}/installer/test_setupsecurity.cpp)
target_include_directories(test_setupsecurity PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_setupsecurity PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_setupsecurity PRIVATE Qt6::Test ns9_config)
add_test(NAME test_setupsecurity COMMAND test_setupsecurity)

# Native error domain/category mapping and preservation of diagnostic codes.
add_executable(test_runtimeerror ${CMAKE_CURRENT_SOURCE_DIR}/core/test_runtimeerror.cpp)
target_include_directories(test_runtimeerror PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_runtimeerror PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_runtimeerror PRIVATE Qt6::Test ns9_config)
add_test(NAME test_runtimeerror COMMAND test_runtimeerror)

# Installer file placement and recovery use temporary roots only.
add_executable(test_setupfiles
    ${CMAKE_CURRENT_SOURCE_DIR}/installer/test_setupfiles.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup_entry.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup_operations.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup_payload.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup_services.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup_ui.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup_util.cpp
)
target_include_directories(test_setupfiles PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_setupfiles PRIVATE NS9_INSTALLER_TEST UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_setupfiles PRIVATE Qt6::Test advapi32 comctl32 gdi32 ns9_config ns9_core ole32 setupapi shell32 shlwapi uuid)
add_test(NAME test_setupfiles COMMAND test_setupfiles)
set_tests_properties(test_setupfiles PROPERTIES TIMEOUT 30)
add_executable(test_windowsserviceinstall
    ${CMAKE_CURRENT_SOURCE_DIR}/platform/test_windowsserviceinstall.cpp
    ${CMAKE_SOURCE_DIR}/src/core/platform/WindowsServiceInstall.cpp
)
target_include_directories(test_windowsserviceinstall PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_windowsserviceinstall PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_windowsserviceinstall PRIVATE Qt6::Test advapi32)
add_test(NAME test_windowsserviceinstall COMMAND test_windowsserviceinstall)
set_tests_properties(test_windowsserviceinstall PROPERTIES TIMEOUT 30)
add_executable(benchmark_resolver_packetloss
    ${CMAKE_CURRENT_SOURCE_DIR}/core/benchmark_resolver_packetloss.cpp
)
target_include_directories(benchmark_resolver_packetloss PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(benchmark_resolver_packetloss PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(benchmark_resolver_packetloss PRIVATE ns9_core ns9_dns_wire ws2_32)
