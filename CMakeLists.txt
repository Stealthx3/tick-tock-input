# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.24)

project(TickTockInput VERSION 0.1.0 LANGUAGES CXX)

# Minimums: the oldest stack the supported Plasma range can bring (see
# tick-tock-shell/docs/status.md, "Toolchain minimums", an open point).
set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.13.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs6)
include(KDECompilerSettings NO_POLICY_SCOPE)
# Strict string casts for every target here, tests included, whatever ECM's
# settings level: Arch CI then catches what only Debian 13 caught before
# (timepiece#125, pie-engine#100).
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_URL_CAST_FROM_STRING)
if(PROJECT_IS_TOP_LEVEL)
    # Global settings (uninstall target, output folders) belong to the top level
    # only; tick-tock-shell includes this project with FetchContent.
    include(KDECMakeSettings)
endif()
include(ECMSetupVersion)
include(ECMQmlModule)
include(CMakePackageConfigHelpers)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TICKTOCK_BUILD_RENDERER "Build the renderer layer (QML module on Qt Quick)" ON)
option(TICKTOCK_BUILD_HOST "Build the Plasma host layer where a component has one" ON)

ecm_setup_version(PROJECT
    VARIABLE_PREFIX TICKTOCK_INPUT
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/src/core/ticktock_input_version.h"
    PACKAGE_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/TickTockInputConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion
)

# Core layer: the C++ standard library, and Qt Core for reading the matrix
# only; no Qt GUI and no Plasma (KDE foundations p. 10).
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core)
add_subdirectory(src/core)

# Renderer layer: a QML module on Qt 6 (KDE Frameworks join as they are needed).
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Qml Quick)
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Config)
    add_subdirectory(src/renderer)
endif()

# Host layer: the first test's app (milestone M1), on Plasma's libtaskmanager
# and layer-shell-qt. Off in the Plasma-free CI job.
if(TICKTOCK_BUILD_HOST)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui Qml Quick DBus)
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Config) # LibTaskManager's config needs it too
    find_package(LibTaskManager REQUIRED)
    find_package(LayerShellQt REQUIRED)
    add_subdirectory(src/host)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Exported, versioned CMake package: find_package(TickTockInput 0.1 REQUIRED)
set(CMAKECONFIG_INSTALL_DIR "${KDE_INSTALL_CMAKEPACKAGEDIR}/TickTockInput")
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TickTockInputConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockInputConfig.cmake"
    INSTALL_DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockInputConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockInputConfigVersion.cmake"
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(EXPORT TickTockInputTargets
    NAMESPACE TickTock::
    FILE TickTockInputTargets.cmake
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)

if(PROJECT_IS_TOP_LEVEL)
    feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
endif()
