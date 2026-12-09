cmake_minimum_required(VERSION 3.25)
project(plasma-nm-vpn VERSION 0.6.0 LANGUAGES C CXX)
# The full version, as debian/changelog has it (0.4.0~dev, or a CI stamp): logged by the daemons and checked by
# them against plasma-nm-vpn-common's (common/daemon/data.c), so the test build must carry the packages' version.
file(STRINGS debian/changelog pnv_changelog LIMIT_COUNT 1)
string(REGEX MATCH "\\(([^)]+)\\)" pnv_changelog "${pnv_changelog}")
set(PNV_VERSION "${CMAKE_MATCH_1}" CACHE STRING "The full version string")
if(NOT PNV_VERSION MATCHES "^${PROJECT_VERSION}([~+].*)?$")
    message(FATAL_ERROR "PNV_VERSION ${PNV_VERSION} is not a version of ${PROJECT_VERSION}")
endif()
# The data of this release series: core templates and lists. A running daemon of the previous series keeps
# reading its own files at their old paths (design.md, "Packages", item "Removal and upgrades").
set(PNV_SERIES "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
set(PNV_SHARE share/plasma-nm-vpn/${PNV_SERIES})
add_compile_definitions(PNV_SHARE_DIR="/usr/${PNV_SHARE}")

option(BUILD_EDITORS "Build the plasma-nm editor plugins" ON)
# The test build: hooks for the integration tests (design.md, "Testing"). Never in a package.
option(PNV_TEST_HOOKS "Compile in the test hooks" OFF)
option(PNV_FUZZ "Build the fuzz targets (clang, sanitizers)" OFF)
include(CTest)
include(GNUInstallDirs)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_compile_options("$<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Wno-missing-field-initializers>")
if(PNV_TEST_HOOKS)
    add_compile_definitions(PNV_TEST_HOOKS)
endif()
if(PNV_FUZZ)
    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=all -g)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBNM REQUIRED IMPORTED_TARGET libnm)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0 gio-2.0)
pkg_check_modules(JSONGLIB REQUIRED IMPORTED_TARGET json-glib-1.0)

add_subdirectory(common/profile)
add_subdirectory(common/daemon)
add_subdirectory(common/lists)
add_subdirectory(common/auth-dialog)
add_subdirectory(common/guard)
add_subdirectory(common/tun-fd)
add_subdirectory(backends/sb/daemon)
add_subdirectory(backends/awg/daemon)
add_subdirectory(backends/awg/resolver)
add_subdirectory(backends/xray/daemon)

if(BUILD_EDITORS)
    # ECM looks for Qt 5's qmake unless told otherwise.
    set(QT_MAJOR_VERSION 6)
    find_package(ECM REQUIRED NO_MODULE)
    list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
    include(KDEInstallDirs6)
    include(KDECMakeSettings)
    include(KDECompilerSettings NO_POLICY_SCOPE)

    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    if(BUILD_TESTING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
    endif()
    find_package(KF6 REQUIRED COMPONENTS CoreAddons WidgetsAddons I18n NetworkManagerQt Notifications KCMUtils)
    find_package(Qt6 REQUIRED COMPONENTS DBus Network)
    # plasma-nm ships no development files: the editors use the headers in third_party/plasma-nm
    # and link only against its editor library.
    find_library(PLASMANM_EDITOR NAMES plasmanm_editor REQUIRED)

    add_library(pnv-editor-deps INTERFACE)
    target_include_directories(pnv-editor-deps INTERFACE ${PROJECT_SOURCE_DIR}/third_party/plasma-nm
        ${PROJECT_SOURCE_DIR}/common/editor)
    target_link_libraries(pnv-editor-deps INTERFACE
        ${PLASMANM_EDITOR} Qt6::Widgets KF6::CoreAddons KF6::WidgetsAddons KF6::I18n KF6::NetworkManagerQt
        PkgConfig::LIBNM)

    include(GenerateExportHeader)
    include(${PROJECT_SOURCE_DIR}/cmake/PnvEditor.cmake)
    add_subdirectory(common/widgets)
    # The catalogs of po/<lang>/plasma-nm-vpn.po (scripts/extract-messages), into plasma-nm-vpn-common.
    ki18n_install(po)
    add_subdirectory(common/editor)
    add_subdirectory(backends/sb/editor)
    add_subdirectory(backends/xray/editor)
    add_subdirectory(backends/awg/editor)
    add_subdirectory(common/updater)
    add_subdirectory(common/kcm)
    if(PNV_TEST_HOOKS)
        add_subdirectory(tests/integration/tools)
    endif()
endif()

if(BUILD_TESTING)
    add_subdirectory(tests/unit)
endif()
if(PNV_FUZZ)
    add_subdirectory(tests/fuzz)
endif()
