set(NS9_WEB_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/PublicResolversLoader.cpp)
set(NS9_WEB_SOURCES "${NS9_WEB_SOURCES}" PARENT_SCOPE)
add_library(ns9_web STATIC
    PublicResolversLoader.cpp
    PublicResolverImport.cpp
    PublicResolverCatalog.cpp
)
target_include_directories(ns9_web PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_web PUBLIC ns9_core Qt6::Core)
if(WIN32)
    # PublicResolversLoader calls the WinHTTP API directly.
    target_link_libraries(ns9_web PUBLIC winhttp)
endif()
if(NS9_LINUX)
    target_link_libraries(ns9_web PUBLIC Qt6::Network PkgConfig::CURL9)
endif()
