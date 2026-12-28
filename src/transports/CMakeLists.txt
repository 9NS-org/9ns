# Upstream transport family

target_sources(ns9_config PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../core/config/Stamp.cpp)

set(NS9_TRANSPORT_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/DnsCryptUpstream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DnsCryptWire.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DohUpstream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DoqUpstream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DotUpstream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/OdohCrypto.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/OdohHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/OdohUpstream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PlainUpstream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/UpstreamFactory.cpp
)
set(NS9_TRANSPORT_SOURCES "${NS9_TRANSPORT_SOURCES}" PARENT_SCOPE)
add_library(ns9_transports STATIC ${NS9_TRANSPORT_SOURCES})
target_include_directories(ns9_transports PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_transports PUBLIC ns9_upstream_base ns9_core Qt6::Core)
if(NS9_LINUX)
    target_link_libraries(ns9_transports PUBLIC Qt6::Network PkgConfig::CURL9)
endif()
add_library(ns9_transport_plain STATIC ${CMAKE_CURRENT_SOURCE_DIR}/PlainUpstream.cpp)
target_include_directories(ns9_transport_plain PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_transport_plain PUBLIC ns9_core ns9_dns_wire Qt6::Core)

if(NOT NS9_CORE_ONLY)
    add_library(ns9_transport_odoh STATIC
        ${CMAKE_CURRENT_SOURCE_DIR}/OdohUpstream.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/OdohHttp.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/OdohCrypto.cpp
    )
    target_include_directories(ns9_transport_odoh PUBLIC ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(ns9_transport_odoh PUBLIC ns9_core ns9_dns_wire OpenSSL::SSL OpenSSL::Crypto Qt6::Core)
    if(NS9_LINUX)
        target_link_libraries(ns9_transport_odoh PUBLIC Qt6::Network PkgConfig::CURL9)
    endif()
endif()
