set(NS9_UI_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/ConfigLoadSave.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/models/ConfigSession.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/models/DnsChecker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/models/DnsCheckerCsv.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/models/UpstreamTestFeedback.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/Donate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/QrCode.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/ForwardProxyStatusWidget.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/HelpButton.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/MainWindow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/MainWindowAssembly.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/MainWindowActions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/PoolDialog.cpp
    ${CMAKE_SOURCE_DIR}/src/web/PublicResolverCatalog.cpp
    ${CMAKE_SOURCE_DIR}/src/web/PublicResolverImport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/PublicResolversDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/PublicResolversDialogUi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/PublicResolversDialogModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/PublicResolversProduction.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/QueryDetailsDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/models/QueryLogModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/models/QueryLogFilterProxyModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/theme/Localization.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/models/ResolverJobs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/RuleDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/LatencyTable.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/PacketView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/SelectableTable.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/ServerDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/ServiceControl.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/StatusMetricsWidget.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/QueryIdleArtwork.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/QueryMetricsStrip.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/StatusPresenter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/theme/Theme.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/TrayLifecycle.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/WindowChrome.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/dialogs/WizardDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pages/DnsCheckerPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pages/QueryLogPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pages/RulesPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pages/ServersPoolsPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pages/SettingsPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pages/SystemLogPage.cpp
)

set(NS9_TRANSLATION_TS_FILES
    ${CMAKE_SOURCE_DIR}/translations/9ns_de.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_ar.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_fa.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_zh_CN.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_ko.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_ja.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_es.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_ru.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_hi.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_ms.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_hy.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_tr.ts
    ${CMAKE_SOURCE_DIR}/translations/9ns_fr.ts
)
set(NS9_TRANSLATION_TS_FILES "${NS9_TRANSLATION_TS_FILES}" PARENT_SCOPE)

if(WIN32)
    qt_add_executable(9ns WIN32
        ${NS9_CORE_ENGINE_SOURCES}
        ${NS9_TRANSPORT_SOURCES}
        ${NS9_WEB_SOURCES}
        ${NS9_CORE_WIN32_SOURCES}
        ${CMAKE_SOURCE_DIR}/src/main.cpp
        ${NS9_UI_SOURCES}
        ${CMAKE_SOURCE_DIR}/src/resources/resources.qrc
    )

    if(MSVC)
        target_sources(9ns PRIVATE ${CMAKE_SOURCE_DIR}/src/resources/app.manifest)
    else()
        target_sources(9ns PRIVATE ${CMAKE_SOURCE_DIR}/src/resources/app.rc)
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
    qt_add_executable(9ns
        ${NS9_APP_ENTRY_SOURCES}
        ${NS9_UI_SOURCES}
        ${CMAKE_SOURCE_DIR}/src/resources/resources.qrc
    )
    target_link_libraries(9ns PRIVATE ns9_engine Qt6::Widgets Qt6::Svg)
endif()

target_include_directories(9ns PRIVATE ${CMAKE_SOURCE_DIR}/src)

add_library(ns9_ui_models STATIC
    models/ConfigSession.cpp
    models/DnsChecker.cpp
    models/DnsCheckerCsv.cpp
    models/UpstreamTestFeedback.cpp
    models/QueryLogModel.cpp
    models/QueryLogFilterProxyModel.cpp
    models/ResolverJobs.cpp
)
target_include_directories(ns9_ui_models PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_ui_models PUBLIC ns9_core Qt6::Widgets)

add_library(ns9_ui_widgets STATIC
    theme/Theme.cpp
    widgets/SelectableTable.cpp
    widgets/StatusMetricsWidget.cpp
    widgets/QueryIdleArtwork.cpp
    widgets/QueryMetricsStrip.cpp
    widgets/ForwardProxyStatusWidget.cpp
    widgets/LatencyTable.cpp
    widgets/PacketView.cpp
    widgets/Donate.cpp
    widgets/QrCode.cpp
    widgets/HelpButton.cpp
    theme/Localization.cpp
)
target_include_directories(ns9_ui_widgets PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_ui_widgets PUBLIC ns9_core Qt6::Widgets Qt6::Svg)

add_library(ns9_ui_dialogs STATIC
    dialogs/PoolDialog.cpp
    dialogs/PublicResolversDialog.cpp
    dialogs/PublicResolversDialogUi.cpp
    dialogs/PublicResolversDialogModel.cpp
    dialogs/PublicResolversProduction.cpp
    dialogs/QueryDetailsDialog.cpp
    dialogs/RuleDialog.cpp
    dialogs/ServerDialog.cpp
    dialogs/WizardDialog.cpp
)
target_include_directories(ns9_ui_dialogs PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_ui_dialogs PUBLIC ns9_ui_models ns9_ui_widgets ns9_web)

add_library(ns9_ui_pages STATIC
    pages/DnsCheckerPage.cpp
    pages/OverviewPage.cpp
    pages/QueryLogPage.cpp
    pages/RulesPage.cpp
    pages/ServersPoolsPage.cpp
    pages/SettingsPage.cpp
    pages/SystemLogPage.cpp
    shell/StatusPresenter.cpp
)
target_include_directories(ns9_ui_pages PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ns9_ui_pages PUBLIC ns9_ui_dialogs ns9_ui_models ns9_ui_widgets)

find_path(LIBSSH_INCLUDE_DIR libssh/libssh.h)
find_library(LIBSSH_LIBRARY NAMES ssh libssh)
if(LIBSSH_INCLUDE_DIR AND LIBSSH_LIBRARY)
    find_package(Qt6 REQUIRED COMPONENTS Network Concurrent)
    add_library(ns9_personal STATIC personal/Remote.cpp personal/Ssh.cpp personal/PersonalPage.cpp)
    target_include_directories(ns9_personal PRIVATE ${CMAKE_SOURCE_DIR}/src ${LIBSSH_INCLUDE_DIR})
    target_link_libraries(ns9_personal PUBLIC Qt6::Widgets PRIVATE Qt6::Network Qt6::Concurrent ${LIBSSH_LIBRARY})
    set_source_files_properties(pages/ServersPoolsPage.cpp PROPERTIES COMPILE_DEFINITIONS NS9_PERSONAL_DNS)
    target_link_libraries(9ns PRIVATE ns9_personal)
    target_link_libraries(ns9_ui_pages PUBLIC ns9_personal)
elseif(WIN32)
    message(FATAL_ERROR
        "The Windows desktop requires libssh for Personal DNS Servers. "
        "Install mingw-w64-ucrt-x86_64-libssh in MSYS2 UCRT64 or set "
        "LIBSSH_INCLUDE_DIR and LIBSSH_LIBRARY for your toolchain.")
else()
    message(STATUS "Personal DNS disabled: libssh development files unavailable")
endif()
