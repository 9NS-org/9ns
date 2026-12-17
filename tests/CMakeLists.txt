# Offline regression tests. Linked only when BUILD_TESTING is ON.
# These tests must never touch ProgramData, real adapters, the registry, Windows
# services or external networks. Proxy integration tests bind fake peers to loopback.

find_package(Qt6 ${NS9_QT_REQUIREMENT} REQUIRED COMPONENTS Test)

add_test(NAME test_native_toolchain
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/test_native_toolchain.cmake)

# --- Config: parsing, validation, round-trip and legacy NextDNS rejection ---
add_executable(test_config test_config.cpp)
target_compile_definitions(test_config PRIVATE NS9_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_config PRIVATE Qt6::Test ns9_config nlohmann_json::nlohmann_json)
add_test(NAME test_config COMMAND test_config)

# --- ProxyProtocol: SOCKS5/SOCKS4a/HTTP CONNECT framing, pure and socket-free ---
add_executable(test_proxyprotocol test_proxyprotocol.cpp)
target_link_libraries(test_proxyprotocol PRIVATE Qt6::Test ns9_proxy_protocol)
add_test(NAME test_proxyprotocol COMMAND test_proxyprotocol)
set_tests_properties(test_proxyprotocol PROPERTIES TIMEOUT 30)

function(ns9_core_test name)
    add_executable(${name} ${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE Qt6::Test ns9_dns_wire)
    if(WIN32)
        target_compile_definitions(${name} PRIVATE UNICODE _UNICODE NOMINMAX)
    endif()
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 30)
endfunction()

ns9_core_test(test_resolver
    ${CMAKE_SOURCE_DIR}/src/core/Cache.cpp
    ${CMAKE_SOURCE_DIR}/src/core/DnsSec.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Logger.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Pool.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Resolver.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Rules.cpp
)
ns9_core_test(test_doq)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    ns9_core_test(test_socketdeadline)
endif()
ns9_core_test(test_rules ${CMAKE_SOURCE_DIR}/src/core/Rules.cpp)
ns9_core_test(test_dnsmessages ${CMAKE_SOURCE_DIR}/src/transports/UpstreamPing.cpp)
ns9_core_test(test_cache ${CMAKE_SOURCE_DIR}/src/core/Cache.cpp ${CMAKE_SOURCE_DIR}/src/core/DnsSec.cpp)
# test_dnstrust supplies Upstream::ping, so no transport translation unit is linked.
ns9_core_test(test_dnstrust ${CMAKE_SOURCE_DIR}/src/core/DnsSec.cpp ${CMAKE_SOURCE_DIR}/src/core/Pool.cpp)

if(NS9_CORE_ONLY)
    return()
endif()

if(NOT WIN32)
    # Linux regression set: portable logic plus the native socket and TLS seams.
    ns9_core_test(test_configsession ${CMAKE_SOURCE_DIR}/src/ui/ConfigSession.cpp)
    target_link_libraries(test_configsession PRIVATE ns9_config nlohmann_json::nlohmann_json)

    ns9_core_test(test_dialogs)
    target_link_libraries(test_dialogs PRIVATE ns9_config nlohmann_json::nlohmann_json)

    ns9_core_test(test_linuxtrust)
    target_link_libraries(test_linuxtrust PRIVATE OpenSSL::SSL OpenSSL::Crypto)

    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME test_daemon_shutdown COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/test_daemon_shutdown.py $<TARGET_FILE:9nsd>)
    set_tests_properties(test_daemon_shutdown PROPERTIES TIMEOUT 40)
    add_test(NAME test_linux_dns COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/test_linux_dns.py -v)

    ns9_core_test(test_linuxhttp)
    target_link_libraries(test_linuxhttp PRIVATE Qt6::Network PkgConfig::CURL9)

    return()
endif()

