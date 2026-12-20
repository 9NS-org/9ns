if(NS9_LINUX)
    add_library(ns9_engine STATIC
        ${NS9_CORE_ENGINE_SOURCES}
        ${NS9_TRANSPORT_SOURCES}
        ${NS9_WEB_SOURCES}
        ${CMAKE_CURRENT_SOURCE_DIR}/SystemDnsStub.cpp
    )
    target_include_directories(ns9_engine PUBLIC ${CMAKE_SOURCE_DIR}/src)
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

    add_executable(9nsd Daemon.cpp)
    target_include_directories(9nsd PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(9nsd PRIVATE ns9_engine PkgConfig::SD9)

    set(NS9_APP_ENTRY_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/Main.cpp PARENT_SCOPE)
endif()
