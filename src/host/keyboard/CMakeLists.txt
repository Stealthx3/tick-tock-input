# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# The on-screen keyboard by itself when no real keyboard is connected
# (docs/onscreen-keyboard.md): the keyboard rule's tool, the login screen's
# compositor wrapper and the session's watcher. Installed in
# <libexecdir>/tick-tock; tick-tock-shell starts and wires them.
set(TICKTOCK_LIBEXEC_DIR "${CMAKE_INSTALL_LIBEXECDIR}/tick-tock")
set(TICKTOCK_KEYBOARD_PRESENT "${CMAKE_INSTALL_FULL_LIBEXECDIR}/tick-tock/keyboard-present")
message(STATUS "tick-tock-input: keyboard tools go to ${CMAKE_INSTALL_FULL_LIBEXECDIR}/tick-tock")
set(TICKTOCK_GREETER_OSK_CONFIG "${KDE_INSTALL_FULL_DATADIR}/tick-tock/greeter-osk")

# The rule and udev, standard C++ only (libudev is loaded at run time), so the
# login screen's tool starts without Qt.
add_library(tick_tock_keyboard_rule STATIC
    ${PROJECT_SOURCE_DIR}/src/core/keyboardrule.cpp
    ${PROJECT_SOURCE_DIR}/src/core/handheld.cpp
    udevinput.cpp)
target_include_directories(tick_tock_keyboard_rule PUBLIC ${PROJECT_SOURCE_DIR}/src/core ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(tick_tock_keyboard_rule PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)
target_link_libraries(tick_tock_keyboard_rule PUBLIC ${CMAKE_DL_LIBS})

add_executable(keyboard-present keyboard-present.cpp)
set_target_properties(keyboard-present PROPERTIES AUTOMOC OFF)
target_link_libraries(keyboard-present PRIVATE tick_tock_keyboard_rule)
install(TARGETS keyboard-present DESTINATION ${TICKTOCK_LIBEXEC_DIR})

# The watcher's parts, a library so the tests use the same code.
add_library(tick_tock_keyboard_watcher STATIC
    autoshow.cpp
    keyboardpresence.cpp
    accessibilityfocus.cpp
    logging.cpp)
target_include_directories(tick_tock_keyboard_watcher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tick_tock_keyboard_watcher PUBLIC Qt6::Core Qt6::DBus KF6::ConfigCore tick_tock_keyboard_rule)

add_executable(keyboard-watcher keyboard-watcher.cpp)
target_link_libraries(keyboard-watcher PRIVATE tick_tock_keyboard_watcher)
install(TARGETS keyboard-watcher DESTINATION ${TICKTOCK_LIBEXEC_DIR})

configure_file(greeter-compositor.in "${CMAKE_CURRENT_BINARY_DIR}/greeter-compositor" @ONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
install(PROGRAMS "${CMAKE_CURRENT_BINARY_DIR}/greeter-compositor" DESTINATION ${TICKTOCK_LIBEXEC_DIR})
install(FILES greeter-osk/kwinrc DESTINATION "${KDE_INSTALL_DATADIR}/tick-tock/greeter-osk")
