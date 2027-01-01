# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(tick_tock_input_core STATIC version.cpp input.cpp installedmatrix.cpp handheld.cpp keyboardrule.cpp)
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
# Qt Core only, for reading the matrix (JSON); the API is standard C++.
target_link_libraries(tick_tock_input_core PRIVATE Qt6::Core)

install(TARGETS tick_tock_input_core EXPORT TickTockInputTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES
    ticktock_input.h
    input.h
    gesturevalues.h
    installedmatrix.h
    handheld.h
    keyboardrule.h
    "${CMAKE_CURRENT_BINARY_DIR}/ticktock_input_version.h"
    DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/Input"
)

# The matrix rows as data (docs/matrix-data.md).
# controller-release2-draft.json: release 2's controller row as a draft that
# no release 1 host loads; installed so tick-tock-controls can try controls
# with a gamepad (PieInputArea.extraMatrixPaths).
install(FILES ${PROJECT_SOURCE_DIR}/data/desktop-release1.json ${PROJECT_SOURCE_DIR}/data/controller-release2-draft.json DESTINATION "${KDE_INSTALL_DATADIR}/tick-tock/input")