add_executable(test_proxytunnel test_proxytunnel.cpp
    ${CMAKE_SOURCE_DIR}/src/transports/ProxyTunnel.cpp
)
target_include_directories(test_proxytunnel PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_proxytunnel PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_proxytunnel PRIVATE Qt6::Test ns9_proxy_protocol winhttp ws2_32)
add_test(NAME test_proxytunnel COMMAND test_proxytunnel)
set_tests_properties(test_proxytunnel PROPERTIES TIMEOUT 30)
add_executable(test_plainupstreamproxy test_plainupstreamproxy.cpp
    ${CMAKE_SOURCE_DIR}/src/transports/PlainUpstream.cpp
    ${CMAKE_SOURCE_DIR}/src/transports/ProxyTunnel.cpp
)
target_include_directories(test_plainupstreamproxy PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_plainupstreamproxy PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_plainupstreamproxy PRIVATE Qt6::Test ns9_proxy_protocol ns9_dns_wire winhttp ws2_32)
add_test(NAME test_plainupstreamproxy COMMAND test_plainupstreamproxy)
set_tests_properties(test_plainupstreamproxy PROPERTIES TIMEOUT 30)

# --- ConfigSession: draft/saved/running semantics, dirty tracking ---
add_executable(test_configsession test_configsession.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ConfigSession.cpp
)
target_include_directories(test_configsession PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_configsession PRIVATE Qt6::Test ns9_config nlohmann_json::nlohmann_json)
add_test(NAME test_configsession COMMAND test_configsession)

# --- ResolverJobs: dispatcher lifetime, cancellation, result routing ---
add_executable(test_jobs test_jobs.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ResolverJobs.cpp
)
target_include_directories(test_jobs PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_jobs PRIVATE Qt6::Test ns9_config nlohmann_json::nlohmann_json)
add_test(NAME test_jobs COMMAND test_jobs)

# --- QueryLogModel: timestamps, eviction, filters, snapshots ---
add_executable(test_querylog test_querylog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/QueryLogModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/QueryLogFilterProxyModel.cpp
)
target_include_directories(test_querylog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_querylog PRIVATE Qt6::Test Qt6::Widgets ns9_config nlohmann_json::nlohmann_json)
add_test(NAME test_querylog COMMAND test_querylog)
add_dependencies(test_querylog 9ns_lrelease)
qt_add_resources(test_querylog test_querylog_translation
    PREFIX "/i18n"
    BASE "${CMAKE_BINARY_DIR}"
    FILES "${CMAKE_BINARY_DIR}/9ns_de.qm"
)

# --- Dialog ordering and candidate validation (pool/rule/server round-trip) ---
add_executable(test_dialogs test_dialogs.cpp)
target_link_libraries(test_dialogs PRIVATE Qt6::Test ns9_config nlohmann_json::nlohmann_json)
add_test(NAME test_dialogs COMMAND test_dialogs)

