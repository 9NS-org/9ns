# CPack configuration for native Debian and Fedora/RHEL packages.
# Local unsigned packages only: publishing requires the owner to confirm the
# maintainer identity and the license identifier first.
#
#   cmake -S . -B build -DNS9_FORMAT=DEB -DNS9_CONTACT='Name <email>'
#   cmake --build build
#   cpack --config build/CPackConfig.cmake -G DEB

set(NS9_FORMAT "" CACHE STRING "DEB or RPM; empty disables packaging")
set(NS9_CONTACT "9NS Project <maintainers@9ns.top>" CACHE STRING
    "Package maintainer as 'Name <email>'")
set(NS9_RELEASE "1" CACHE STRING "Positive package revision")

if(NS9_FORMAT STREQUAL "")
    return()
endif()
if(NOT NS9_FORMAT MATCHES "^(DEB|RPM)$" OR NOT NS9_RELEASE MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "NS9_FORMAT must be DEB or RPM and NS9_RELEASE a positive integer")
endif()
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$" OR CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "Native Linux x86_64 builder required for packaging")
endif()

set(CPACK_GENERATOR "${NS9_FORMAT}")
set(CPACK_PACKAGE_NAME "9ns")
set(CPACK_PACKAGE_VENDOR "9NS")
set(CPACK_PACKAGE_CONTACT "${NS9_CONTACT}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/9NS-org/9ns")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Encrypted DNS client and local routing proxy")
set(CPACK_PACKAGE_DESCRIPTION
    "Qt desktop and systemd resolver with DNS filtering, server pools and encrypted upstreams.")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_SET_DESTDIR OFF)
set(CPACK_STRIP_FILES ON)

set(NS9_PACKAGING_DIR "${CMAKE_CURRENT_LIST_DIR}")

if(NS9_FORMAT STREQUAL "DEB")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_RELEASE "${NS9_RELEASE}")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
    set(CPACK_DEBIAN_PACKAGE_SECTION net)
    option(NS9_DEB_SHLIBDEPS
           "Derive Debian dependencies with dpkg-shlibdeps (distro Qt only)" OFF)
    if(NS9_DEB_SHLIBDEPS)
        find_program(NS9_DPKG_SHLIBDEPS dpkg-shlibdeps)
        if(NOT NS9_DPKG_SHLIBDEPS)
            message(FATAL_ERROR "NS9_DEB_SHLIBDEPS requires dpkg-shlibdeps")
        endif()
    endif()
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ${NS9_DEB_SHLIBDEPS})
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "ca-certificates, python3, systemd, libqt6svg6, qt6-qpa-plugins")
    if(TARGET ns9_personal)
        string(APPEND CPACK_DEBIAN_PACKAGE_DEPENDS ", libssh-4")
    endif()
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${NS9_PACKAGING_DIR}/postinst;${NS9_PACKAGING_DIR}/prerm;${NS9_PACKAGING_DIR}/postrm")
    set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION TRUE)
else()
    set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
    set(CPACK_RPM_PACKAGE_RELEASE "${NS9_RELEASE}")
    set(CPACK_RPM_PACKAGE_LICENSE "AGPL-3.0-only")
    set(CPACK_RPM_PACKAGE_GROUP "Applications/Internet")
    set(CPACK_RPM_PACKAGE_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_RPM_PACKAGE_RELOCATABLE OFF)
    set(CPACK_RPM_PACKAGE_AUTOREQPROV ON)
    set(CPACK_RPM_PACKAGE_REQUIRES "ca-certificates, python3, systemd, qt6-qtsvg")
    set(CPACK_RPM_POST_INSTALL_SCRIPT_FILE "${NS9_PACKAGING_DIR}/postinst")
    set(CPACK_RPM_PRE_UNINSTALL_SCRIPT_FILE "${NS9_PACKAGING_DIR}/prerm")
    set(CPACK_RPM_POST_UNINSTALL_SCRIPT_FILE "${NS9_PACKAGING_DIR}/postrm")
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /usr/lib/systemd /usr/lib/systemd/system /usr/libexec /usr/share/applications
        /usr/share/icons /usr/share/icons/hicolor /usr/share/icons/hicolor/scalable
        /usr/share/icons/hicolor/scalable/apps /usr/share/doc)
endif()

include(CPack)
