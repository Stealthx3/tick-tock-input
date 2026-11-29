# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(tick_tock_input_core STATIC version.cpp)
add_library(TickTock::InputCore ALIAS tick_tock_input_core)
set_target_properties(tick_tock_input_core PROPERTIES
    EXPORT_NAME InputCore
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(tick_tock_input_core PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/Input>"
)
target_compile_features(tick_tock_input_core PUBLIC cxx_std_20)

install(TARGETS tick_tock_input_core EXPORT TickTockInputTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES
    ticktock_input.h
    "${CMAKE_CURRENT_BINARY_DIR}/ticktock_input_version.h"
    DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/Input"
)