# Native page interactions only: no Engine, MainWindow or system-operation sources.
add_executable(test_querypage test_querypage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/QueryLogModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/QueryLogFilterProxyModel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/Theme.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/pages/QueryLogPage.cpp
)
target_include_directories(test_querypage PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_querypage PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_querypage PRIVATE Qt6::Test Qt6::Widgets)
add_test(NAME test_querypage COMMAND test_querypage)
set_tests_properties(test_querypage PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_selectabletable test_selectabletable.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/SelectableTable.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/Theme.cpp
)
target_include_directories(test_selectabletable PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_selectabletable PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_selectabletable PRIVATE Qt6::Test Qt6::Widgets)
add_test(NAME test_selectabletable COMMAND test_selectabletable)
set_tests_properties(test_selectabletable PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_querydetails test_querydetails.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/QueryDetailsDialog.cpp
)
target_include_directories(test_querydetails PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_querydetails PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_querydetails PRIVATE Qt6::Test Qt6::Widgets ns9_dns_wire ws2_32)
add_test(NAME test_querydetails COMMAND test_querydetails)
set_tests_properties(test_querydetails PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

add_executable(test_settingspages test_settingspages.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ForwardProxyStatusWidget.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/Localization.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PoolDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/SelectableTable.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/StatusMetricsWidget.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/Theme.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/pages/OverviewPage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/pages/RulesPage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/pages/ServersPoolsPage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/pages/SettingsPage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/pages/SystemLogPage.cpp
)
target_include_directories(test_settingspages PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_settingspages PRIVATE UNICODE _UNICODE NOMINMAX NS9_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(test_settingspages PRIVATE Qt6::Test Qt6::Widgets)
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

# Rule editor uses fixture interface data: no SystemDns implementation or adapter access.
add_executable(test_ruledialog test_ruledialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/RuleDialog.cpp
)
target_include_directories(test_ruledialog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_ruledialog PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_ruledialog PRIVATE Qt6::Test Qt6::Widgets)
add_test(NAME test_ruledialog COMMAND test_ruledialog)
set_tests_properties(test_ruledialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_technicalinputs test_technicalinputs.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ResolverJobs.h
    ${CMAKE_SOURCE_DIR}/src/ui/ResolverJobs.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ServerDialog.h
    ${CMAKE_SOURCE_DIR}/src/ui/ServerDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/WizardDialog.h
    ${CMAKE_SOURCE_DIR}/src/ui/WizardDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/RuleDialog.h
    ${CMAKE_SOURCE_DIR}/src/ui/RuleDialog.cpp
)
target_include_directories(test_technicalinputs PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_technicalinputs PRIVATE UNICODE _UNICODE NOMINMAX)
target_sources(test_technicalinputs PRIVATE
    ${CMAKE_SOURCE_DIR}/src/transports/UpstreamPing.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ConfigSession.cpp
)
target_link_libraries(test_technicalinputs PRIVATE Qt6::Test Qt6::Widgets ns9_dns_wire ns9_config nlohmann_json::nlohmann_json ws2_32)
add_test(NAME test_technicalinputs COMMAND test_technicalinputs)
set_tests_properties(test_technicalinputs PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_executable(test_serverdialog test_serverdialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ResolverJobs.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ServerDialog.cpp
)
target_include_directories(test_serverdialog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_serverdialog PRIVATE UNICODE _UNICODE NOMINMAX)
target_sources(test_serverdialog PRIVATE
    ${CMAKE_SOURCE_DIR}/src/transports/UpstreamPing.cpp
)
target_link_libraries(test_serverdialog PRIVATE Qt6::Test Qt6::Widgets ns9_dns_wire ns9_config nlohmann_json::nlohmann_json ws2_32)
add_test(NAME test_serverdialog COMMAND test_serverdialog)
set_tests_properties(test_serverdialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

# Resolver list/download/cache/import seams use fake I/O and explicit temp paths.
add_executable(test_publicresolvers test_publicresolvers.cpp
    ${CMAKE_SOURCE_DIR}/src/web/PublicResolversLoader.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PublicResolverImport.cpp
)
target_include_directories(test_publicresolvers PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_publicresolvers PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_publicresolvers PRIVATE Qt6::Test ns9_config nlohmann_json::nlohmann_json winhttp)
add_test(NAME test_publicresolvers COMMAND test_publicresolvers)
set_tests_properties(test_publicresolvers PROPERTIES TIMEOUT 30)

# Actual browser widgets, without production transports or the default loader path.
add_executable(test_publicresolversdialog test_publicresolversdialog.cpp
    ${CMAKE_SOURCE_DIR}/src/web/PublicResolversLoader.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/Donate.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PublicResolverImport.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PublicResolversDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ResolverJobs.cpp
)
target_include_directories(test_publicresolversdialog PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_publicresolversdialog PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_publicresolversdialog PRIVATE Qt6::Test Qt6::Widgets ns9_config nlohmann_json::nlohmann_json winhttp)
add_test(NAME test_publicresolversdialog COMMAND test_publicresolversdialog)
set_tests_properties(test_publicresolversdialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

# ODoH configuration snapshots: refresh publication vs per-exchange capture (SEC-11).
add_executable(test_odoh test_odoh.cpp
    ${CMAKE_SOURCE_DIR}/src/transports/OdohUpstream.cpp
    ${CMAKE_SOURCE_DIR}/src/transports/ProxyTunnel.cpp
)
target_include_directories(test_odoh PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_odoh PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_odoh PRIVATE Qt6::Test ns9_proxy_protocol ns9_dns_wire OpenSSL::SSL OpenSSL::Crypto winhttp ws2_32)
add_test(NAME test_odoh COMMAND test_odoh)
set_tests_properties(test_odoh PROPERTIES TIMEOUT 30)

# Rich-text escaping at the public-resolver browser tooltip/notice boundary (SEC-12).
add_executable(test_richtext test_richtext.cpp
    ${CMAKE_SOURCE_DIR}/src/web/PublicResolversLoader.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/Donate.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PublicResolverImport.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PublicResolversDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/ResolverJobs.cpp
)
target_include_directories(test_richtext PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_richtext PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_richtext PRIVATE Qt6::Test Qt6::Widgets ns9_config nlohmann_json::nlohmann_json winhttp)
add_test(NAME test_richtext COMMAND test_richtext)
set_tests_properties(test_richtext PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

# Trusted path / manifest / staging policy: pure helpers, no side effects.
add_executable(test_protectedpaths test_protectedpaths.cpp)
target_include_directories(test_protectedpaths PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_protectedpaths PRIVATE Qt6::Test)
add_test(NAME test_protectedpaths COMMAND test_protectedpaths)

# Installer destination policy, manifest planning and uninstall-script generation.
add_executable(test_installerpolicy test_installerpolicy.cpp)
target_include_directories(test_installerpolicy PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_installerpolicy PRIVATE Qt6::Test)
add_test(NAME test_installerpolicy COMMAND test_installerpolicy)

add_executable(test_setupoptions test_setupoptions.cpp)
target_include_directories(test_setupoptions PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_setupoptions PRIVATE Qt6::Test)
add_test(NAME test_setupoptions COMMAND test_setupoptions)

# Allow-ACE screening uses constants only: no filesystem or ACL API calls.
add_executable(test_setupsecurity test_setupsecurity.cpp)
target_include_directories(test_setupsecurity PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_setupsecurity PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_setupsecurity PRIVATE Qt6::Test)
add_test(NAME test_setupsecurity COMMAND test_setupsecurity)

# Native error domain/category mapping and preservation of diagnostic codes.
add_executable(test_runtimeerror test_runtimeerror.cpp
    ${CMAKE_SOURCE_DIR}/src/core/RuntimeError.cpp
)
target_include_directories(test_runtimeerror PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_runtimeerror PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_runtimeerror PRIVATE Qt6::Test)
add_test(NAME test_runtimeerror COMMAND test_runtimeerror)

# Installer file placement and recovery use temporary roots only.
add_executable(test_setupfiles test_setupfiles.cpp
    ${CMAKE_SOURCE_DIR}/src/installer/setup.cpp
)
target_include_directories(test_setupfiles PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_setupfiles PRIVATE NS9_INSTALLER_TEST UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_setupfiles PRIVATE Qt6::Test comctl32 shlwapi ole32 uuid shell32 advapi32 setupapi gdi32)
add_test(NAME test_setupfiles COMMAND test_setupfiles)
set_tests_properties(test_setupfiles PROPERTIES TIMEOUT 30)
add_executable(test_windowsserviceinstall
    test_windowsserviceinstall.cpp
    ${CMAKE_SOURCE_DIR}/src/core/WindowsServiceInstall.cpp
)
target_include_directories(test_windowsserviceinstall PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(test_windowsserviceinstall PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(test_windowsserviceinstall PRIVATE Qt6::Test advapi32)
add_test(NAME test_windowsserviceinstall COMMAND test_windowsserviceinstall)
set_tests_properties(test_windowsserviceinstall PROPERTIES TIMEOUT 30)
add_executable(benchmark_resolver_packetloss
    benchmark_resolver_packetloss.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Cache.cpp
    ${CMAKE_SOURCE_DIR}/src/core/DnsSec.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Logger.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Pool.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Resolver.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Rules.cpp
)
target_include_directories(benchmark_resolver_packetloss PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(benchmark_resolver_packetloss PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(benchmark_resolver_packetloss PRIVATE ns9_dns_wire ws2_32)
