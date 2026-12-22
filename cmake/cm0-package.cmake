#
# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
#
# SPDX-License-Identifier: MIT
# Packaging and install layout for CardputerZero Debian builds.

include(GNUInstallDirs)

# Name shown by the launcher. A plain variable (not the template's cache entry) so a stale
# CMake cache cannot keep an old name; the Debian package name comes from PROJECT_NAME.
set(APP_DISPLAY_NAME "Updoit")
set(APP_DEBIAN_ARCHITECTURE "arm64" CACHE STRING "Debian package architecture")
# Deliberately a placeholder: the store rejects packages whose Maintainer is
# still a template/M5Stack identity, so set your own name and email here.
set(APP_MAINTAINER "Sudrien <_+github@sudrien.net>" CACHE STRING "Debian package maintainer")
set(APP_PACKAGE_DESCRIPTION "apt updates for CardputerZero with parallel downloads" CACHE STRING "Debian package summary")
# Off: the launcher starts Updoit from its .desktop entry. A boot-time service for the GUI
# would take over the screen. (The background check uses its own timer, installed below.)
set(APP_INSTALL_SYSTEMD_SERVICE OFF CACHE BOOL "Install a systemd service file for embedded deployments")

set(APP_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/package")
configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/templates/app.desktop.in"
    "${APP_GENERATED_DIR}/${PROJECT_NAME}.desktop"
    @ONLY
)

if(APP_INSTALL_SYSTEMD_SERVICE)
    configure_file(
        "${CMAKE_CURRENT_LIST_DIR}/templates/app.service.in"
        "${APP_GENERATED_DIR}/${PROJECT_NAME}.service"
        @ONLY
    )
endif()

install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(TARGETS updoit-cli
    # store rule: helpers live in usr/lib/<pkg>/
    RUNTIME DESTINATION "lib/updoit-for-cardputer-zero"
)

# Background apt check (DietPi-style daily timer)
install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/updoit-check"
    DESTINATION "lib/updoit-for-cardputer-zero"
)
# Launcher icon variants with an update-count badge; updoit-check copies the right one
# to share/images/updoit-for-cardputer-zero-live.png.
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/images/badge/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/updoit-for-cardputer-zero/icons"
    FILES_MATCHING PATTERN "updoit-badge-*.png"
)
# Shipped so the .desktop Icon= exists in the package; updoit-check rewrites it.
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/assets/images/badge/updoit-badge-none.png"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/share/images"
    RENAME "updoit-for-cardputer-zero-live.png"
)
# Empty file updoit-check touches so the launcher reloads; shipped (not created
# at runtime) so dpkg removes it, with no rm in postrm.
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/updoit-for-cardputer-zero-poke"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/applications"
    RENAME ".updoit-for-cardputer-zero-poke"
)
# File ownership declared for systemd-tmpfiles. The service user is created by
# postinst (usr/lib/sysusers.d is not an allowed store path).
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/tmpfiles.d/updoit-for-cardputer-zero.conf"
    DESTINATION "lib/tmpfiles.d"
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/updoit.conf"
    DESTINATION "/etc/updoit-for-cardputer-zero"
)
install(FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/updoit-for-cardputer-zero-check.service"
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/updoit-for-cardputer-zero-check.timer"
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/updoit-for-cardputer-zero-check.path"
    # literal "lib": CMAKE_INSTALL_LIBDIR can be a multiarch dir, which systemd ignores
    DESTINATION "lib/systemd/system"
)

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/config/updoit-for-cardputer-zero.conf"
    DESTINATION "/etc"
)

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/audio"
    PATTERN ".DS_Store" EXCLUDE
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/fonts"
    PATTERN ".DS_Store" EXCLUDE
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/images/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/${APP_NAME}/images"
    PATTERN ".DS_Store" EXCLUDE
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/images/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/share/images"
    FILES_MATCHING
    PATTERN "updoit-for-cardputer-zero*.png"
)

install(FILES "${APP_GENERATED_DIR}/${PROJECT_NAME}.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/APPLaunch/applications"
)

if(APP_INSTALL_SYSTEMD_SERVICE)
    install(FILES "${APP_GENERATED_DIR}/${PROJECT_NAME}.service"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/systemd/system"
    )
endif()

install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE.txt"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    RENAME "third-party-assets-license.txt"
)
# The licence texts of what is built in: the app's, which is the template's, and
# LVGL's. fmt, where it is the system's, has its own package's; fetched, it is built in.
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    RENAME "LICENSE"
)
install(FILES "${LVGL_SOURCE_DIR}/LICENCE.txt"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    RENAME "lvgl-LICENCE.txt"
)
if(DEFINED fmt_SOURCE_DIR)
    file(GLOB _fmt_licence "${fmt_SOURCE_DIR}/LICENSE*")
    if(_fmt_licence)
        install(FILES ${_fmt_licence} DESTINATION "${CMAKE_INSTALL_DOCDIR}" RENAME "fmt-LICENSE")
    endif()
endif()

set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_OUTPUT_FILE_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/dist")
set(CPACK_PACKAGE_NAME "${APP_DISPLAY_NAME}")
set(CPACK_PACKAGE_VENDOR "${APP_MAINTAINER}")
set(CPACK_PACKAGE_CONTACT "${APP_MAINTAINER}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${APP_PACKAGE_DESCRIPTION}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE.txt")

# Keep the package name stable (app-builder.json package_name, upgrades) whatever the
# display name is.
set(APP_DEBIAN_PACKAGE_NAME "${PROJECT_NAME}")
set(CPACK_DEBIAN_PACKAGE_NAME "${APP_DEBIAN_PACKAGE_NAME}")
# File name uses the Debian package name, so the path has no whitespace.
set(CPACK_PACKAGE_FILE_NAME "${APP_DEBIAN_PACKAGE_NAME}_v${PROJECT_VERSION}_${APP_DEBIAN_ARCHITECTURE}")
set(CPACK_DEBIAN_PACKAGE_VERSION "${PROJECT_VERSION}")
# A tag's suffix (v0.3.0-pre1), from the workflow: Debian version 0.3.0~pre1, which apt
# puts before 0.3.0.
set(APP_DEBIAN_PRERELEASE "" CACHE STRING "Debian prerelease suffix (pre1); empty for none")
if(APP_DEBIAN_PRERELEASE)
    string(APPEND CPACK_DEBIAN_PACKAGE_VERSION "~${APP_DEBIAN_PRERELEASE}")
endif()
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${APP_DEBIAN_ARCHITECTURE}")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${APP_MAINTAINER}")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(APP_DEBIAN_DEPENDS "libc6, libstdc++6, libgcc-s1, libfreetype6, libpng16-16, libjpeg62-turbo, zlib1g, apt, aria2, sudo, adduser")
if(FMT_INCLUDE_DIR AND FMT_LIBRARY)
    string(APPEND APP_DEBIAN_DEPENDS ", libfmt10")
endif()
# Chinese and Japanese: Noto Sans CJK, and AlibabaPuHuiTi, which no Debian
# package has: the launcher's, applaunch, does.
string(APPEND APP_DEBIAN_DEPENDS ", fonts-noto-cjk, applaunch")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "${APP_DEBIAN_DEPENDS}")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION TRUE)

configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/templates/conffiles.in"
    "${APP_GENERATED_DIR}/conffiles"
    @ONLY
)
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
    "${APP_GENERATED_DIR}/conffiles"
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/preinst"
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/postinst"
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/prerm"
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/postrm"
)

include(CPack)
