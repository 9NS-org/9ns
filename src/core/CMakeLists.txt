#   wire/     DNS message encode/decode and DNSSEC validation
#   resolver/ engine, resolver, cache, pool, rule evaluation, policy guard
#   net/      listener, proxy protocol, forward proxy, socket seams
#   platform/ Windows service, system DNS, network change monitoring
#   config/   config load/validate, protected-directory policy, runtime errors
#   shared/   process-wide logger and small helpers

add_library(ns9_proxy_protocol STATIC net/ProxyProtocol.cpp)
target_include_directories(ns9_proxy_protocol PUBLIC ${CMAKE_SOURCE_DIR}/src)

add_library(ns9_dns_wire STATIC wire/DnsMessage.cpp wire/DnsSec.cpp)
target_include_directories(ns9_dns_wire PUBLIC ${CMAKE_SOURCE_DIR}/src)
if(WIN32)
    target_compile_definitions(ns9_dns_wire PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(ns9_dns_wire PRIVATE ws2_32)
endif()
add_library(ns9_config STATIC config/Config.cpp config/Stamp.cpp
    config/RuntimeError.cpp config/ProtectedDirectoryPolicy.cpp)
target_include_directories(ns9_config PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_config PRIVATE nlohmann_json::nlohmann_json)

set(NS9_CORE_ENGINE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/resolver/Cache.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/resolver/DnsPolicyGuard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/wire/DnsSec.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/resolver/Engine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/net/ForwardProxy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shared/Logger.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/platform/NetworkDns.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/net/ProxyTunnel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/resolver/Pool.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/net/Proxy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/resolver/Resolver.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/resolver/Rules.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/net/Upstream.cpp
)
set(NS9_CORE_WIN32_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/config/ProtectedDirectory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/config/ProtectedDirectoryPolicy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/config/RuntimeError.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shared/Text.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/platform/SystemDns.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/platform/WindowsService.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/platform/WindowsServiceInstall.cpp
)
set(NS9_CORE_ENGINE_SOURCES "${NS9_CORE_ENGINE_SOURCES}" PARENT_SCOPE)
set(NS9_CORE_WIN32_SOURCES "${NS9_CORE_WIN32_SOURCES}" PARENT_SCOPE)


add_library(ns9_core STATIC
    resolver/Cache.cpp
    shared/Logger.cpp
    shared/Text.cpp
    resolver/Pool.cpp
    net/ProxyTunnel.cpp
    resolver/Resolver.cpp
    resolver/Rules.cpp
)
target_include_directories(ns9_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_core PUBLIC ns9_dns_wire ns9_config Qt6::Core)


add_library(ns9_upstream_base STATIC net/Upstream.cpp)
target_include_directories(ns9_upstream_base PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_upstream_base PUBLIC ns9_dns_wire Qt6::Core)
if(WIN32)
    target_compile_definitions(ns9_upstream_base PRIVATE UNICODE _UNICODE NOMINMAX)
endif()
